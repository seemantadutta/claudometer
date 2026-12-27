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

    def change(self, save=True, **values):
        """Sets `view`, `brightness` or both."""
        with self.lock:
            for name, value in values.items():
                setattr(self, name, value)
            if save:
                try:
                    self.path.parent.mkdir(exist_ok=True)
                    self.path.write_text(json.dumps(self.settings()), encoding="utf-8")
                except OSError:
                    pass                     # the choice still works until the app stops
        self.changed.set()

    def settings(self):
        return {"view": self.view, "brightness": self.brightness}
