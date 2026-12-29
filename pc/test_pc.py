import datetime
import json
import os
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

import claudometer
import startup
import statusline
import tray
import weather
from state import State

NOW = 1_000_000


class Messages(unittest.TestCase):
    def test_both_services(self):
        claude = {"at": NOW - 5, "h5": (41.6, NOW + 60), "d7": (63, NOW + 7200)}
        codex = {"at": NOW, "h5": (0, NOW + 18000), "d7": (7, None)}
        self.assertEqual(json.loads(claudometer.build_message(claude, codex, NOW)), {
            "claude": {"age": 5, "h5": 42, "h5_reset": 60, "d7": 63, "d7_reset": 7200},
            "codex": {"age": 0, "h5": 0, "h5_reset": 18000, "d7": 7}})

    def test_finished_window_is_left_out(self):
        claude = {"at": NOW - 900, "h5": (90, NOW - 1), "d7": (63, NOW + 10)}
        fields = json.loads(claudometer.build_message(claude, None, NOW))["claude"]
        self.assertEqual(fields, {"age": 900, "d7": 63, "d7_reset": 10})

    def test_context_used(self):
        claude = {"at": NOW, "h5": None, "d7": None, "context": 61.7}
        fields = json.loads(claudometer.build_message(claude, None, NOW))["claude"]
        self.assertEqual(fields, {"age": 0, "context": 62})

    def test_no_data(self):
        self.assertIsNone(claudometer.build_message(None, None, NOW))

    def test_codex_windows_are_sorted_by_length(self):
        week = {"usedPercent": 7, "windowDurationMins": 10080, "resetsAt": 2}
        self.assertEqual(claudometer.codex_usage({"primary": week, "secondary": None}, NOW),
                         {"at": NOW, "h5": None, "d7": (7, 2)})


class CodexContext(unittest.TestCase):
    def write(self, folder, name, when, *infos):
        path = Path(folder) / f"rollout-{name}.jsonl"
        lines = [json.dumps({"payload": {"type": "token_count", "info": info}},
                            separators=(",", ":")) for info in infos]
        path.write_text("\n".join(lines + ['{"half a li']), encoding="utf-8")
        os.utime(path, (when, when))

    def test_last_count_of_the_newest_session_with_a_reply(self):
        def info(tokens):
            return {"last_token_usage": {"total_tokens": tokens}, "model_context_window": 112000}

        with tempfile.TemporaryDirectory() as folder:
            self.assertIsNone(claudometer.codex_context(Path(folder)))
            self.write(folder, "old", 1, info(12000))
            self.write(folder, "busy", 2, info(20000), info(52000), None)
            self.write(folder, "new", 3, None)
            self.assertEqual(claudometer.codex_context(Path(folder)), 40)


class Board(unittest.TestCase):
    def test_last_view_from_the_button(self):
        self.assertEqual(claudometer.view_from(["# view claude", "# live views", "# view codex"]),
                         "codex")

    def test_other_notes(self):
        self.assertIsNone(claudometer.view_from(["# test pages", "# view 2"]))
        self.assertIsNone(claudometer.view_from([]))

    def test_answers_and_notes_are_kept_apart(self):
        class Link:
            pieces = [b"# view cl", b"aude\r\nOK\r\n"]
            in_waiting = 0

            def read(self, _):
                return self.pieces.pop(0)

        board = claudometer.Board()
        board.link = Link()
        self.assertEqual(board.read_answers(), [])
        self.assertEqual(board.read_answers(), ["OK"])
        self.assertEqual(board.notes, ["# view claude"])


class Settings(unittest.TestCase):
    def test_saved_and_loaded(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "settings.json"
            State(path).change(view="codex", brightness=0, flip=True, port="COM8")
            self.assertEqual(State(path).board_settings(), {"view": "codex", "brightness": 0, "flip": True, "animate": 30,
                              "weather": "none", "temperature": "",
                              "moon": -1, "windy": False, "alert": "none"})
            self.assertEqual(State(path).port, "COM8")

    def test_bad_file_gives_the_defaults(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "settings.json"
            for words in ("", "[]", '{"view": "x", "brightness": 101}', '{"brightness": true}', '{"animate": true}', '{"animate": 61}'):
                path.write_text(words, encoding="utf-8")
                self.assertEqual(State(path).board_settings(), {"view": "both", "brightness": 100, "flip": False,
                                  "animate": 30, "weather": "none", "temperature": "",
                              "moon": -1, "windy": False, "alert": "none"})


class Startup(unittest.TestCase):
    def test_on_and_off(self):
        name = "ClaudometerTest"             # never touches the real entry
        self.addCleanup(startup.turn, False, name)
        startup.turn(True, name)
        self.assertTrue(startup.is_on(name))
        startup.turn(False, name)
        self.assertFalse(startup.is_on(name))
        startup.turn(False, name)            # off twice is not an error


class Weather(unittest.TestCase):
    def test_names(self):
        self.assertEqual([weather.weather_name(code) for code in (0, 1, 2, 3, 45, 51, 63, 67, 75, 82, 86, 95)],
                         ["sunny", "sunny", "partly", "overcast", "overcast",
                          "rain", "rain", "rain", "snow", "rain", "snow", "rain"])

    def test_places(self):
        answer = {"results": [{"name": "Paris", "admin1": "Texas", "country": "United States",
                               "country_code": "US",
                               "latitude": 33.66094, "longitude": -95.55551},
                              {"name": "Monaco", "latitude": 43.7, "longitude": 7.4}]}
        with mock.patch.object(weather, "ask", return_value=answer):
            self.assertEqual(weather.find_places("x"), [
                {"name": "Paris, Texas, United States", "latitude": 33.7, "longitude": -95.6,
                 "fahrenheit": True},
                {"name": "Monaco", "latitude": 43.7, "longitude": 7.4, "fahrenheit": False}])
        with mock.patch.object(weather, "ask", return_value={}):
            self.assertEqual(weather.find_places("x"), [])

    def test_current_weather(self):
        place = {"name": "Oslo", "latitude": 59.9, "longitude": 10.7, "fahrenheit": False}
        answer = {"current": {"weather_code": 71, "temperature_2m": -0.4, "is_day": 1}}
        with mock.patch.object(weather, "ask", return_value=answer):
            self.assertEqual(weather.current_weather(place), ("snow", "0C", -1, False))
            self.assertEqual(weather.current_weather(place | {"fahrenheit": True}), ("snow", "0F", -1, False))
        for wind, gusts, windy in ((29, 49, False), (30, 0, True), (10, 50, True), (None, None, False)):
            answer["current"] |= {"wind_speed_10m": wind, "wind_gusts_10m": gusts}
            with mock.patch.object(weather, "ask", return_value=answer):
                self.assertEqual(weather.current_weather(place)[3], windy)

    def test_alerts(self):
        self.assertEqual(weather.alert_name([]), "none")
        self.assertEqual(weather.alert_name(["Wind Advisory", "Flood Advisory"]), "none")
        self.assertEqual(weather.alert_name(["Flood Watch", "Tornado Watch"]), "tornado_watch")
        self.assertEqual(weather.alert_name(["Tornado Watch", "Flash Flood Warning"]), "flood_warning")
        self.assertEqual(weather.alert_name(["Flood Warning", "Tornado Warning"]), "tornado_warning")

    def test_alerts_are_only_asked_in_the_united_states(self):
        place = {"latitude": 33.7, "longitude": -95.6, "fahrenheit": True}
        answer = {"features": [{"properties": {"event": "Coastal Flood Watch"}}]}
        with mock.patch.object(weather, "ask", return_value=answer) as ask:
            self.assertEqual(weather.current_alert(place), "flood_watch")
            self.assertEqual(weather.current_alert(place | {"fahrenheit": False}), "none")
        ask.assert_called_once()

    def test_moon(self):
        def phase(year, month, day, latitude=50):
            noon = datetime.datetime(year, month, day, 12, tzinfo=datetime.timezone.utc)
            return weather.moon_phase(noon.timestamp(), latitude)

        self.assertEqual(phase(2024, 4, 8), 0)       # solar eclipse
        self.assertEqual(phase(2024, 4, 15), 2)
        self.assertEqual(phase(2025, 3, 14), 4)      # lunar eclipse
        self.assertEqual(phase(2025, 3, 22), 6)
        self.assertEqual(phase(2025, 3, 22, latitude=-34), 2)

    def test_hidden_weather_is_not_sent(self):
        with tempfile.TemporaryDirectory() as folder:
            state = State(Path(folder) / "settings.json")
            state.change(weather="rain", temperature="50F", windy=True, alert="flood_watch")
            self.assertEqual(state.board_settings()["temperature"], "50F")
            self.assertTrue(state.board_settings()["windy"])
            self.assertEqual(state.board_settings()["alert"], "flood_watch")
            state.change(show_weather=False, animate=0)
            sent = state.board_settings()
            self.assertEqual((sent["weather"], sent["temperature"], sent["animate"], sent["windy"],
                              sent["alert"]), ("none", "", 0, False, "none"))
            self.assertFalse(State(state.path).show_weather)
            self.assertEqual(State(state.path).animate, 0)

    def test_place_is_saved_but_weather_is_not(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "settings.json"
            place = {"name": "Monaco", "latitude": 43.7, "longitude": 7.4}
            State(path).change(place=place, weather="rain")
            self.assertEqual((State(path).place, State(path).weather), (place, "none"))


class Menu(unittest.TestCase):
    def test_ports(self):
        with tempfile.TemporaryDirectory() as folder:
            state = State(Path(folder) / "settings.json")
            state.port = "COM9"
            icon = tray.TrayIcon(state, None)
            ports = [types.SimpleNamespace(device="COM10", description="Other"),
                     types.SimpleNamespace(device="COM8", description="USB Serial Device (COM8)")]
            with mock.patch.object(tray.list_ports, "comports", return_value=ports):
                self.assertEqual(icon.port_choices(), [
                    (None, "Automatic (recommended)"), ("COM8", "USB Serial Device (COM8)"),
                    ("COM10", "COM10: Other"), ("COM9", "COM9 (not found)")])


class StatusLine(unittest.TestCase):
    def data(self, percent, api_time, session="a"):
        return {"session_id": session, "cost": {"total_api_duration_ms": api_time},
                "rate_limits": {"five_hour": {"used_percentage": percent, "resets_at": 5}}}

    def test_text(self):
        data = self.data(42.4, 1) | {
            "model": {"display_name": "Opus"}, "effort": {"level": "high"},
            "workspace": {"current_dir": "Z:\\nowhere\\demo"},
            "context_window": {"used_percentage": 20}}
        self.assertEqual(statusline.status_text(data),
                         "Opus | effort:high | demo | ctx:20% | 5h:42%")

    def test_text_without_data(self):
        self.assertEqual(statusline.status_text({}), "?")

    def test_context_comes_from_the_last_reply(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "claude.json"
            busy = {**self.data(20, 1, "busy"), "context_window": {"used_percentage": 20}}
            statusline.save_usage(busy, path)
            self.assertEqual(claudometer.read_claude(path)["context"], 20)
            new = {**self.data(20, 0, "new"), "context_window": {"used_percentage": None}}
            statusline.save_usage(new, path)
            self.assertEqual(claudometer.read_claude(path)["context"], 20)

    def test_idle_session_does_not_replace_newer_numbers(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "claude.json"
            statusline.save_usage(self.data(10, 1, "idle"), path)
            statusline.save_usage(self.data(20, 1, "busy"), path)
            statusline.save_usage(self.data(10, 1, "idle"), path)
            self.assertEqual(claudometer.read_claude(path)["h5"], (20, 5))
            statusline.save_usage(self.data(30, 2, "idle"), path)
            self.assertEqual(claudometer.read_claude(path)["h5"], (30, 5))


if __name__ == "__main__":
    unittest.main()
