// inkstation: wake up, measure, refresh the e-paper if needed, sleep again.
// Everything happens in setup(): each wake-up from deep sleep restarts there.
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
};

// RTC memory: survives deep sleep, cleared on power-up or RST.
RTC_DATA_ATTR uint32_t cycle = 0;
RTC_DATA_ATTR uint32_t skipped = 0;  // wake-ups since the last redraw
RTC_DATA_ATTR Measure shown = {};    // what the screen displays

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

Measure readSensors() {
  Measure m = {};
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

void drawScreen(const Measure& m, Wake wake) {
  char temp[8] = "--", hum[8] = "--", pres[8] = "--", status[40];
  if (m.ahtOk) {
    snprintf(temp, sizeof(temp), "%.1f", m.temp);
    snprintf(hum, sizeof(hum), "%.0f%%", m.hum);
  }
  if (m.bmpOk) snprintf(pres, sizeof(pres), "%.0f", m.pres);
  bool ok = m.ahtOk && m.bmpOk;
  snprintf(status, sizeof(status), "%s  #%lu", wakeName(wake), cycle);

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
    if (ok) text(4, 119, &FreeSans9pt7b, GxEPD_BLACK, status);
    else text(4, 119, &FreeSansBold9pt7b, GxEPD_RED, "Capteur : verifier le cablage");
  } while (display.nextPage());
}

void refreshScreen(const Measure& m, Wake wake) {
  Serial.println("Ecran : rafraichissement (15 a 30 s, il clignote)...");
  SPI.begin(EPD_SCK, -1, EPD_MOSI, EPD_CS);  // no MISO: the screen only listens
  display.init(0, true, 50, false);
  uint32_t t0 = millis();
  drawScreen(m, wake);
  uint32_t took = millis() - t0;
  display.hibernate();
  Serial.printf("Ecran : fini en %lu ms\n", took);
  if (took < 5000) Serial.println("  Trop rapide : verifier BUSY (10), VCC et GND de l'ecran");
}

// ---------- sleep ----------
void goToSleep() {
  // A held button would wake the chip at once: wait for its release.
  uint32_t t0 = millis();
  while (digitalRead(BUTTON_PIN) == LOW && millis() - t0 < 10000) delay(20);
  delay(50);  // debounce
  if (digitalRead(BUTTON_PIN) == HIGH) {
    esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(1ULL << BUTTON_PIN, ESP_GPIO_WAKEUP_GPIO_LOW);
  } else {
    Serial.println("Bouton bloque a la masse : reveil par la minuterie seulement");
  }
  esp_sleep_enable_timer_wakeup(SLEEP_SECONDS * 1000000ULL);  // microseconds

  Serial.printf("Sommeil profond pour %lu s (ou jusqu'au bouton)\n", SLEEP_SECONDS);
  Serial.flush();
  delay(100);
  digitalWrite(LED_PIN, HIGH);  // off
  esp_deep_sleep_start();
}

void setup() {
  Wake wake = wakeReason();
  ++cycle;
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);  // on

  // Someone is there: give the serial monitor time to connect.
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (wake != Wake::Timer && !Serial && millis() - t0 < 3000) delay(10);
  Serial.printf("\n=== Cycle %lu, reveil : %s ===\n", cycle, wakeName(wake));

  Measure m = readSensors();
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
  goToSleep();
}

// Never reached: every wake-up restarts from setup().
void loop() {}
