#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>

// --- Wiring: AHT20 + BMP280 module -> ESP32-C3 Super Mini (I2C bus) ---
constexpr int8_t I2C_SDA = 20;  // data line
constexpr int8_t I2C_SCL = 21;  // clock line

constexpr uint8_t AHT_ADDR = 0x38;
constexpr uint8_t BMP_ADDRS[] = {0x77, 0x76};  // depends on the module

constexpr uint32_t PERIOD_MS = 2000;

Adafruit_AHTX0 aht;           // temperature + humidity
Adafruit_BMP280 bmp(&Wire);   // pressure + temperature

bool ahtReady = false;
bool bmpReady = false;
uint8_t bmpAddr = 0;

// True if a device acknowledges this address.
bool answers(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

// Start the sensors that are not running yet. A chip that went silent (loose
// wire) has lost its settings, so it is started again when it comes back.
void connectSensors() {
  if (!answers(AHT_ADDR)) ahtReady = false;
  else if (!ahtReady) ahtReady = aht.begin(&Wire);

  if (bmpReady && !answers(bmpAddr)) bmpReady = false;
  if (!bmpReady) {
    for (uint8_t addr : BMP_ADDRS) {
      if (answers(addr) && bmp.begin(addr)) {
        bmpAddr = addr;
        bmpReady = true;
        delay(100);  // first measurement
        break;
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 5000) delay(10);  // give the monitor time to connect

  Wire.begin(I2C_SDA, I2C_SCL);
}

void loop() {
  connectSensors();
  Serial.printf("[%6lu ms]\n", millis());

  sensors_event_t humidity, temperature;
  if (ahtReady && aht.getEvent(&humidity, &temperature)) {
    Serial.printf("  AHT20  : %5.2f C   %5.1f %% d'humidite\n",
                  temperature.temperature, humidity.relative_humidity);
  } else {
    Serial.println("  AHT20  : ne repond pas (0x38)");
  }

  if (bmpReady) {
    Serial.printf("  BMP280 : %5.2f C   %6.1f hPa\n",
                  bmp.readTemperature(), bmp.readPressure() / 100.0f);
  } else {
    Serial.println("  BMP280 : ne repond pas (0x76 ou 0x77)");
  }

  // The ESP32-C3 heats itself: compare it with the two sensors.
  Serial.printf("  Puce   : %5.1f C\n", temperatureRead());

  delay(PERIOD_MS);
}
