"""Claude Code status line that also saves the usage limits for Claudometer.

Claude Code runs this after each reply and gives it JSON on stdin. It prints one
line of text for the terminal, and saves the limits to ~/.claudometer/claude.json
for claudometer.py to send to the board.
"""

import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

USAGE_FILE = Path.home() / ".claudometer" / "claude.json"


def git_branch(folder):
    try:
        result = subprocess.run(
            ["git", "-C", folder, "--no-optional-locks", "branch", "--show-current"],
            capture_output=True, text=True, timeout=2)
        return result.stdout.strip() if result.returncode == 0 else ""
    except (OSError, subprocess.TimeoutExpired):
        return ""


def status_text(data):
    parts = [(data.get("model") or {}).get("display_name") or "?"]

    effort = (data.get("effort") or {}).get("level")
    if effort:
        parts.append(f"effort:{effort}")

    folder = (data.get("workspace") or {}).get("current_dir") or data.get("cwd")
    if folder:
        place = re.split(r"[\\/]", folder.rstrip("\\/"))[-1] or folder
        branch = git_branch(folder)
        parts.append(f"{place} ({branch})" if branch else place)

    remaining = (data.get("context_window") or {}).get("remaining_percentage")
    if remaining is not None:
        parts.append(f"ctx:{remaining}% left")

    limits = data.get("rate_limits") or {}
    usage = [f"{label}:{limits[key]['used_percentage']:.0f}%"
             for label, key in (("5h", "five_hour"), ("7d", "seven_day"))
             if (limits.get(key) or {}).get("used_percentage") is not None]
    if usage:
        parts.append(" ".join(usage))
    return " | ".join(parts)


def save_usage(data, path=USAGE_FILE):
    limits = data.get("rate_limits")
    if not limits:
        return

    try:
        saved = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        saved = {}

    # Claude Code also runs this when nothing new arrived, for example in an idle
    # session. The API time only grows when Claude replies, so it tells us whether
    # these numbers are new. Without this, old numbers could look fresh.
    session = str(data.get("session_id"))
    api_time = (data.get("cost") or {}).get("total_api_duration_ms")
    sessions = saved.get("sessions", {})
    if session in sessions and sessions[session] == api_time:
        return
    sessions.pop(session, None)
    sessions[session] = api_time

    # A session without a reply yet has no context number, so the last one stays.
    context = (data.get("context_window") or {}).get("used_percentage")
    if context is None:
        context = saved.get("context_used")

    fresh = {
        "saved_at": time.time(),
        "five_hour": limits.get("five_hour"),
        "seven_day": limits.get("seven_day"),
        "context_used": context,
        "sessions": dict(list(sessions.items())[-50:]),
    }
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(f"{path.name}.{os.getpid()}.tmp")
    temporary.write_text(json.dumps(fresh), encoding="utf-8")
    try:
        os.replace(temporary, path)      # the reader never sees half a file
    except OSError:
        temporary.unlink(missing_ok=True)


def main():
    data = json.loads(sys.stdin.buffer.read().decode("utf-8"))
    sys.stdout.buffer.write(status_text(data).encode("utf-8"))
    sys.stdout.flush()
    try:
        save_usage(data)
    except Exception as error:           # never break the status line
        print(f"claudometer: {error}", file=sys.stderr)


if __name__ == "__main__":
    main()
