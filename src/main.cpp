#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include <esp_sleep.h>

// --- Wiring: AHT20 + BMP280 module -> ESP32-C3 Super Mini (I2C bus) ---
constexpr int8_t I2C_SDA = 20;  // data line
constexpr int8_t I2C_SCL = 21;  // clock line

// --- Wake button: between GPIO5 and GND (LOW = pressed) ---
// On the C3, only GPIO0 to GPIO5 can end a deep sleep.
constexpr uint8_t BUTTON_PIN = 5;
constexpr uint8_t LED_PIN = 8;  // onboard blue LED, active low: on = awake

constexpr uint8_t AHT_ADDR = 0x38;
constexpr uint8_t BMP_ADDRS[] = {0x77, 0x76};  // depends on the module

constexpr uint32_t PERIOD_MS = 2000;
constexpr uint32_t AWAKE_MS = 15000;  // time awake after the start or the last press

// RTC memory: survives deep sleep, cleared on power-up.
RTC_DATA_ATTR uint32_t buttonWakes = 0;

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

void printMeasurements() {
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
}

void goToSleep() {
  Serial.println("Sommeil profond. Appuie sur le bouton pour me reveiller.");
  Serial.flush();
  delay(100);
  digitalWrite(LED_PIN, HIGH);  // off

  // The internal pull-up holds the pin HIGH, a press pulls it to GND.
  esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(1ULL << BUTTON_PIN, ESP_GPIO_WAKEUP_GPIO_LOW);
  esp_deep_sleep_start();  // never returns: a wake-up restarts from setup()
}

void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);  // on

  bool wokenByButton = esp_sleep_get_wakeup_causes() & (1UL << ESP_SLEEP_WAKEUP_GPIO);
  if (wokenByButton) ++buttonWakes;

  // USB is off during deep sleep: give the monitor time to reconnect.
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 5000) delay(10);

  Serial.printf("\n=== %s (reveils par le bouton : %lu) ===\n",
                wokenByButton ? "REVEIL PAR LE BOUTON" : "Demarrage", buttonWakes);

  Wire.begin(I2C_SDA, I2C_SCL);
}

void loop() {
  static uint32_t awakeSince = millis();
  static uint32_t lastPrint = millis() - PERIOD_MS;
  static bool wasPressed = false;

  bool pressed = digitalRead(BUTTON_PIN) == LOW;
  if (pressed != wasPressed) {
    Serial.println(pressed ? "  Bouton : appuye" : "  Bouton : relache");
    wasPressed = pressed;
  }
  if (pressed) awakeSince = millis();  // also: never fall asleep on a held button

  if (millis() - lastPrint >= PERIOD_MS) {
    lastPrint = millis();
    printMeasurements();
  }

  if (millis() - awakeSince >= AWAKE_MS) goToSleep();
  delay(20);  // also debounces the button
}
