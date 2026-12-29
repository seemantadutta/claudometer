# Claudometer v1, as built

The version that hangs under the monitor and works, December 28, 2026.

![Overview](overview.png)

## No button in this version

**v1 was built without the physical button on the back.** The round hole for it is left open, which also helps air through the case.

- **Why:** the button's holder clicked onto two thin fins that flexed when the button was pushed, so the button came apart. The fins later broke off.
- **Instead:** the Windows app switches between Claude, Codex and both over USB.
- **Later:** a redesigned back with a solid button seat is ready to try. See "Planned: red back with a button" below.

## What to print

| # | File | Parts | Color | Walls / infill |
|---|---|---|---|---|
| 1 | `print-files/1-case-blue.3mf` | Case | Misty Blue | 3 / 15% |
| 2 | `print-files/2-back-red.3mf` | Back with squeeze latches | Red | 3 / 15% |
| 3 | `print-files/3-screen-frame-red.3mf` | Screen frame | Red | 3 / 15% |
| 4 | `print-files/4-ball-socket-ring.3mf` | Ball, socket, tightening ring | Misty Blue | 5 / 60%, ball 100% |
| 5 | `print-files/5-monitor-clip-8plus.3mf` | Monitor clip, marked 8+ | Misty Blue | 4 / 100% |

- Everything is PETG Basic on the Bambu X2D, with 0.2 mm layers and supports off. The parts already lie the right way.
- The Misty Blue parts are colored #688197 in the print files and the 3D model. That is the value Bambu Studio uses for PETG Basic Misty Blue (30108). The slicer still prints with whichever filament you assign.
- Seam: use Aligned, and paint a short strip on a hidden side. On the case, that is the sloped edge below the card slot.
- The back's file still has the two thin fins for the old button. They broke off on the real one, and v1 works without them.

## What to buy or reuse

| Item | How many | Where |
|---|---|---|
| Seeed XIAO ESP32-S3 Sense, camera board removed | 1 | Upside down on the back |
| 10 mm cube heat sink | 1 | On the XIAO |
| 1.8 inch 128 x 160 TFT, ST7735 (Vetco, model MSP1804) | 1 | Behind the frame. Solder pad J1 stays open. |
| M4 x 8 pan head + nut | 1 | Socket to clip. Nothing longer, it could reach the monitor. |
| M4 x 15 pan head + nut | 2 | Through the ball into the case, and on the ring |
| Wire, 80 mm | 8 | Screen to XIAO |
| USB-C cable | 1 | Power and data |

The screws are nylon for now.

## Wiring

![Wiring](wiring/wiring-diagram.png)

| Screen | XIAO |
|---|---|
| RST | D0 |
| CS | D1 |
| D/C | D3 |
| DIN | D10 |
| CLK | D8 |
| VCC | 5V |
| BL | 3V3 |
| GND | GND |

This is the wiring without a button. The planned back below adds two wires.

`wiring/perfboard-strips-planned.png` shows the planned fix for the bare header joints. It isn't built yet.

## Build order

1. Screw the socket to the clip, with the nut on the monitor side.
2. Put a nut in the pocket inside the case roof, and screw the ball on from the top. Tighten it while the case is empty.
3. Snap the frame onto the case, and push the screen board onto its four pins.
4. Solder the 8 wires. Check 5V, 3V3 and GND for shorts with a meter before you plug in.
5. Tip the XIAO into the back, USB end first, until it clicks.
6. Plug in USB and check the screen. Then click the back on.
7. Slide the ring over the socket, push the ball in, and tighten the ring's screw.
8. Ease the clip onto the monitor's bottom edge.

To open the pod, squeeze both side latches and pull the back off.

## Planned: red back with a button

**Not printed or tested yet.** Everything is in `later-options/back-with-button/`. This back fits the same blue case and replaces the v1 back.

![How it goes together](later-options/back-with-button/how-it-goes-together.png)

| Print order | File | What it is |
|---|---|---|
| 1 | `1-seat-test-and-lock-bar.3mf` | A small plate with the same button seat, plus the lock bar. Try the fit here first. |
| 2 | `2-back-with-button-seat-red.3mf` | The full red back, once the test fits |
| 3 | `3-button-cap-and-lock-bar.3mf` | Button cap and lock bar in Misty Blue, if you need new ones |

- **How it works:** the switch sits in a seat that is part of the back, and one bar locks it from behind. A push lands on solid walls, not on springy fins.
- **Switch:** 12 x 12 mm tactile switch, 7.27 mm tall. The seat fits a square body up to 3.9 mm tall. That height hasn't been measured yet.
- **Extra wires:** two, 50 mm each. One goes from D4 to a switch leg, the other from GND to the diagonal leg. See `wiring-with-button.png`.
- **Software:** the firmware already reads a button on D4, so it needs no change.

## 3D model files

- `model/` has STEP files of every printed part, plus `claudometer-v1-complete.step` with the monitor edge and electronics. They open in Fusion, FreeCAD, Onshape and similar.

## Known weak spots

- The 8+ clip is a bit too tight. `later-options/monitor-clip-10plus.3mf` is a looser one that fits the same joint. It hasn't been printed yet.
- The ball can work loose on the case roof. Loosen the ring before you turn the pod.
- Nothing here is load tested. Check the clip and the ball now and then.
