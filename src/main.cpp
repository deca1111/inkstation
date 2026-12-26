// inkstation: wake up, measure, refresh the e-paper if needed, sleep again.
// On battery, each wake-up from deep sleep restarts from setup(). Plugged into a
// computer, the chip stays awake between two cycles, to keep the USB port alive.
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include <GxEPD2_3C.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <esp_sleep.h>
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <ping/ping_sock.h>

// Wi-Fi settings, never committed: copy secrets.example.h to secrets.h.
// Without that file, everything works except the update over Wi-Fi.
#if __has_include("secrets.h")
#include "secrets.h"
#define HAS_SECRETS 1
#else
#define HAS_SECRETS 0
#endif

// Shown at the bottom of the screen: change it to see that an update went through.
constexpr const char* VERSION = "v7";

// --- Wiring: WeAct 2.9" black/white/red e-paper (SPI) ---
constexpr int8_t EPD_SCK  = 4;   // "SCL" on the screen (SPI clock, not I2C)
constexpr int8_t EPD_MOSI = 6;   // "SDA" on the screen (SPI data, not I2C)
constexpr int8_t EPD_CS   = 7;   // chip select, active low
constexpr int8_t EPD_DC   = 1;   // LOW = command, HIGH = data
constexpr int8_t EPD_RST  = 3;   // reset, active low
constexpr int8_t EPD_BUSY = 10;  // HIGH while the screen refreshes

// --- Wiring: AHT20 + BMP280 module (I2C) ---
constexpr int8_t I2C_SDA = 20;
constexpr int8_t I2C_SCL = 21;
constexpr uint8_t AHT_ADDR = 0x38;
constexpr uint8_t BMP_ADDRS[] = {0x77, 0x76};  // depends on the module

// --- Wake button between GPIO5 and GND, onboard LED ---
constexpr uint8_t BUTTON_PIN = 5;  // only GPIO0 to GPIO5 can end a deep sleep
constexpr uint8_t LED_PIN = 8;     // active low: on = awake

// --- Battery: 1M / 1M divider to GND, 100 nF across the lower resistor ---
constexpr uint8_t BATTERY_PIN = 0;
constexpr float V_ABSENT = 2.5f;    // under it: no battery behind the divider
constexpr float V_EMPTY = 3.3f;     // stop here to protect the cell
constexpr float V_USB = 4.4f;       // no Li-ion cell goes that high: USB power
// Charging lifts the voltage at once (measured: 3.86 V -> 4.23 V, back to 3.87 V).
constexpr float CHARGE_STEP = 0.10f;
constexpr float V_CHARGING = 4.22f;  // a cell at rest does not go that high
constexpr float BAR_LEVELS[] = {3.55f, 3.70f, 3.80f, 3.95f};

// --- Update over Wi-Fi: hold the button ---
constexpr uint32_t HOLD_MS = 3000;
constexpr uint32_t OTA_WINDOW_MS = 5 * 60 * 1000;
constexpr const char* HOSTNAME = "inkstation";

// --- Settings ---
constexpr uint32_t SLEEP_SECONDS = 5 * 60;
constexpr uint32_t MAX_SKIPPED = 11;   // redraw at least once an hour (12 x 5 min)
constexpr float DELTA_TEMP = 0.3f;     // C: smaller changes do not redraw
constexpr float DELTA_HUM = 2.0f;      // %
constexpr float DELTA_PRES = 1.0f;     // hPa
constexpr uint8_t SCREEN_ROTATION = 3;  // landscape; 1 = the other way up

struct Measure {
  bool ahtOk, bmpOk;
  float temp, hum, pres;
  float volts;  // battery
  bool charging;
};

enum class Power { Absent, Empty, Battery, Usb };

Power powerState(float v) {
  if (v < V_ABSENT) return Power::Absent;
  if (v < V_EMPTY) return Power::Empty;
  return v > V_USB ? Power::Usb : Power::Battery;
}

int batteryBars(float v) {
  int bars = 0;
  for (float level : BAR_LEVELS) bars += v > level;
  return bars;
}

// RTC memory: survives deep sleep, cleared on power-up or RST.
RTC_DATA_ATTR uint32_t cycle = 0;
RTC_DATA_ATTR uint32_t skipped = 0;  // wake-ups since the last redraw
RTC_DATA_ATTR Measure shown = {};    // what the screen displays
RTC_DATA_ATTR float lastVolts = 0;   // at the previous wake-up
RTC_DATA_ATTR float peakVolts = 0;   // highest since the charge began
RTC_DATA_ATTR bool charging = false;

GxEPD2_3C<GxEPD2_290_C90c, GxEPD2_290_C90c::HEIGHT> display(
    GxEPD2_290_C90c(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));
Adafruit_AHTX0 aht;
Adafruit_BMP280 bmp(&Wire);

enum class Wake { Boot, Timer, Button };

Wake wakeReason() {
  uint32_t causes = esp_sleep_get_wakeup_causes();
  if (causes & (1UL << ESP_SLEEP_WAKEUP_GPIO)) return Wake::Button;
  if (causes & (1UL << ESP_SLEEP_WAKEUP_TIMER)) return Wake::Timer;
  return Wake::Boot;
}

const char* wakeName(Wake w) {
  return w == Wake::Button ? "bouton" : w == Wake::Timer ? "minuterie" : "demarrage";
}

// ---------- sensor ----------
bool answers(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

float readBattery() {
  uint32_t mv = 0;
  for (int i = 0; i < 16; ++i) mv += analogReadMilliVolts(BATTERY_PIN);
  return mv / 16 * 2 / 1000.0f;  // the divider halves the voltage
}

// A cell does not climb by itself: a jump means that the charger was plugged in,
// a drop from the highest voltage that it was unplugged.
bool updateCharging(float v) {
  if (powerState(v) != Power::Battery) {
    charging = false;
  } else if (charging) {
    peakVolts = max(peakVolts, v);
    if (v < peakVolts - CHARGE_STEP) charging = false;
  } else {
    bool jumped = powerState(lastVolts) == Power::Battery && v > lastVolts + CHARGE_STEP;
    if (jumped || v >= V_CHARGING) {
      charging = true;
      peakVolts = v;
    }
  }
  lastVolts = v;
  return charging;
}

Measure readSensors() {
  Measure m = {};
  m.volts = readBattery();  // before the screen: its refresh pulls the voltage down
  m.charging = updateCharging(m.volts);
  Wire.begin(I2C_SDA, I2C_SCL);

  sensors_event_t humidity, temperature;
  if (answers(AHT_ADDR) && aht.begin(&Wire) && aht.getEvent(&humidity, &temperature)) {
    m.ahtOk = true;
    m.temp = temperature.temperature;
    m.hum = humidity.relative_humidity;
  }

  for (uint8_t addr : BMP_ADDRS) {
    if (!answers(addr) || !bmp.begin(addr)) continue;
    // Forced mode: one measurement, then the BMP280 goes back to sleep by itself.
    bmp.setSampling(Adafruit_BMP280::MODE_FORCED, Adafruit_BMP280::SAMPLING_X2,
                    Adafruit_BMP280::SAMPLING_X16, Adafruit_BMP280::FILTER_OFF);
    if (bmp.takeForcedMeasurement()) {
      float hPa = bmp.readPressure() / 100.0f;
      m.bmpOk = hPa > 300 && hPa < 1100;  // the range of the sensor (also rejects NaN)
      m.pres = hPa;
    }
    break;
  }
  return m;
}

bool needsRedraw(const Measure& m, Wake wake) {
  if (wake != Wake::Timer || skipped >= MAX_SKIPPED) return true;
  if (m.ahtOk != shown.ahtOk || m.bmpOk != shown.bmpOk) return true;
  if (powerState(m.volts) != powerState(shown.volts)) return true;
  if (m.charging != shown.charging) return true;
  if (!m.charging && batteryBars(m.volts) != batteryBars(shown.volts) && fabsf(m.volts - shown.volts) >= 0.05f) return true;
  if (m.ahtOk && (fabsf(m.temp - shown.temp) >= DELTA_TEMP || fabsf(m.hum - shown.hum) >= DELTA_HUM)) return true;
  return m.bmpOk && fabsf(m.pres - shown.pres) >= DELTA_PRES;
}

// ---------- screen ----------
void text(int16_t x, int16_t y, const GFXfont* font, uint16_t color, const char* s) {
  display.setFont(font);
  display.setTextColor(color);
  display.setCursor(x, y);  // y = baseline
  display.print(s);
}

// Battery icon at the bottom right, red when it is time to charge. A bolt
// replaces the bars during a charge: the voltage no longer tells the level.
void drawBattery(float v, bool charging) {
  Power power = powerState(v);
  int bars = power == Power::Usb ? 4 : batteryBars(v);
  uint16_t color = power == Power::Battery && !charging && bars == 0 ? GxEPD_RED : GxEPD_BLACK;
  display.drawRect(262, 106, 27, 14, color);
  display.fillRect(289, 110, 3, 6, color);
  if (power == Power::Absent) {
    display.drawLine(262, 119, 288, 106, color);
    return;
  }
  if (charging) {
    display.fillTriangle(278, 107, 269, 114, 276, 114, GxEPD_RED);
    display.fillTriangle(273, 118, 282, 111, 275, 111, GxEPD_RED);
    return;
  }
  for (int i = 0; i < bars; ++i) display.fillRect(265 + i * 6, 109, 4, 8, color);
}

void drawEmpty() {
  display.setRotation(SCREEN_ROTATION);
  display.setTextWrap(false);
  display.setTextSize(1);
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    text(20, 60, &FreeSansBold18pt7b, GxEPD_RED, "Batterie vide");
    text(20, 92, &FreeSans9pt7b, GxEPD_BLACK, "Recharger, puis appuyer.");
  } while (display.nextPage());
}

void drawScreen(const Measure& m, Wake wake) {
  char temp[8] = "--", hum[8] = "--", pres[8] = "--", status[40], volts[8];
  if (m.ahtOk) {
    snprintf(temp, sizeof(temp), "%.1f", m.temp);
    snprintf(hum, sizeof(hum), "%.0f%%", m.hum);
  }
  if (m.bmpOk) snprintf(pres, sizeof(pres), "%.0f", m.pres);
  bool ok = m.ahtOk && m.bmpOk;
  snprintf(status, sizeof(status), "%s  %s  #%lu", VERSION, wakeName(wake), cycle);

  Power power = powerState(m.volts);
  if (power == Power::Usb) strcpy(volts, "USB");
  else if (power == Power::Absent) strcpy(volts, "");
  else snprintf(volts, sizeof(volts), "%.2fV", m.volts);

  display.setRotation(SCREEN_ROTATION);  // 296 x 128
  display.setTextWrap(false);
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);

    // Temperature: digits twice as big when they fit.
    bool big = strlen(temp) <= 4;
    display.setTextSize(big ? 2 : 1);
    text(4, big ? 84 : 66, &FreeSansBold24pt7b, GxEPD_BLACK, temp);
    int16_t x = display.getCursorX() + 4;
    display.setTextSize(1);
    display.drawCircle(x + 4, 20, 4, GxEPD_RED);  // GFX fonts have no degree sign
    display.drawCircle(x + 4, 20, 3, GxEPD_RED);
    text(x, 46, &FreeSansBold12pt7b, GxEPD_RED, "C");

    display.fillRect(210, 8, 2, 84, GxEPD_BLACK);

    text(218, 36, strlen(hum) > 3 ? &FreeSansBold12pt7b : &FreeSansBold18pt7b, GxEPD_BLACK, hum);
    text(218, 72, &FreeSansBold12pt7b, GxEPD_BLACK, pres);
    text(218, 90, &FreeSans9pt7b, GxEPD_BLACK, "hPa");

    display.fillRect(4, 100, 288, 1, GxEPD_BLACK);
    drawBattery(m.volts, m.charging);
    if (ok) {
      text(4, 119, &FreeSans9pt7b, GxEPD_BLACK, status);
      text(210, 119, &FreeSans9pt7b, GxEPD_BLACK, volts);
    } else text(4, 119, &FreeSansBold9pt7b, GxEPD_RED, "Capteur : verifier le cablage");
  } while (display.nextPage());
}

void refreshScreen(const Measure& m, Wake wake) {
  Serial.println("Ecran : rafraichissement (15 a 30 s, il clignote)...");
  SPI.begin(EPD_SCK, -1, EPD_MOSI, EPD_CS);  // no MISO: the screen only listens
  display.init(0, true, 50, false);
  uint32_t t0 = millis();
  if (powerState(m.volts) == Power::Empty) drawEmpty();
  else drawScreen(m, wake);
  uint32_t took = millis() - t0;
  display.hibernate();
  Serial.printf("Ecran : fini en %lu ms\n", took);
  if (took < 5000) Serial.println("  Trop rapide : verifier BUSY (10), VCC et GND de l'ecran");
}

// ---------- sleep ----------
// USB power shows at the divider (~5 V). Serial.isPlugged() alone is not enough: it
// turns false when the computer puts the idle port to sleep, monitor closed.
bool onUsb() {
  return powerState(readBattery()) == Power::Usb || Serial.isPlugged();
}

// Plugged into a computer: same rhythm, without deep sleep, which would cut the
// serial monitor and the uploads. Returns false if the USB gets unplugged.
bool waitOnUsb(bool timer, Wake& wake) {
  Serial.println("USB branche : pause sans sommeil profond (minuterie ou bouton)");
  digitalWrite(LED_PIN, HIGH);  // off, as if asleep
  uint32_t t0 = millis();
  while (onUsb()) {
    if (digitalRead(BUTTON_PIN) == LOW) {
      wake = Wake::Button;
      return true;
    }
    if (timer && millis() - t0 >= SLEEP_SECONDS * 1000) {
      wake = Wake::Timer;
      return true;
    }
    delay(20);
  }
  return false;
}

// Rest until the next cycle, and tell what ended the rest.
Wake rest(bool timer = true) {
  // A held button would wake the chip at once: wait for its release.
  uint32_t t0 = millis();
  while (digitalRead(BUTTON_PIN) == LOW && millis() - t0 < 10000) delay(20);
  delay(50);  // debounce

  Wake wake;
  if (onUsb() && waitOnUsb(timer, wake)) return wake;

  if (digitalRead(BUTTON_PIN) == HIGH) {
    esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(1ULL << BUTTON_PIN, ESP_GPIO_WAKEUP_GPIO_LOW);
  } else {
    Serial.println("Bouton bloque a la masse : il ne peut pas servir de reveil");
  }
  if (timer) esp_sleep_enable_timer_wakeup(SLEEP_SECONDS * 1000000ULL);  // microseconds

  Serial.println(timer ? "Sommeil profond (minuterie ou bouton)" : "Sommeil profond (bouton seulement)");
  Serial.flush();
  delay(100);
  digitalWrite(LED_PIN, HIGH);  // off
  esp_deep_sleep_start();       // never returns: the next cycle starts from setup()
}

// ---------- update over Wi-Fi ----------
bool buttonHeld() {
  uint32_t t0 = millis();
  while (digitalRead(BUTTON_PIN) == LOW) {
    if (millis() - t0 >= HOLD_MS) return true;
    delay(10);
  }
  return false;
}

void blink(int times, uint32_t ms) {
  for (int i = 0; i < times; ++i) {
    digitalWrite(LED_PIN, HIGH);
    delay(ms);
    digitalWrite(LED_PIN, LOW);
    delay(ms);
  }
}

// Ping the router: how many answers come back out of `count`?
int pingRouter(int count) {
  esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
  config.target_addr.type = IPADDR_TYPE_V4;
  config.target_addr.u_addr.ip4.addr = static_cast<uint32_t>(WiFi.gatewayIP());
  config.count = count;
  config.interval_ms = 50;
  config.timeout_ms = 300;

  static volatile bool done;
  done = false;
  esp_ping_callbacks_t callbacks = {};
  callbacks.on_ping_end = [](esp_ping_handle_t, void*) { done = true; };

  esp_ping_handle_t ping;
  if (esp_ping_new_session(&config, &callbacks, &ping) != ESP_OK) return 0;
  esp_ping_start(ping);
  while (!done) delay(10);
  uint32_t received = 0;
  esp_ping_get_profile(ping, ESP_PING_PROF_REPLY, &received, sizeof(received));
  esp_ping_delete_session(ping);
  return received;
}

// Some Super Minis garble their signal at full power, others need it: try the
// levels on this board and keep the one that loses the fewest packets.
void pickTxPower() {
  struct Level { wifi_power_t power; const char* name; };
  constexpr Level LEVELS[] = {
      {WIFI_POWER_8_5dBm, "8.5"}, {WIFI_POWER_11dBm, "11"}, {WIFI_POWER_13dBm, "13"},
      {WIFI_POWER_15dBm, "15"},   {WIFI_POWER_17dBm, "17"}, {WIFI_POWER_19_5dBm, "19.5"}};
  constexpr int PINGS = 20;

  const Level* best = &LEVELS[0];
  int bestReceived = -1;
  Serial.printf("Wi-Fi : canal %ld, essai des puissances\n", WiFi.channel());
  for (const Level& level : LEVELS) {
    WiFi.setTxPower(level.power);
    delay(100);
    int received = pingRouter(PINGS);
    Serial.printf("  %4s dBm : %2d/%d reponses, signal recu %d dBm\n", level.name, received, PINGS, WiFi.RSSI());
    if (received > bestReceived) {
      best = &level;
      bestReceived = received;
    }
  }
  WiFi.setTxPower(best->power);
  Serial.printf("  -> %s dBm\n", best->name);
}

// List the networks around, and return the strongest access point with our name (-1: none).
int findNetwork() {
  int found = WiFi.scanNetworks();
  if (found < 0) {
    Serial.printf("  recherche impossible (erreur %d)\n", found);
    return -1;
  }
  int best = -1;
  for (int i = 0; i < found; ++i) {
    bool ours = WiFi.SSID(i) == WIFI_SSID;
    Serial.printf("  %s %4d dBm, canal %2d\n", ours ? "NOTRE RESEAU" : "autre reseau",
                  static_cast<int>(WiFi.RSSI(i)), static_cast<int>(WiFi.channel(i)));
    if (ours && (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best))) best = i;
  }
  Serial.printf("  %d reseaux vus, le notre : %s\n", found, best < 0 ? "ABSENT" : "present");
  return best;
}

// Look for the network, then try three transmit powers. The LED blinks fast meanwhile.
bool connectWifi() {
  constexpr wifi_power_t POWERS[] = {WIFI_POWER_8_5dBm, WIFI_POWER_15dBm, WIFI_POWER_19_5dBm};
  static volatile int reason;  // why the last connection failed
  static bool listening = false;
  if (!listening) {
    listening = true;
    WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) { reason = info.wifi_sta_disconnected.reason; },
                 ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  }

  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);  // one attempt at a time
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // radio always listening: power saving loses packets and slows the update

  for (wifi_power_t power : POWERS) {
    WiFi.setTxPower(power);
    Serial.printf("Essai a %.1f dBm\n", static_cast<int>(power) / 4.0f);
    int network = findNetwork();
    if (network < 0) {
      blink(3, 100);
      continue;
    }
    uint8_t bssid[6];
    memcpy(bssid, WiFi.BSSID(network), sizeof(bssid));
    int32_t channel = WiFi.channel(network);

    reason = 0;
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD, channel, bssid);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && reason == 0 && millis() - t0 < 10000) blink(1, 100);
    if (WiFi.status() == WL_CONNECTED) return true;
    int why = reason;
    Serial.printf("  echec : raison %d (%s)\n", why,
                  why ? WiFi.STA.disconnectReasonName(static_cast<wifi_err_reason_t>(why)) : "pas de reponse");
    WiFi.disconnect();
    delay(500);
  }
  return false;
}

// Stay reachable for a few minutes. A successful update restarts the chip.
void updateMode() {
#if HAS_SECRETS
  Serial.printf("Mise a jour : connexion a \"%s\"...\n", WIFI_SSID);
  blink(5, 60);  // "you can release the button"
  if (connectWifi()) {
    pickTxPower();
    ArduinoOTA.setHostname(HOSTNAME);
    ArduinoOTA.setPassword(OTA_PASSWORD);
    ArduinoOTA.setTimeout(8000);  // ms without data before giving up (default 1000: too short on a weak link)
    ArduinoOTA.onStart([] { Serial.println("Mise a jour : reception..."); });
    ArduinoOTA.onError([](ota_error_t e) { Serial.printf("Mise a jour : erreur %u\n", e); });
    ArduinoOTA.begin();
    Serial.printf("Mise a jour : pret 5 min, %s.local ou %s, signal %d dBm\n", HOSTNAME,
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());

    while (digitalRead(BUTTON_PIN) == LOW) delay(10);  // still held from the start
    delay(50);
    uint32_t t0 = millis();
    while (millis() - t0 < OTA_WINDOW_MS && digitalRead(BUTTON_PIN) == HIGH) {
      ArduinoOTA.handle();
      digitalWrite(LED_PIN, millis() / 500 % 2);  // slow blink: waiting for an update
      delay(5);
    }
    ArduinoOTA.end();
    Serial.println("Mise a jour : termine sans mise a jour");
  } else {
    Serial.println("Mise a jour : Wi-Fi injoignable, retour au cycle normal");
    blink(3, 700);  // 3 slow blinks: failed
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  digitalWrite(LED_PIN, LOW);
#else
  Serial.println("Mise a jour : creer include/secrets.h d'abord");
  blink(3, 700);
#endif
}

// One cycle: measure, refresh the screen if needed, rest. Returns the next wake-up.
Wake runCycle(Wake wake) {
  ++cycle;
  digitalWrite(LED_PIN, LOW);  // on
  Serial.printf("\n=== Cycle %lu, reveil : %s ===\n", cycle, wakeName(wake));

  if (buttonHeld()) updateMode();

  Measure m = readSensors();
  Power power = powerState(m.volts);
  Serial.printf("Alim   : %.2f V%s\n", m.volts,
                power == Power::Usb ? " (USB)" : power == Power::Absent ? " (pas de batterie)" : m.charging ? " (en charge)" : "");
  if (power == Power::Empty) {
    if (powerState(shown.volts) != Power::Empty) refreshScreen(m, wake);
    shown = m;
    return rest(false);  // no timer: wait for a press, once charged
  }
  if (m.ahtOk) Serial.printf("AHT20  : %.2f C, %.1f %% d'humidite\n", m.temp, m.hum);
  else Serial.println("AHT20  : ne repond pas (0x38)");
  if (m.bmpOk) Serial.printf("BMP280 : %.1f hPa\n", m.pres);
  else Serial.println("BMP280 : ne repond pas (0x76 ou 0x77)");

  if (needsRedraw(m, wake)) {
    refreshScreen(m, wake);
    shown = m;
    skipped = 0;
  } else {
    ++skipped;
    Serial.println("Ecran : rien de neuf, image gardee");
  }
  return rest();
}

Wake nextWake;

void setup() {
  nextWake = wakeReason();
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);  // on

  // Someone is there: give the serial monitor time to connect.
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (nextWake != Wake::Timer && !Serial && millis() - t0 < 3000) delay(10);
}

void loop() { nextWake = runCycle(nextWake); }
