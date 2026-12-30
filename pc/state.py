"""What the user has chosen for the board, shared by the tray icon and the USB thread."""

import json
import threading
from pathlib import Path

SETTINGS_FILE = Path.home() / ".claudometer" / "settings.json"

# The names the board uses, and the words for the menu.
VIEWS = {"both": "Claude and Codex", "claude": "Claude only", "codex": "Codex only"}


class State:
    def __init__(self, path=SETTINGS_FILE):
        self.path = path
        self.lock = threading.Lock()
        self.changed = threading.Event()     # wakes the USB thread at once
        self.view = "both"
        self.brightness = 100
        self.flip = False
        self.place = None                    # where to show the weather for, or None
        self.weather = "none"                # the board's name for it
        self.temperature = ""                # such as "72F"
        self.moon = -1                       # its phase at night, or -1 by day
        self.windy = False                   # on top of any weather
        self.alert = "none"                  # the board's name for a tornado or flood alert
        self.show_weather = True
        self.animate = 30                    # seconds of movement in each minute
        self.game = "none"                   # the board's name for a game, never saved
        self.presses = 0                     # in the game, 0 to 255 and round again
        self.keys = 0                        # the game keys that are down, a sum of KEYS in tray.py
        self.weather_wanted = threading.Event()   # the place or show_weather changed
        self.alerts_wanted = threading.Event()    # the same, for the alerts
        self.port = None                     # a name such as "COM8", or None to find the board
        self.status = "Starting"
        self.load()

    def load(self):
        try:
            saved = json.loads(self.path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return
        if not isinstance(saved, dict):
            return
        if saved.get("view") in VIEWS:
            self.view = saved["view"]
        brightness = saved.get("brightness")
        if type(brightness) is int and 0 <= brightness <= 100:
            self.brightness = brightness
        self.flip = saved.get("flip") is True
        port = saved.get("port")
        self.port = port if isinstance(port, str) and port else None
        place = saved.get("place")
        if isinstance(place, dict) and {"name", "latitude", "longitude"} <= place.keys():
            self.place = place
        self.show_weather = saved.get("show_weather") is not False
        animate = saved.get("animate")
        if type(animate) is int and 0 <= animate <= 60:
            self.animate = animate

    def change(self, save=True, **values):
        """Sets one or more of the values above."""
        with self.lock:
            for name, value in values.items():
                setattr(self, name, value)
            if save:
                try:
                    self.path.parent.mkdir(exist_ok=True)
                    self.path.write_text(json.dumps(self.saved_settings()), encoding="utf-8")
                except OSError:
                    pass                     # the choice still works until the app stops
        self.changed.set()
        if "place" in values or "show_weather" in values:
            self.weather_wanted.set()
            self.alerts_wanted.set()

    def saved_settings(self):
        return {"view": self.view, "brightness": self.brightness, "flip": self.flip,
                "port": self.port, "place": self.place, "show_weather": self.show_weather,
                "animate": self.animate}

    def board_settings(self):
        """What the board needs to know, with the names it uses."""
        return {"view": self.view, "brightness": self.brightness, "flip": self.flip,
                "animate": self.animate, "game": self.game, "presses": self.presses, "keys": self.keys,
                "weather": self.weather if self.show_weather else "none",
                "temperature": self.temperature if self.show_weather else "",
                "moon": self.moon if self.show_weather else -1,
                "windy": self.windy and self.show_weather,
                "alert": self.alert if self.show_weather else "none"}
