# inkstation

A small battery-powered e-paper station that shows temperature, humidity and
air pressure. It wakes up, reads the sensor, refreshes the screen only when
needed, then goes back to deep sleep for months of battery life.

This is my first electronics project, built step by step to learn how each
part works (buses, deep sleep, power, enclosure design).

## Hardware

| Part | Notes |
|---|---|
| ESP32-C3 Super Mini | Wi-Fi/BLE microcontroller, native USB |
| WeAct 2.9" e-paper, black/white/red, 296×128 | SPI, keeps the image without power |
| AHT20 + BMP280 module | temperature, humidity, pressure over I²C |
| TP4056 USB-C charger with protection | charges a 3.7 V LiPo cell |
| LiPo battery 3.7 V | capacity chosen with the enclosure |

The enclosure is designed in Fusion 360 and 3D-printed.

## Software

[PlatformIO](https://platformio.org/) with the Arduino framework.

## Status

| Milestone | Goal | State |
|---|---|---|
| 0 | Toolchain set up, onboard LED blinks a word in Morse | in progress |
| 1 | "Hello World" on the e-paper screen | — |
| 2 | Sensor readings in the serial monitor | — |
| 3 | First working thermometer on screen | — |
| 4 | Deep sleep and smart refresh | — |
| 5 | Running on battery, battery level shown | — |
| 6 | 3D-printed enclosure | — |

The design notes (in French) live in [`docs/superpowers/specs`](docs/superpowers/specs).

## License

[MIT](LICENSE)
