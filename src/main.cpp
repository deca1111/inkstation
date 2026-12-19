#include <Arduino.h>
#include <Wire.h>

// --- Wiring: AHT20 + BMP280 module -> ESP32-C3 Super Mini (I2C bus) ---
constexpr int8_t I2C_SDA = 20;  // data line
constexpr int8_t I2C_SCL = 21;  // clock line

// Knock on every possible 7-bit address and list the ones that answer.
void scanBus() {
  uint8_t found = 0;
  for (uint8_t addr = 1; addr < 127; ++addr) {
    Wire.beginTransmission(addr);
    // 0 means a device acknowledged its address (ACK); anything else means silence.
    if (Wire.endTransmission() == 0) {
      Serial.printf("  trouve : 0x%02X\n", addr);
      ++found;
    }
  }
  Serial.printf("  -> %u peripherique(s)\n", found);
}

void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 5000) delay(10);  // give the monitor time to connect

  Wire.begin(I2C_SDA, I2C_SCL);
}

// Scan again and again: a loose wire shows up as an address that comes and goes.
void loop() {
  Serial.printf("[%6lu ms] Scan du bus I2C...\n", millis());
  scanBus();
  delay(3000);
}
