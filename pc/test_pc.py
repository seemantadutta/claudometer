import json
import tempfile
import unittest
from pathlib import Path

import claudometer
import statusline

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

    def test_no_data(self):
        self.assertIsNone(claudometer.build_message(None, None, NOW))

    def test_codex_windows_are_sorted_by_length(self):
        week = {"usedPercent": 7, "windowDurationMins": 10080, "resetsAt": 2}
        self.assertEqual(claudometer.codex_usage({"primary": week, "secondary": None}, NOW),
                         {"at": NOW, "h5": None, "d7": (7, 2)})


class StatusLine(unittest.TestCase):
    def data(self, percent, api_time, session="a"):
        return {"session_id": session, "cost": {"total_api_duration_ms": api_time},
                "rate_limits": {"five_hour": {"used_percentage": percent, "resets_at": 5}}}

    def test_text(self):
        data = self.data(42.4, 1) | {
            "model": {"display_name": "Opus"}, "effort": {"level": "high"},
            "workspace": {"current_dir": "Z:\\nowhere\\demo"},
            "context_window": {"remaining_percentage": 80}}
        self.assertEqual(statusline.status_text(data),
                         "Opus | effort:high | demo | ctx:80% left | 5h:42%")

    def test_text_without_data(self):
        self.assertEqual(statusline.status_text({}), "?")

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
