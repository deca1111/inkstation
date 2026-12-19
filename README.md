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

## Assembly simulator

A small 3D simulator of the build runs in the browser: every part at real
size on a cutting mat, wires you can follow and drag around, and a simplified
model of the battery, the deep-sleep cycle and the e-paper refresh. A design
mode resizes the perfboard, lets you move blocks on its hole grid and swap
connectors (straight Dupont, right-angle header, soldered wires) to estimate
the size of the electronics before drawing the enclosure. In that mode each
part gets a 3D handle (move and rotate on three axes, world or local frame),
and translucent boxes and cylinders help rough out the shape of the object.
Layouts can be saved in the browser or, in Chrome and Edge, straight into a
folder you pick (choose `sim/configs` to keep them in the repo); they can also be
exported to or imported from a JSON file
(files listed in `sim/configs/index.json` show up in the app), and every change
can be undone with Ctrl+Z.

The page also exposes a small scripting API, `window.ink` (type `ink.help()`
in the browser console): framed camera views, part positions in mm, collision
and "does it fit" checks, dimension lines and custom shapes such as extruded
side profiles. It is what Claude uses to work in the simulator alongside you.
Parametric enclosure designs live in `sim/designs/` and run in the page with
`await ink.run('designs/cube-compact.js', { D: 50, H: 52 })` (current proposal:
60° bevel, body + screwed bottom plate) or `designs/cube-biseau.js` (v2).

Cables are routed automatically inside the enclosure (shortest free path on a
2.5 mm grid). The **Câbles** section of the design panel, or `ink.cables()`,
gives each cable's real length, the Dupont length to buy, the free room in
front of each plug (14 mm housing + 6 mm to bend the wire) and anything in the
way. Display settings (mode, cables, mug, labels, open panels, camera) are kept
across reloads. Move blocks on the perfboard (drag them, or `ink.block('sensor', [17, 3])`)
and the report updates.

```
python sim/serve.py
```

Then open http://localhost:8123. The small server (standard library only) also
keeps every browser open on it in sync, live, and lets "Enregistrer" write
straight into `sim/configs`. Plain `python -m http.server 8123 --directory sim`
still works, without those two extras.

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
