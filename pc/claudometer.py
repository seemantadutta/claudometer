"""Sends Claude and Codex usage to the Claudometer board over USB.

Claude numbers come from the file that statusline.py saves. Codex numbers come
from `codex app-server`, which uses its own login. The Codex context comes from the
token counts in its session files. This program never reads a password or a token.
"""

import argparse
import json
import os
import queue
import shutil
import subprocess
import threading
import time
from pathlib import Path

import serial
from serial.tools import list_ports

from state import VIEWS, State
from weather import AlertReader, WeatherReader

VERSION = "0.4.0"

CLAUDE_FILE = Path.home() / ".claudometer" / "claude.json"
CODEX_SESSIONS = Path(os.environ.get("CODEX_HOME") or Path.home() / ".codex") / "sessions"
BOARD_USB_ID = (0x303A, 0x1001)          # Espressif USB serial
LOOP_SECONDS = 2
RESEND_SECONDS = 10                      # so a restarted board soon has data again
CODEX_POLL_SECONDS = 30
CODEX_TIMEOUT_SECONDS = 25
CODEX_BASE_TOKENS = 12000                # Codex leaves its own instructions out of the percentage
CODEX_TAIL_BYTES = 4_000_000             # the newest token count is near the end of a file

# The most seconds the firmware accepts for each field.
MAX_RESET = {"h5": 6 * 3600, "d7": 8 * 24 * 3600}
MAX_AGE = 365 * 24 * 3600


def log(words):
    print(time.strftime("%H:%M:%S"), words, flush=True)


# ---------- Reading the numbers ----------
# Both readers return {"at": time, "h5": (percent, resets_at), "d7": (...)}.
# A window that is not known is None. Both can also have "context", the percent of
# the context used in the session that replied last.

def read_claude(path=CLAUDE_FILE):
    try:
        saved = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None

    def window(name):
        found = saved.get(name) or {}
        percent = found.get("used_percentage")
        return None if percent is None else (percent, found.get("resets_at"))

    return {"at": saved["saved_at"], "h5": window("five_hour"), "d7": window("seven_day"),
            "context": saved.get("context_used")}


def codex_usage(limits, now):
    """Sorts the Codex windows by their length, not by their position."""
    usage = {"at": now, "h5": None, "d7": None}
    for window in (limits.get("primary"), limits.get("secondary")):
        key = {300: "h5", 10080: "d7"}.get((window or {}).get("windowDurationMins"))
        if key:
            usage[key] = (window["usedPercent"], window.get("resetsAt"))
    return usage


def context_from(path):
    """The percent of context used in one Codex session file, or None."""
    with path.open("rb") as file:
        file.seek(max(0, path.stat().st_size - CODEX_TAIL_BYTES))
        lines = file.read().split(b"\n")
    for line in reversed(lines):
        # The other lines hold the conversation, so they are never decoded.
        if b'"type":"token_count"' not in line:
            continue
        try:
            info = json.loads(line)["payload"]["info"]
            room = info["model_context_window"] - CODEX_BASE_TOKENS
            used = info["last_token_usage"]["total_tokens"] - CODEX_BASE_TOKENS
        except (ValueError, KeyError, TypeError):
            continue                     # half a line, or a count without numbers
        if room > 0:
            return max(0, min(100, 100 * used / room))
    return None


def codex_context(folder=CODEX_SESSIONS):
    """Looks in the newest session files, because a new session has no count yet."""
    try:
        files = sorted(folder.rglob("rollout-*.jsonl"), key=lambda path: path.stat().st_mtime)
        for path in reversed(files[-5:]):
            used = context_from(path)
            if used is not None:
                return used
    except OSError:
        pass
    return None


def ask_codex(command):
    process = subprocess.Popen(
        [command, "app-server"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL, text=True, encoding="utf-8",
        creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    lines = queue.Queue()

    def read_lines():
        for line in process.stdout:
            lines.put(line)
        lines.put(None)

    threading.Thread(target=read_lines, daemon=True).start()
    deadline = time.monotonic() + CODEX_TIMEOUT_SECONDS

    def send(message):
        process.stdin.write(json.dumps(message) + "\n")
        process.stdin.flush()

    def answer(wanted):
        while True:
            try:
                line = lines.get(timeout=max(0.01, deadline - time.monotonic()))
            except queue.Empty:
                raise RuntimeError("no answer in time") from None
            if line is None:
                raise RuntimeError("codex app-server stopped")
            message = json.loads(line)
            if message.get("id") == wanted:
                if "error" in message:
                    raise RuntimeError(message["error"].get("message", "unknown error"))
                return message["result"]

    try:
        send({"id": 1, "method": "initialize", "params": {"clientInfo": {
            "name": "claudometer", "title": "Claudometer", "version": VERSION}}})
        answer(1)
        send({"method": "initialized"})
        send({"id": 2, "method": "account/rateLimits/read"})
        return codex_usage(answer(2)["rateLimits"], time.time())
    finally:
        try:
            process.stdin.close()
            process.wait(5)
        except (OSError, subprocess.TimeoutExpired):
            process.kill()


class CodexReader(threading.Thread):
    """Asks Codex in the background, so a slow answer never holds up the board."""

    def __init__(self):
        super().__init__(daemon=True)
        self.latest = None

    def run(self):
        command = shutil.which("codex")
        if not command:
            log("Codex is not installed, so its column stays empty")
            return
        problem = None
        while True:
            try:
                self.latest = {**ask_codex(command), "context": codex_context()}
                if problem:
                    log("Codex answers again")
                problem = None
            except Exception as error:
                if str(error) != problem:
                    problem = str(error)
                    log(f"Codex usage is not available: {problem}")
            time.sleep(CODEX_POLL_SECONDS)


# ---------- Talking to the board ----------

def service_fields(usage, now):
    fields = {"age": min(MAX_AGE, max(0, int(now - usage["at"])))}
    for key in ("h5", "d7"):
        if usage[key] is None:
            continue
        percent, resets_at = usage[key]
        if resets_at is not None and resets_at <= now:
            continue                     # that window is over, so its number is too
        fields[key] = max(0, min(100, round(percent)))
        if resets_at is not None:
            fields[f"{key}_reset"] = min(MAX_RESET[key], int(resets_at - now))
    if usage.get("context") is not None:
        fields["context"] = max(0, min(100, round(usage["context"])))
    return fields


def build_message(claude, codex, now):
    message = {name: service_fields(usage, now)
               for name, usage in (("claude", claude), ("codex", codex)) if usage}
    return json.dumps(message, separators=(",", ":")) if message else None


def find_port():
    ports = [port.device for port in list_ports.comports()
             if (port.vid, port.pid) == BOARD_USB_ID]
    if len(ports) > 1:
        raise RuntimeError(f"more than one ESP32 found ({', '.join(ports)}), use --port")
    if not ports:
        raise RuntimeError("the board is not connected")
    return ports[0]


class Board:
    def __init__(self, port=None):
        self.wanted_port = port
        self.link = None
        self.received = b""
        self.notes = []                  # lines from the board that start with "#"

    def open(self):
        link = serial.Serial()
        link.port = self.wanted_port or find_port()
        link.baudrate = 115200
        # Never wait inside the Windows driver. If the board disappears at the
        # wrong moment, a waiting call may not come back.
        link.timeout = 0
        link.write_timeout = 0
        link.dtr = True
        link.rts = False                 # DTR off with RTS on would restart the board
        link.open()
        link.reset_input_buffer()
        self.received = b""
        self.link = link
        log(f"Connected to the board on {link.port}")

    def read_answers(self):
        """Returns the new answers, and keeps the notes for take_notes()."""
        self.received += self.link.read(self.link.in_waiting)
        *lines, self.received = self.received.split(b"\n")
        lines = [raw.decode("ascii", "replace").strip() for raw in lines]
        self.notes += [line for line in lines if line.startswith("#")]
        return [line for line in lines if not line.startswith("#")]

    def take_notes(self):
        if self.link is not None:
            self.read_answers()
        notes, self.notes = self.notes, []
        return notes

    def send(self, line):
        if self.link is None:
            self.open()
        # Kept on self, because Windows can still be reading it after write().
        self.outgoing = line.encode("ascii") + b"\n"
        self.link.write(self.outgoing)
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            for answer in self.read_answers():
                if answer == "OK":
                    return
                if answer.startswith("ERR"):
                    raise RuntimeError(f"the board refused the message: {answer}")
            time.sleep(0.02)
        raise RuntimeError("the board did not answer")

    def close(self):
        if self.link is not None:
            self.link.close()
            self.link = None


def view_from(notes):
    """The view that the button chose last, or None."""
    views = [note[len("# view "):] for note in notes if note.startswith("# view ")]
    return views[-1] if views and views[-1] in VIEWS else None


def update_board(options, state=None):
    """Runs until the program stops. `state` is None for a single update."""
    codex = CodexReader()
    codex.start()
    if options.once:
        wait_for_codex(codex)

    board = Board(state.port if state else options.port)
    sent = None
    sent_at = 0.0
    sent_settings = {}                   # what the board has, empty after a restart
    problem = None
    while True:
        numbers = (read_claude(), codex.latest)
        due = numbers != sent or time.monotonic() - sent_at >= RESEND_SECONDS
        line = build_message(*numbers, time.time())
        if state and state.port != board.wanted_port:       # chosen in the menu
            board.close()
            board.wanted_port = state.port
            sent, sent_settings, problem = None, {}, None
        try:
            if state:
                view = view_from(board.take_notes())
                if view:
                    state.change(view=view)
                    sent_settings["view"] = view
                # Only what changed, so that a new brightness never undoes a button press.
                new = {name: value for name, value in state.board_settings().items()
                       if sent_settings.get(name) != value}
                if new:
                    board.send(json.dumps(new, separators=(",", ":")))
                    sent_settings.update(new)
            if line and due:
                board.send(line)
                if numbers != sent or problem:
                    log(f"Sent {line}")
                sent, sent_at = numbers, time.monotonic()
            problem = None
            if state:
                state.status = f"Connected on {board.link.port}"
        except (serial.SerialException, OSError, RuntimeError) as error:
            words = str(error)
            if board.link is not None and isinstance(error, OSError):
                words = f"lost the connection ({words})"
            board.close()
            sent_settings = {}
            if words != problem:
                problem = words
                log(f"Cannot update the board: {problem}")
            if state:
                where = f" on {board.wanted_port}" if board.wanted_port else ""
                state.status = f"Not connected{where}, trying again"
        if options.once:
            board.close()
            return 1 if problem or not line else 0
        state.changed.wait(LOOP_SECONDS)
        state.changed.clear()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--port", help="COM port, if the board is not found by itself")
    parser.add_argument("--once", action="store_true", help="send one update, then stop")
    options = parser.parse_args()
    if options.once:
        return update_board(options)

    import tray                          # Windows only, and not needed for --once
    if not tray.is_first_copy():
        log("Claudometer already runs")
        tray.show_message("Claudometer already runs. Look for its icon in the system tray.")
        return 1

    # The USB work runs in the background, so the menu and Ctrl+C work at once,
    # even when the serial driver is stuck.
    state = State()
    if options.port:
        state.port = options.port
    worker = threading.Thread(target=update_board, args=(options, state), daemon=True)
    worker.start()
    WeatherReader(state, log).start()
    AlertReader(state, log).start()
    stopped_by_user = tray.run(state, VERSION, worker)
    log("Stopped")
    os._exit(0 if stopped_by_user else 1)


def wait_for_codex(codex):
    deadline = time.monotonic() + CODEX_TIMEOUT_SECONDS
    while codex.is_alive() and codex.latest is None and time.monotonic() < deadline:
        time.sleep(0.1)


if __name__ == "__main__":
    raise SystemExit(main())
