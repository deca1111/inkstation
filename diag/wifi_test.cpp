// Wi-Fi test: tries to connect at each transmit power, and counts the successes.
// Starts by itself and never stops: no button, screen or sensor needed, so that the
// board can be tested alone, on a USB cable, out of the breadboard.
//   pio run -e wifitest -t upload -t monitor
#include <Arduino.h>
#include <WiFi.h>
#include "secrets.h"

constexpr uint8_t LED_PIN = 8;  // active low
constexpr int TRIES = 4;
constexpr uint32_t TIMEOUT_MS = 6000;
constexpr wifi_power_t POWERS[] = {WIFI_POWER_2dBm,  WIFI_POWER_5dBm,  WIFI_POWER_8_5dBm, WIFI_POWER_11dBm,
                                   WIFI_POWER_13dBm, WIFI_POWER_15dBm, WIFI_POWER_17dBm,  WIFI_POWER_19_5dBm};

volatile int reason = 0;  // why the last connection failed

int findNetwork() {
  int found = WiFi.scanNetworks();
  int best = -1;
  for (int i = 0; i < found; ++i) {
    if (WiFi.SSID(i) == WIFI_SSID && (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best))) best = i;
  }
  return best;
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 5000) delay(10);
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) { reason = info.wifi_sta_disconnected.reason; },
               ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
}

void loop() {
  static int round = 0;
  Serial.printf("\n===== Test Wi-Fi, tour %d =====\n", ++round);
  int network = findNetwork();
  if (network < 0) {
    Serial.println("Reseau introuvable : verifier WIFI_SSID (2,4 GHz)");
    delay(3000);
    return;
  }
  uint8_t bssid[6];
  memcpy(bssid, WiFi.BSSID(network), sizeof(bssid));
  int32_t channel = WiFi.channel(network);
  Serial.printf("Signal recu : %d dBm, canal %d, securite %d (3 = WPA2)\n", static_cast<int>(WiFi.RSSI(network)),
                static_cast<int>(channel), static_cast<int>(WiFi.encryptionType(network)));

  int total = 0;
  for (wifi_power_t power : POWERS) {
    int ok = 0;
    Serial.printf("%5.1f dBm :", static_cast<int>(power) / 4.0f);
    for (int i = 0; i < TRIES; ++i) {
      digitalWrite(LED_PIN, LOW);  // on during a try
      WiFi.setTxPower(power);
      reason = 0;
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD, channel, bssid);
      uint32_t t0 = millis();
      while (WiFi.status() != WL_CONNECTED && reason == 0 && millis() - t0 < TIMEOUT_MS) delay(10);
      if (WiFi.status() == WL_CONNECTED) {
        ++ok;
        Serial.printf("  OK (%lu ms)", millis() - t0);
      } else {
        int why = reason;
        Serial.printf("  %s", why ? WiFi.STA.disconnectReasonName(static_cast<wifi_err_reason_t>(why)) : "PAS DE REPONSE");
      }
      WiFi.disconnect();
      digitalWrite(LED_PIN, HIGH);
      delay(400);
    }
    total += ok;
    Serial.printf("  -> %d/%d\n", ok, TRIES);
  }
  Serial.printf("Total : %d connexions sur %d essais\n", total, TRIES * static_cast<int>(sizeof(POWERS) / sizeof(POWERS[0])));
}
