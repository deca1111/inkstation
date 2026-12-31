# PCB, rev A

One board carries everything (ESP32-C3, charger, sensor, dividers) and sits
behind the screen, on its four holes. Drawn with KiCad 10: open
`inkstation.kicad_pro`.

| File | What it is |
|---|---|
| `inkstation.kicad_sch`, `.kicad_pcb` | the schematic and the board |
| `inkstation.kicad_sym`, `inkstation.pretty/`, `3d/` | symbols, footprints and 3D models of the modules |
| `planche-1-1.pdf` | 1:1 sheet (in French): print it at 100 % and lay the real modules on it |
| `fabrication/inkstation-rev-A.zip` | Gerber and drill files, to upload as they are |

## Ordering

2 layers, 91.8 × 37.5 mm, 1.6 mm thick, 1 oz copper. Any colour, lead-free
HASL is enough. No assembly and no stencil: everything is through-hole.
Smallest track 0.3 mm, vias 0.8 mm with a 0.4 mm hole.

## Parts

| Ref | Part |
|---|---|
| ESP1 | ESP32-C3 Super Mini |
| CHG1 | TP4056 mini USB-C with protection, 17.6 × 13.8 mm |
| SEN1 | AHT20 + BMP280 module, on a 1×4 right-angle header |
| SCR1 | WeAct 2.9" e-paper, on a 2×4 header, with 6 mm spacers |
| R1, R2 | 1 MΩ, cell voltage |
| R3, R4 | 220 kΩ and 330 kΩ, "is the charger plugged in?" |
| R5 | 10 kΩ, pull-up of GPIO2 |
| C1 | 100 nF, cell voltage |

The cell, the button and the switch are wired to the bottom edge. Each wire goes
through the large hole first: it holds the wire so the solder joint does not.

## Before powering it

- **Switch OFF before plugging the USB of the ESP32.** The cell feeds its 5V
  pin, so with the switch on, USB would push 5 V into the charger output.
- B− of the charger goes to the cell only, never to the ground: the protection
  sits between the two.
- The pins differ from the wired prototype: the D/C of the screen is on GPIO2, and
  GPIO1 now tells when the charger is plugged in. The firmware has to follow.
