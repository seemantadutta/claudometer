# Claudometer

A desk gadget that shows Claude and Codex usage on a small screen, built on a
Seeed Studio XIAO ESP32-S3. A small PC app sends the numbers to it over USB.

<img src="docs/pod.jpg" width="400" alt="The finished pod under a monitor, showing Claude usage and the weather">

## What it shows

| Both | Claude | Codex |
|---|---|---|
| ![Claude and Codex next to each other](docs/screens/view-both.png) | ![The Claude creature walks under a partly cloudy sky](docs/screens/view-claude.gif) | ![The Codex creature walks under an overcast sky](docs/screens/view-codex.gif) |

The creatures dress for the weather in your area:

| Sunny | Rain | Snow |
|---|---|---|
| ![The creature with sunglasses](docs/screens/sunny.gif) | ![The creature with an umbrella](docs/screens/rain.gif) | ![The creature with a parka and boots](docs/screens/snow.gif) |

| Wind | Night | Tornado and flood alerts |
|---|---|---|
| ![Lines of wind blow past, and the snow drifts sideways](docs/screens/snow-and-wind.gif) | ![The moon with stars that twinkle](docs/screens/night.gif) | ![A moving tornado with the words tornado warning](docs/screens/tornado-warning.gif) |

There are also two small games, played with the keyboard of your PC:

| Bug Jump | Bug River |
|---|---|
| ![The Claude creature jumps over red bugs](docs/screens/bug-jump.gif) | ![The Claude creature flies up a river and shoots bugs](docs/screens/bug-river.gif) |

See [what you can expect to see](docs/features.md) for every view, colour and kind of
weather, with pictures.

## Wiring

![Wiring diagram: the XIAO ESP32-S3, the screen and the button](docs/wiring.svg)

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

The button is optional. Without it, choose the view in the PC app.

## Enclosure

![The enclosure: a red and blue pod on a ball joint, clipped to the bottom of a monitor](enclosure/claudometer-v1/overview.png)

A 3D-printed pod that hangs from the bottom edge of a monitor. The
[enclosure guide](enclosure/claudometer-v1/README.md) has the print files, the parts
to buy, the build order and the STEP models. This version has no button.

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

## Button

| Press             | Live views                              | Test pages            |
|-------------------|-----------------------------------------|-----------------------|
| Short             | Next view: both, Claude, Codex          | Next page: edges, colours |
| Long (one second) | Open the test pages                     | Back to the live views |

## PC app

```
Claude Code -> pc/statusline.py -> ~/.claudometer/claude.json -> pc/claudometer.py -> board
Codex       -> codex app-server --------------------------------^
```

Set it up once (PowerShell, in the project folder):

```powershell
python -m venv pc\.venv
pc\.venv\Scripts\python.exe -m pip install -r pc\requirements.txt
```

Then set the Claude Code status line in `~/.claude/settings.json`, with the full
paths on your PC and forward slashes:

```json
"statusLine": {
  "type": "command",
  "command": "C:/Python314/python.exe D:/development/projects/claudometer/pc/statusline.py"
}
```

| Task         | Command                                              |
|--------------|------------------------------------------------------|
| Run the app  | `pc\.venv\Scripts\pythonw.exe pc\claudometer.py`     |
| Run it with messages in the terminal | `pc\.venv\Scripts\python.exe pc\claudometer.py` |
| Run the tests | `cd pc; .venv\Scripts\python.exe -m unittest`       |

The app puts an icon in the system tray. Click it to choose the view, set the
brightness, flip the screen, choose the COM port, open the About window or quit. Windows may hide a new icon behind the
`^` arrow; drag it to the taskbar to keep it visible. The app remembers your
choices in `~/.claudometer/settings.json`, and the menu follows the button on
the board.

**Flip the screen upside down** is for a board mounted the other way up, such as on top
of a monitor instead of below it. **COM port** is best left on Automatic, which finds
the board by its USB ID. Choose a port only if you have more than one ESP32.

**Extras** has four choices: **Games**, with two [small games](docs/features.md#games), **Animation**, which sets how many seconds of
each minute the creature and the weather move, **Show weather**, and **Set area ZIP
code**, which finds a place by its ZIP code or name. The app then asks
[Open-Meteo.com](https://open-meteo.com/) for its weather every 15 minutes and sends it
only the position of that place, rounded to about 10 km. It asks nothing until
you set an area, or while **Show weather** is off. Places in the United States use
Fahrenheit, and others use Celsius. Fog counts as overcast, and storms count as rain.

For a place in the United States, the app also asks the
[National Weather Service](https://www.weather.gov/) for tornado and flood alerts every
two minutes, with the same rounded position. Do not depend on the pod for your safety.

**Start with Windows** in the same menu starts the app when you sign in. Click it again
to undo that. It is the value `Claudometer` in the registry key
`HKCU\Software\Microsoft\Windows\CurrentVersion\Run`. If you move the project folder,
turn it off first and on again after the move.

The backlight is wired to 3V3, so brightness makes the pixels darker, not the
backlight. At 0% the picture is black, but the backlight still glows a little.

The app and the serial monitor cannot use the port at the same time. Quit the app
from its menu before an upload. Claude numbers change after each Claude Code reply in
a terminal on this PC. Codex numbers are read every 30 seconds.

## USB messages

The PC sends one line of JSON for each update, ending with a newline. It then
waits for the answer before it sends the next line.

```json
{"claude":{"h5":42,"h5_reset":8040,"d7":63,"d7_reset":273600,"age":0},"codex":{"h5":18,"h5_reset":13860,"d7":35,"d7_reset":464400,"age":60}}
```

| Field      | Meaning                                | Accepted values          |
|------------|----------------------------------------|--------------------------|
| `h5`       | Percent of the 5-hour window used      | 0 to 100                 |
| `h5_reset` | Seconds until the 5-hour window resets | Whole number, 0 to 21600 |
| `d7`       | Percent of the 7-day window used       | 0 to 100                 |
| `d7_reset` | Seconds until the 7-day window resets  | Whole number, 0 to 691200 |
| `age`      | Seconds since the PC got these numbers | Whole number, 0 to 31536000 |

The same message can also hold these settings, with or without numbers:

| Field        | Meaning                             | Accepted values             |
|--------------|-------------------------------------|-----------------------------|
| `view`       | What the screen shows               | `both`, `claude` or `codex` |
| `brightness` | Percent, where 0 is a black picture | Whole number, 0 to 100      |
| `flip`       | Turns the picture upside down       | `true` or `false`           |
| `animate`    | Seconds of movement in each minute  | Whole number, 0 to 60       |
| `moon`       | The phase at night, where 0 is new and 4 is full | Whole number, 0 to 7, or -1 by day |
| `temperature` | The temperature with its unit      | Such as `72F` or `-5C`, or empty |
| `weather`    | The weather picture                 | `none`, `sunny`, `partly`, `overcast`, `rain` or `snow` |
| `windy`      | Adds wind to that picture           | `true` or `false`           |
| `alert`      | Shown in place of the weather picture | `none`, `tornado_watch`, `tornado_warning`, `flood_watch` or `flood_warning` |
| `game`       | Shows a game in place of the usage  | `none`, `jump` or `river`   |
| `presses`    | A count for the game: each change starts it, jumps or shoots | Whole number, 0 to 255, then from 0 again |
| `keys`       | The game keys that are down         | The sum of 1 left, 2 right, 4 up, 8 down and 16 fire |

The board forgets these settings when it restarts, and the app sends them again.

A line can hold any of these fields, up to 511 characters. A service that is
left out keeps its last numbers. A service that is present always needs `age`. Leave
out a window, or only its reset time, when it is not known: the screen shows `--`.

| Answer         | Meaning                                                      |
|----------------|--------------------------------------------------------------|
| `OK`           | The board uses the new values                                |
| `ERR <reason>` | The line was refused, and the screen keeps its last numbers  |
| `# view <name>` | The button changed the view. The PC app reads this          |
| `# ...`        | Any other note for a person. Programs ignore it              |

The XIAO counts down the reset times between updates. Numbers that are five
minutes old or more turn grey, and their age turns yellow. A bar turns yellow at 80%
and red at 95%, unless its numbers are old.

The Claude and Codex views each have a small creature that walks to and fro next to the
number, and stops for a moment every few seconds. It turns grey and stays still while the numbers are old.
The weather is shown above it and the temperature in the title row, once you set your
area in the PC app. When the wind reaches 30 km/h, or its gusts reach
50 km/h, lines of wind blow past and push the rain and snow sideways. Rain, snow, wind and sunshine move,
and the creature takes an umbrella for rain, a parka and boots for snow, and sunglasses for sunshine.
By default, everything moves for the first 30 seconds of each minute, then rests.
At night the moon takes the place of the sun, in its real phase.

## If the screen looks wrong

Hold the button for one second to open the test pages. If the green frame does not
touch all four edges, or a colour does not match its name, change `SCREEN_TYPE` in
`src/main.cpp`. If the picture is upside down, use **Flip the screen
upside down** in the PC app.

## License

[MIT](LICENSE)
