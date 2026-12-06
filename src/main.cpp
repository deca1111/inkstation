#include <Arduino.h>

// Blue onboard LED of the ESP32-C3 Super Mini, wired active-low.
constexpr uint8_t LED_PIN = 8;
constexpr uint8_t LED_ON = LOW;
constexpr uint8_t LED_OFF = HIGH;

// Word blinked in a loop.
const char* const WORD = "BOUBOU";

// Base Morse time unit, in milliseconds (one BOUBOU cycle = 76 units).
constexpr uint32_t UNIT_MS = 200;

// Morse code of A..Z, '.' = dot, '-' = dash.
static const char* const LETTERS[26] = {
  ".-",   // A
  "-...", // B
  "-.-.", // C
  "-..",  // D
  ".",    // E
  "..-.", // F
  "--.",  // G
  "....", // H
  "..",   // I
  ".---", // J
  "-.-",  // K
  ".-..", // L
  "--",   // M
  "-.",   // N
  "---",  // O
  ".--.", // P
  "--.-", // Q
  ".-.",  // R
  "...",  // S
  "-",    // T
  "..-",  // U
  "...-", // V
  ".--",  // W
  "-..-", // X
  "-.--", // Y
  "--..", // Z
};

// Morse code of 0..9.
static const char* const DIGITS[10] = {
  "-----", ".----", "..---", "...--", "....-",
  ".....", "-....", "--...", "---..", "----.",
};

// Returns the Morse code of c (A-Z, a-z, 0-9), or nullptr if unsupported.
const char* morseFor(char c) {
  if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
  if (c >= 'A' && c <= 'Z') return LETTERS[c - 'A'];
  if (c >= '0' && c <= '9') return DIGITS[c - '0'];
  return nullptr;
}

// One symbol: LED on for `units`, then off for 1 unit (gap inside a letter).
void blinkSymbol(uint32_t units) {
  digitalWrite(LED_PIN, LED_ON);
  delay(units * UNIT_MS);
  digitalWrite(LED_PIN, LED_OFF);
  delay(UNIT_MS);
}

// Blinks `word` with standard timings:
// dot = 1, dash = 3, gap inside a letter = 1, between letters = 3, between words = 7.
void blinkMorse(const char* word) {
  for (const char* p = word; *p != '\0'; ++p) {
    if (*p == ' ') {
      delay(4 * UNIT_MS);  // 3 already elapsed after the previous letter -> 7
      continue;
    }

    const char* code = morseFor(*p);
    if (code == nullptr) {
      Serial.printf("[%8lu ms] '%c' : unsupported, skipped\n", millis(), *p);
      continue;
    }

    Serial.printf("[%8lu ms] %c  %s\n", millis(), *p, code);
    for (const char* s = code; *s != '\0'; ++s) {
      blinkSymbol(*s == '-' ? 3 : 1);
    }
    delay(2 * UNIT_MS);  // 1 already elapsed after the last symbol -> 3
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LED_OFF);
}

void loop() {
  blinkMorse(WORD);
  Serial.printf("[%8lu ms] -- end of word --\n", millis());
  delay(4 * UNIT_MS);  // 3 already elapsed after the last letter -> 7
}
