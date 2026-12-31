# inkstation

A small battery-powered e-paper station that shows temperature, humidity and
air pressure. It wakes up, reads the sensor, refreshes the screen only when
needed, then goes back to deep sleep for months of battery life.

This is my first electronics project, built step by step to learn how each
part works (buses, deep sleep, power, enclosure design).

<p align="center">
  <img src="docs/images/jalon-1-bonjourno.jpg" alt="The 2.9 inch e-paper screen showing 'Bonjourno' in black and 'Boubou &amp; Boubou' in red" width="360">
  <br><em>Milestone 1: first text on the black/white/red e-paper screen.</em>
</p>

## Hardware

| Part | Notes |
|---|---|
| ESP32-C3 Super Mini | Wi-Fi/BLE microcontroller, native USB |
| WeAct 2.9" e-paper, black/white/red, 296×128 | SPI, keeps the image without power |
| AHT20 + BMP280 module | temperature, humidity, pressure over I²C |
| TP4056 USB-C charger with protection | charges the cell in place over USB-C |
| 18650 Li-ion cell (LiitoKala 34B, 3400 mAh) | in a standard holder |

The enclosure is designed in Fusion 360 and 3D-printed.

## Software

[PlatformIO](https://platformio.org/) with the Arduino framework.

## Dry-fit in 3D

The build is laid out in [dryfit](https://github.com/deca1111/dryfit), a 3D
workbench in the browser: every part at real size on a cutting mat, the
perfboard and its wiring, the cables with the Dupont lengths to buy, the
enclosure designs, and a simulation of the battery, the deep-sleep cycle and
the e-paper refresh.

The dryfit project of this station lives in [`hardware/dryfit/`](hardware/dryfit):
`dryfit.json` (the parts, the perfboard and its nets, the wires), `variants/`
(the saved layouts), `enclosures/` (parametric enclosure scripts, the current
proposal is `compact-cube.js`) and `firmware/stub.js` (the wake cycle played
against the simulated parts). With dryfit cloned next to this repo:

```
python ../dryfit/dryfit.py hardware/dryfit
```

## PCB

A board that carries every module behind the screen lives in
[`hardware/pcb/`](hardware/pcb) (KiCad 10), with its fabrication files. Rev A has
not been built yet.

## Status

| Milestone | Goal | State |
|---|---|---|
| 0 | Toolchain set up, onboard LED blinks a word in Morse | done |
| 1 | "Hello World" on the e-paper screen | done |
| 2 | Sensor readings in the serial monitor | next |
| 3 | First working thermometer on screen | — |
| 4 | Deep sleep and smart refresh | 4a done (demo without sensor) |
| 5 | Running on battery, battery level shown | — |
| 6 | 3D-printed enclosure | — |

The design notes (in French) live in [`docs/superpowers/specs`](docs/superpowers/specs).

## License

[MIT](LICENSE)
