"""Starts the app when the user signs in to Windows.

This is one value in the user's own part of the registry. It needs no
administrator rights, and Task Manager lists it under "Startup apps".
"""

import sys
import winreg
from pathlib import Path

RUN_KEY = r"Software\Microsoft\Windows\CurrentVersion\Run"
NAME = "Claudometer"


def command():
    python = Path(sys.executable).with_name("pythonw.exe")     # no terminal window
    return f'"{python}" "{Path(__file__).resolve().with_name("claudometer.py")}"'


def is_on(name=NAME):
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_KEY) as key:
            return winreg.QueryValueEx(key, name)[0] == command()
    except OSError:
        return False


def turn(on, name=NAME):
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, RUN_KEY) as key:
        if on:
            winreg.SetValueEx(key, name, 0, winreg.REG_SZ, command())
        else:
            try:
                winreg.DeleteValue(key, name)
            except FileNotFoundError:
                pass
