#include <Arduino.h>
#include <SPI.h>
#include <GxEPD2_3C.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSans9pt7b.h>

// --- Wiring: WeAct 2.9" black/white/red e-paper -> ESP32-C3 Super Mini ---
constexpr int8_t EPD_SCK  = 4;   // "SCL" on the screen (SPI clock, not I2C)
constexpr int8_t EPD_MOSI = 6;   // "SDA" on the screen (SPI data, not I2C)
constexpr int8_t EPD_CS   = 7;   // chip select, active low
constexpr int8_t EPD_DC   = 1;   // LOW = command, HIGH = data
constexpr int8_t EPD_RST  = 3;   // reset, active low
constexpr int8_t EPD_BUSY = 10;  // HIGH while the screen refreshes

// 3-color driver for the SSD1680 128x296 panel, with a full-screen buffer.
GxEPD2_3C<GxEPD2_290_C90c, GxEPD2_290_C90c::HEIGHT> display(
    GxEPD2_290_C90c(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));

// Prints `text` horizontally centered at baseline y.
void printCentered(const char* text, int16_t y) {
  int16_t x1, y1;
  uint16_t w, h;
  display.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
  display.setCursor((display.width() - w) / 2 - x1, y);
  display.print(text);
}

void drawHello() {
  display.setRotation(1);  // landscape: 296 x 128
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.drawRect(4, 4, display.width() - 8, display.height() - 8, GxEPD_BLACK);
    display.drawRect(8, 8, display.width() - 16, display.height() - 16, GxEPD_RED);

    display.setFont(&FreeSansBold18pt7b);
    display.setTextColor(GxEPD_BLACK);
    printCentered("Bonjourno", 58);

    display.setFont(&FreeSans9pt7b);
    display.setTextColor(GxEPD_RED);
    printCentered("Boubou & Boubou", 98);
  } while (display.nextPage());
}

void setup() {
  Serial.begin(115200);
  delay(1500);  // leave time to open the serial monitor
  Serial.println("Jalon 1 : Bonjourno");

  SPI.begin(EPD_SCK, -1, EPD_MOSI, EPD_CS);  // no MISO: the screen only listens
  display.init(115200, true, 50, false);

  uint32_t start = millis();
  drawHello();
  Serial.printf("Refresh took %lu ms\n", millis() - start);

  display.hibernate();  // deep sleep for the screen: ~0 uA, image stays
  Serial.println("Screen hibernating. Unplug the USB: the image stays.");
}

void loop() {}
