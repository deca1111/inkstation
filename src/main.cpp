#include <Arduino.h>
#include <SPI.h>
#include <GxEPD2_3C.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <esp_sleep.h>

// --- Wiring: WeAct 2.9" black/white/red e-paper -> ESP32-C3 Super Mini ---
constexpr int8_t EPD_SCK  = 4;   // "SCL" on the screen (SPI clock, not I2C)
constexpr int8_t EPD_MOSI = 6;   // "SDA" on the screen (SPI data, not I2C)
constexpr int8_t EPD_CS   = 7;   // chip select, active low
constexpr int8_t EPD_DC   = 1;   // LOW = command, HIGH = data
constexpr int8_t EPD_RST  = 3;   // reset, active low
constexpr int8_t EPD_BUSY = 10;  // HIGH while the screen refreshes

// Time spent in deep sleep between two wake-ups.
constexpr uint32_t SLEEP_SECONDS = 30;

// RTC memory: survives deep sleep, cleared on power-up or RST.
RTC_DATA_ATTR uint32_t wakeCount = 0;
RTC_DATA_ATTR uint64_t aliveMs = 0;  // time accumulated over the previous cycles

GxEPD2_3C<GxEPD2_290_C90c, GxEPD2_290_C90c::HEIGHT> display(
    GxEPD2_290_C90c(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));

// Why did the chip start this time? The causes come as a bitmask (one bit per source).
const char* wakeReason() {
  uint32_t causes = esp_sleep_get_wakeup_causes();
  if (causes & (1UL << ESP_SLEEP_WAKEUP_TIMER)) return "minuterie";
  // No real source (empty, or only the "undefined" bit): power-up or RST, not a wake-up.
  if ((causes & ~(1UL << ESP_SLEEP_WAKEUP_UNDEFINED)) == 0) return "demarrage";
  return "autre";
}

// GFX fonts are ASCII only: draw the degree sign by hand, then "C".
void printDegreeC(uint16_t color) {
  int16_t x = display.getCursorX();
  int16_t y = display.getCursorY();
  display.drawCircle(x + 5, y - 14, 3, color);
  display.drawCircle(x + 5, y - 14, 2, color);  // second circle = thicker ring
  display.setCursor(x + 11, y);
  display.print("C");
}

void drawStatus(float chipTemp) {
  char line[40];

  display.setRotation(1);  // landscape: 296 x 128
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.drawRect(4, 4, display.width() - 8, display.height() - 8, GxEPD_BLACK);

    display.setFont(&FreeSansBold18pt7b);
    display.setTextColor(GxEPD_BLACK);
    display.setCursor(14, 38);
    display.printf("Cycle %lu", wakeCount);

    display.setFont(&FreeSansBold12pt7b);
    display.setTextColor(GxEPD_RED);
    display.setCursor(14, 72);
    display.printf("Puce : %.1f ", chipTemp);
    printDegreeC(GxEPD_RED);

    display.setFont(&FreeSans9pt7b);
    display.setTextColor(GxEPD_BLACK);
    display.setCursor(14, 96);
    display.printf("Reveil : %s", wakeReason());

    uint32_t aliveS = (aliveMs + millis()) / 1000;
    snprintf(line, sizeof(line), "En vie depuis %lu min %02lu s", aliveS / 60, aliveS % 60);
    display.setCursor(14, 117);
    display.print(line);
  } while (display.nextPage());
}

// --- Debug helpers: onboard LED (active low) + timestamped logs ---
constexpr uint8_t LED_PIN = 8;

void logStep(const char* step) {
  Serial.printf("[%6lu ms] %s\n", millis(), step);
}

void blinkLed(uint8_t times) {
  for (uint8_t i = 0; i < times; ++i) {
    digitalWrite(LED_PIN, LOW);   // on
    delay(80);
    digitalWrite(LED_PIN, HIGH);  // off
    delay(80);
  }
}

void setup() {
  ++wakeCount;
  pinMode(LED_PIN, OUTPUT);
  blinkLed(3);                  // "I'm starting"
  digitalWrite(LED_PIN, LOW);   // LED stays on while awake

  Serial.begin(115200);
  const char* reason = wakeReason();
  if (strcmp(reason, "demarrage") == 0) {
    // After power-up or RST, give the serial monitor up to 5 s to connect.
    uint32_t t0 = millis();
    while (!Serial && millis() - t0 < 5000) delay(10);
  }

  float chipTemp = temperatureRead();  // chip die temperature, not the room
  Serial.printf("\n=== Cycle %lu, reveil : %s, puce %.1f C ===\n", wakeCount, reason, chipTemp);

  logStep("SPI.begin");
  SPI.begin(EPD_SCK, -1, EPD_MOSI, EPD_CS);
  logStep("display.init");
  display.init(115200, true, 50, false);

  logStep("draw start");
  uint32_t t0 = millis();
  drawStatus(chipTemp);
  Serial.printf("[%6lu ms] draw done, refresh took %lu ms (expected ~15000)\n", millis(), millis() - t0);
  Serial.printf("[%6lu ms] BUSY pin now reads %s\n", millis(), digitalRead(EPD_BUSY) ? "HIGH" : "LOW");

  display.hibernate();
  logStep("display hibernating");

  // Count this cycle (awake time so far + the sleep to come), then sleep.
  aliveMs += millis() + SLEEP_SECONDS * 1000ULL;
  Serial.printf("[%6lu ms] sleeping %lu s...\n", millis(), SLEEP_SECONDS);
  Serial.flush();
  digitalWrite(LED_PIN, HIGH);  // LED off: going to sleep
  esp_sleep_enable_timer_wakeup(SLEEP_SECONDS * 1000000ULL);  // microseconds
  esp_deep_sleep_start();
}

// Never reached: every wake-up restarts from setup().
void loop() {}
