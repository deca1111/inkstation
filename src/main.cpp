// inkstation: wake up, measure, refresh the e-paper if needed, sleep again.
// On battery, each wake-up from deep sleep restarts from setup(). Plugged into a
// computer, the chip stays awake between two cycles, to keep the USB port alive.
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include <GxEPD2_3C.h>
#include <esp_sleep.h>
#include <esp_rtc_time.h>
#include <esp_sntp.h>
#include <time.h>
#include <WiFi.h>
#include <ArduinoOTA.h>
#include "fonts.h"

// Wi-Fi settings, never committed: copy secrets.example.h to secrets.h.
// Without that file, everything works except the date and the update over Wi-Fi.
#if __has_include("secrets.h")
#include "secrets.h"
#define HAS_SECRETS 1
#else
#define HAS_SECRETS 0
#endif

// Printed in the serial monitor at each cycle.
constexpr const char* VERSION = "v11";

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

// Charge left (%) at 3.2, 3.3 ... 4.2 V, cell at rest. It depends on the chemistry.
// Measured by lygte-info.dk/info/BatteryChargePercent%20UK.html (1 A table).
constexpr float CURVE_START = 3.2f, CURVE_STEP = 0.1f;
constexpr int CURVE_POINTS = 11;
// Common 3.7 V cell (Sanyo 2600 mAh), the closest one to a small LiPo pouch
constexpr float CURVE_LIPO[CURVE_POINTS] = {0, 0, 1, 2, 5, 15, 44, 63, 79, 92, 100};
// Panasonic NCR18650B 3400 mAh, sold as "34B"
constexpr float CURVE_34B[CURVE_POINTS] = {0, 3, 13, 22, 39, 53, 62, 74, 84, 94, 100};
constexpr const float (&CURVE)[CURVE_POINTS] = CURVE_LIPO;  // the cell in use
constexpr float BAR_LEVELS[] = {10, 25, 50, 75};  // %: one more bar above each

// --- Update over Wi-Fi: hold the button ---
constexpr uint32_t HOLD_MS = 3000;
constexpr uint32_t OTA_WINDOW_MS = 5 * 60 * 1000;
constexpr const char* HOSTNAME = "inkstation";

// --- Date, set over the Internet ---
constexpr const char* TIME_ZONE = "EST5EDT,M3.2.0,M11.1.0";  // Montreal, with daylight saving time
constexpr uint32_t SYNC_HOURS = 7 * 24;    // the clock drifts in deep sleep: set it again every week
constexpr uint32_t SYNC_RETRY_HOURS = 24;  // after a failure, while the date is unknown
constexpr float SYNC_MIN_PERCENT = 10;    // battery: under it, no more Wi-Fi for the date

// --- Settings ---
constexpr uint32_t SLEEP_SECONDS = 10 * 60;
constexpr uint32_t MAX_SKIPPED = 3600 / SLEEP_SECONDS - 1;  // redraw at least once an hour
constexpr float DELTA_TEMP = 0.3f;     // C: smaller changes do not redraw
constexpr float DELTA_HUM = 2.0f;      // %
constexpr float DELTA_PRES = 1.0f;     // hPa
constexpr float TREND_PRES = 1.6f;     // hPa in 3 h: "rising" or "falling" for the Met Office
constexpr int HUM_LOW = 30, HUM_HIGH = 55;  // %: red outside of the range advised by Health Canada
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

// Charge left, read on the curve of the cell (straight line between two points).
float batteryPercent(float v) {
  float pos = (v - CURVE_START) / CURVE_STEP;
  if (pos <= 0) return CURVE[0];
  if (pos >= CURVE_POINTS - 1) return CURVE[CURVE_POINTS - 1];
  int i = static_cast<int>(pos);
  return CURVE[i] + (CURVE[i + 1] - CURVE[i]) * (pos - i);
}

int batteryBars(float v) {
  float percent = batteryPercent(v);
  int bars = 0;
  for (float level : BAR_LEVELS) bars += percent > level;
  return bars;
}

// RTC memory: survives deep sleep, cleared on power-up or RST.
RTC_DATA_ATTR uint32_t cycle = 0;
RTC_DATA_ATTR uint32_t skipped = 0;  // wake-ups since the last redraw
RTC_DATA_ATTR Measure shown = {};    // what the screen displays
RTC_DATA_ATTR float lastVolts = 0;   // at the previous wake-up
RTC_DATA_ATTR float peakVolts = 0;   // highest since the charge began
RTC_DATA_ATTR bool charging = false;

// Lowest and highest temperature of each of the last 24 hours.
struct HourRange {
  uint32_t hour;  // 0 = never used
  float low, high;
};
RTC_DATA_ATTR HourRange lastDay[24] = {};

// Seconds since power-up. Runs in deep sleep and, unlike time(), does not jump when
// the date is set: the history of the last hours stays valid.
uint32_t uptime() { return esp_rtc_get_time_us() / 1000000; }

// Hours since power-up, from 1.
uint32_t currentHour() { return uptime() / 3600 + 1; }

void recordTemp(uint32_t hour, float temp) {
  HourRange& r = lastDay[hour % 24];
  if (r.hour != hour) r = {hour, temp, temp};  // a new hour replaces the one of the day before
  r.low = min(r.low, temp);
  r.high = max(r.high, temp);
}

// False when nothing was recorded.
bool dayRange(uint32_t hour, float& low, float& high) {
  bool found = false;
  for (const HourRange& r : lastDay) {
    if (r.hour == 0 || r.hour + 24 <= hour) continue;
    low = found ? min(low, r.low) : r.low;
    high = found ? max(high, r.high) : r.high;
    found = true;
  }
  return found;
}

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

// One pressure every half hour, for the trend over 3 hours.
struct PressureSample {
  uint32_t slot;  // 0 = never used
  float hPa;
};
RTC_DATA_ATTR PressureSample pressures[7] = {};

enum class Trend { Unknown, Falling, Steady, Rising };

uint32_t currentSlot() { return uptime() / 1800 + 1; }

void recordPressure(uint32_t slot, float hPa) {
  PressureSample& p = pressures[slot % 7];
  if (p.slot != slot) p = {slot, hPa};
}

// Compares with the oldest pressure of the last 3 hours. Unknown during the first hour.
Trend pressureTrend(uint32_t slot, float hPa) {
  const PressureSample* oldest = nullptr;
  for (const PressureSample& p : pressures) {
    if (p.slot == 0 || p.slot + 6 < slot || p.slot + 2 > slot) continue;
    if (!oldest || p.slot < oldest->slot) oldest = &p;
  }
  if (!oldest) return Trend::Unknown;
  float change = hPa - oldest->hPa;
  return change >= TREND_PRES ? Trend::Rising : change <= -TREND_PRES ? Trend::Falling : Trend::Steady;
}

// ---------- date ----------
RTC_DATA_ATTR uint32_t nextSync = 0;  // in hours, see currentHour(): 0 = at once
RTC_DATA_ATTR int shownDay = 0;       // what the screen displays

// The clock starts in 1970 at power-up: any recent year means that it was set.
bool localDate(tm& date) {
  time_t now = time(nullptr);
  localtime_r(&now, &date);
  return date.tm_year >= 126;  // 2026
}

// Day of the year, from 1. 0 = unknown.
int today() {
  tm date;
  return localDate(date) ? date.tm_yday + 1 : 0;
}

void formatDate(char* out, size_t size, const tm& date) {  // Latin-1, see fonts.h
  constexpr const char* DAYS[] = {"Dimanche", "Lundi", "Mardi", "Mercredi", "Jeudi", "Vendredi", "Samedi"};
  constexpr const char* MONTHS[] = {"janv.", "f\xE9vr.", "mars", "avril", "mai", "juin", "juil.",
                                    "ao\xFBt", "sept.", "oct.", "nov.", "d\xE9" "c."};
  snprintf(out, size, "%s %d%s %s", DAYS[date.tm_wday], date.tm_mday, date.tm_mday == 1 ? "er" : "", MONTHS[date.tm_mon]);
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
  if (m.charging != shown.charging || today() != shownDay) return true;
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

// Same, but ending at x.
void textRight(int16_t x, int16_t y, const GFXfont* font, uint16_t color, const char* s) {
  int16_t left, top;
  uint16_t w, h;
  display.setFont(font);
  display.getTextBounds(s, 0, 0, &left, &top, &w, &h);
  text(x - left - w, y, font, color, s);
}

// One decimal, with a comma as in French.
void formatDecimal(char* out, size_t size, const char* format, float value) {
  snprintf(out, size, format, value);
  for (char* c = out; *c; ++c) if (*c == '.') *c = ',';
}

// Battery icon at the bottom right, red when it is time to charge. A bolt
// replaces the bars during a charge: the voltage no longer tells the level.
void drawBattery(float v, bool charging) {
  Power power = powerState(v);
  int bars = power == Power::Usb ? 4 : batteryBars(v);
  uint16_t color = power == Power::Battery && !charging && bars == 0 ? GxEPD_RED : GxEPD_BLACK;
  display.drawRect(261, 106, 28, 14, color);  // 2 px of white all around the bars
  display.fillRect(289, 110, 3, 6, color);
  if (power == Power::Absent) {
    display.drawLine(261, 119, 288, 106, color);
    return;
  }
  if (charging) {
    display.fillTriangle(278, 107, 269, 114, 276, 114, GxEPD_RED);
    display.fillTriangle(273, 118, 282, 111, 275, 111, GxEPD_RED);
    return;
  }
  for (int i = 0; i < bars; ++i) display.fillRect(264 + i * 6, 109, 4, 8, color);
}

// Water drop, 13 x 19 px, tip at the top. A white glint keeps it light.
void drawDrop(int16_t x, int16_t y, uint16_t color) {
  display.fillCircle(x + 6, y + 12, 6, color);
  display.fillTriangle(x + 6, y, x + 1, y + 9, x + 11, y + 9, color);
  display.drawLine(x + 3, y + 12, x + 3, y + 13, GxEPD_WHITE);
  display.drawLine(x + 4, y + 14, x + 5, y + 15, GxEPD_WHITE);
}

// Arrow in a 13 x 13 px box: up, flat or down to the right. Three dots while unknown.
void drawTrend(int16_t x, int16_t y, Trend trend) {
  if (trend == Trend::Unknown) {
    for (int i = 0; i < 3; ++i) display.fillRect(x + i * 5, y + 5, 3, 3, GxEPD_BLACK);
    return;
  }
  if (trend == Trend::Steady) {
    display.fillRect(x, y + 5, 11, 3, GxEPD_BLACK);
    for (int i = 0; i < 3; ++i) {
      display.drawLine(x + 5 + i, y + 1, x + 10 + i, y + 6, GxEPD_BLACK);
      display.drawLine(x + 5 + i, y + 11, x + 10 + i, y + 6, GxEPD_BLACK);
    }
    return;
  }
  bool up = trend == Trend::Rising;
  for (int i = 0; i < 13; ++i) {  // shaft, 3 px wide
    int16_t row = up ? y + 12 - i : y + i;
    display.fillRect(max(0, i - 1) + x, row, i == 0 || i == 12 ? 2 : 3, 1, GxEPD_BLACK);
  }
  display.fillRect(x + 4, up ? y : y + 10, 9, 3, GxEPD_BLACK);
  display.fillRect(x + 10, up ? y : y + 4, 3, 9, GxEPD_BLACK);
}

// Small triangle before the lowest (down) or highest (up) temperature.
void drawMark(int16_t x, int16_t y, bool up) {
  for (int i = 0; i < 5; ++i) display.drawFastHLine(x + 4 - i, up ? y + i : y + 4 - i, 2 * i + 1, GxEPD_BLACK);
}

void drawEmpty() {
  display.setRotation(SCREEN_ROTATION);
  display.setTextWrap(false);
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    text(20, 60, &NotoTitle, GxEPD_RED, "Batterie vide");
    text(20, 86, &NotoSmall, GxEPD_BLACK, "Recharger, puis appuyer.");
  } while (display.nextPage());
}

void drawScreen(const Measure& m) {
  char temp[8] = "--", hum[8] = "--", pres[8] = "--", volts[8] = "", minimum[10] = "", maximum[10] = "", date[32] = "";
  tm now;
  if (localDate(now)) formatDate(date, sizeof(date), now);
  if (m.ahtOk) {
    formatDecimal(temp, sizeof(temp), "%.1f", m.temp);
    snprintf(hum, sizeof(hum), "%.0f%%", m.hum);
  }
  if (m.bmpOk) snprintf(pres, sizeof(pres), "%.0f", m.pres);
  bool humAlert = m.ahtOk && (lroundf(m.hum) < HUM_LOW || lroundf(m.hum) > HUM_HIGH);
  Trend trend = m.bmpOk ? pressureTrend(currentSlot(), m.pres) : Trend::Unknown;
  float low, high;
  bool hasRange = dayRange(currentHour(), low, high);
  if (hasRange) {
    formatDecimal(minimum, sizeof(minimum), "%.1f\xB0", low);
    formatDecimal(maximum, sizeof(maximum), "%.1f\xB0", high);
  }

  Power power = powerState(m.volts);
  if (power == Power::Usb) strcpy(volts, "USB");
  else if (power != Power::Absent) formatDecimal(volts, sizeof(volts), "%.2f V", m.volts);

  display.setRotation(SCREEN_ROTATION);  // 296 x 128
  display.setTextWrap(false);
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);

    // Left: date, temperature, then the lowest and the highest of the last 24 hours
    text(8, 18, &NotoSmall, GxEPD_BLACK, date);
    text(6, 79, &NotoHuge, GxEPD_BLACK, temp);
    text(display.getCursorX() + 3, 47, &NotoTitle, GxEPD_RED, "\xB0" "C");
    if (!m.ahtOk || !m.bmpOk) {
      text(8, 119, &NotoSmall, GxEPD_RED, "V\xE9rifier le capteur");
    } else if (hasRange) {
      drawMark(10, 111, false);
      text(23, 119, &NotoSmall, GxEPD_BLACK, minimum);
      drawMark(88, 111, true);
      text(101, 119, &NotoSmall, GxEPD_BLACK, maximum);
    }

    // Right: humidity, pressure, battery
    display.fillRect(189, 10, 2, 109, GxEPD_BLACK);
    drawDrop(200, 13, humAlert ? GxEPD_RED : GxEPD_BLACK);
    text(219, 33, &NotoValue, humAlert ? GxEPD_RED : GxEPD_BLACK, hum);
    drawTrend(200, 56, trend);
    text(219, 72, &NotoValue, GxEPD_BLACK, pres);
    text(220, 88, &NotoSmall, GxEPD_BLACK, "hPa");
    textRight(256, 119, &NotoSmall, GxEPD_BLACK, volts);
    drawBattery(m.volts, m.charging);
  } while (display.nextPage());
}

void refreshScreen(const Measure& m) {
  Serial.println("Ecran : rafraichissement (15 a 30 s, il clignote)...");
  SPI.begin(EPD_SCK, -1, EPD_MOSI, EPD_CS);  // no MISO: the screen only listens
  display.init(0, true, 50, false);
  uint32_t t0 = millis();
  if (powerState(m.volts) == Power::Empty) drawEmpty();
  else drawScreen(m);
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

#if HAS_SECRETS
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

// Look for the network and join it, one power per try. The LED blinks fast meanwhile.
// Too much power spoils the signal of this board. Measured with diag/wifi_test.cpp, on the
// breadboard, close to the router: 24 connections out of 24 at 8.5 and 11 dBm, none from 13 up. An
// older test, out of the breadboard and further away, preferred 13 dBm and more: hence
// the last try.
bool connectWifi(int tries) {
  constexpr wifi_power_t POWERS[] = {WIFI_POWER_8_5dBm, WIFI_POWER_11dBm, WIFI_POWER_5dBm, WIFI_POWER_15dBm};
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

  for (int i = 0; i < tries; ++i) {
    wifi_power_t power = POWERS[i];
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

void stopWifi() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  digitalWrite(LED_PIN, LOW);
}

bool setClock() {
  if (!connectWifi(3)) return false;
  configTzTime(TIME_ZONE, "pool.ntp.org", "time.nist.gov");
  uint32_t t0 = millis();
  bool done = false;
  while (!done && millis() - t0 < 10000) {
    done = sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED;
    delay(50);
  }
  esp_sntp_stop();
  return done;
}
#endif

// Set the date over Wi-Fi, at power-up then once a week. Costs a few seconds of radio.
void syncDate(const Measure& m) {
#if HAS_SECRETS
  if (currentHour() < nextSync) return;
  if (powerState(m.volts) == Power::Battery && batteryPercent(m.volts) < SYNC_MIN_PERCENT) return;
  Serial.println("Date   : reglage par Wi-Fi...");
  bool done = setClock();
  stopWifi();
  tm date;
  bool known = localDate(date);
  nextSync = currentHour() + (done || known ? SYNC_HOURS : SYNC_RETRY_HOURS);
  if (known) Serial.printf("Date   : %04d-%02d-%02d %02d:%02d%s\n", date.tm_year + 1900, date.tm_mon + 1, date.tm_mday,
                           date.tm_hour, date.tm_min, done ? "" : " (reglage rate, horloge interne)");
  else Serial.println("Date   : inconnue, nouvel essai plus tard");
#endif
}

// Stay reachable for a few minutes. A successful update restarts the chip.
void updateMode() {
#if HAS_SECRETS
  Serial.printf("Mise a jour : connexion a \"%s\"...\n", WIFI_SSID);
  blink(5, 60);  // "you can release the button"
  if (connectWifi(4)) {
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
  stopWifi();
#else
  Serial.println("Mise a jour : creer include/secrets.h d'abord");
  blink(3, 700);
#endif
}

// One cycle: measure, refresh the screen if needed, rest. Returns the next wake-up.
Wake runCycle(Wake wake) {
  ++cycle;
  digitalWrite(LED_PIN, LOW);  // on
  Serial.printf("\n=== inkstation %s, cycle %lu, reveil : %s ===\n", VERSION, cycle, wakeName(wake));

  if (buttonHeld()) updateMode();

  Measure m = readSensors();
  if (m.ahtOk) recordTemp(currentHour(), m.temp);
  if (m.bmpOk) recordPressure(currentSlot(), m.pres);
  Power power = powerState(m.volts);
  Serial.printf("Alim   : %.2f V, %.0f %%%s\n", m.volts, batteryPercent(m.volts),
                power == Power::Usb ? " (USB)" : power == Power::Absent ? " (pas de batterie)" : m.charging ? " (en charge)" : "");
  if (power == Power::Empty) {
    if (powerState(shown.volts) != Power::Empty) refreshScreen(m);
    shown = m;
    return rest(false);  // no timer: wait for a press, once charged
  }
  if (m.ahtOk) Serial.printf("AHT20  : %.2f C, %.1f %% d'humidite\n", m.temp, m.hum);
  else Serial.println("AHT20  : ne repond pas (0x38)");
  if (m.bmpOk) Serial.printf("BMP280 : %.1f hPa\n", m.pres);
  else Serial.println("BMP280 : ne repond pas (0x76 ou 0x77)");

  syncDate(m);
  if (needsRedraw(m, wake)) {
    shownDay = today();
    refreshScreen(m);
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
  setenv("TZ", TIME_ZONE, 1);  // forgotten in deep sleep, unlike the time itself
  tzset();

  // Someone is there: give the serial monitor time to connect.
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (nextWake != Wake::Timer && !Serial && millis() - t0 < 3000) delay(10);
}

void loop() { nextWake = runCycle(nextWake); }
