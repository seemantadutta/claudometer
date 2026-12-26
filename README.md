# Claudometer

A desk gadget built on a Seeed Studio XIAO ESP32-S3. This first step only tests
the screen, the button and the USB link on a breadboard.

## Wiring

| Part   | Pin | XIAO pin    | Notes                                       |
|--------|-----|-------------|---------------------------------------------|
| Screen | RST | D0 (GPIO1)  |                                             |
| Screen | CS  | D1 (GPIO2)  |                                             |
| Screen | D/C | D3 (GPIO4)  |                                             |
| Screen | DIN | D10 (GPIO9) |                                             |
| Screen | CLK | D8 (GPIO7)  |                                             |
| Screen | VCC | 5V          | Only because jumper J1 on the board is open |
| Screen | BL  | 3V3         |                                             |
| Screen | GND | GND         |                                             |
| Button | 1   | D4 (GPIO5)  | Uses the internal pull-up, no resistor      |
| Button | 2   | GND         |                                             |

The screen is a 1.8" 128x160 SPI TFT with an ST7735 driver, used in landscape.
A screen board with J1 shorted takes 3.3V only.

## Commands

Run these in the project folder:

| Task                    | Command                  |
|-------------------------|--------------------------|
| Build                   | `pio run`                |
| Find the COM port       | `pio device list`        |
| Upload                  | `pio run -t upload`      |
| Open the serial monitor | `pio device monitor`     |

If the build stops with `No module named 'intelhex'`, install the missing package
into PlatformIO's own Python, then build again (PowerShell):

```powershell
& "$HOME\.platformio\penv\Scripts\python.exe" -m pip install intelhex
```

Add `--upload-port COMx` or `--port COMx` if PlatformIO picks the wrong port.
Press Ctrl+C to close the monitor.

If the upload cannot connect, hold BOOT, tap RESET, release BOOT, and upload again.

## What the test shows

1. **Edge test:** a green frame touches all four edges, with a label in each corner.
2. **Colour test:** each patch matches its name.
3. **Sample view:** the Claude and Codex columns, with made-up numbers.

Each button press moves one page. A line sent from the serial monitor comes back
as `XIAO heard: ...`.

If the edges or colours are wrong, change `SCREEN_TYPE` in `src/main.cpp`. If the
picture is upside down, change `SCREEN_ROTATION` from 1 to 3.
