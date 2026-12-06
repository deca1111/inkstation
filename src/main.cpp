#include <Arduino.h>

// Blue onboard LED of the ESP32-C3 Super Mini.
constexpr uint8_t LED_PIN = 8;

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
}

void loop() {
  digitalWrite(LED_PIN, HIGH);
  Serial.println("LED_PIN = HIGH");
  delay(1000);

  digitalWrite(LED_PIN, LOW);
  Serial.println("LED_PIN = LOW");
  delay(1000);
}
