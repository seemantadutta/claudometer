"""The Claudometer icon in the Windows system tray, with its menu and windows.

It uses only what comes with Python: ctypes for the icon and its menu, and
tkinter for the brightness and About windows.
"""

import ctypes
import queue
import signal
import threading
import tkinter as tk
from ctypes import wintypes
from functools import partial
from pathlib import Path
from tkinter import ttk

from serial.tools import list_ports

import startup
import weather
from state import VIEWS

ICON_FILE = Path(__file__).with_name("claudometer.ico")
WINDOW_CLASS = "ClaudometerTray"

# Seconds of movement in each minute, and the words for the menu.
ANIMATIONS = {0: "Off", **{seconds: f"{seconds} seconds each minute" for seconds in range(10, 60, 10)},
              60: "Always"}

# The games, with the board's name for each: its title, the keys that count as a press, and help.
GAMES = {
    "jump": ("Bug Jump", ("space", "Up"), "Space or Up: start and jump\nEsc: stop the game"),
    "river": ("Bug River", ("space",),
              "Space: start and shoot\nLeft and Right: steer\n"
              "Up and Down: faster and slower\nEsc: stop the game"),
}
KEYS = {"Left": 1, "Right": 2, "Up": 4, "Down": 8, "space": 16}

# ---------- The parts of the Windows API used here ----------
user32 = ctypes.WinDLL("user32", use_last_error=True)
shell32 = ctypes.WinDLL("shell32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

WM_NULL, WM_LBUTTONUP, WM_RBUTTONUP, WM_TRAY = 0x0000, 0x0202, 0x0205, 0x8001
NIM_ADD, NIM_MODIFY, NIM_DELETE = 0, 1, 2
NIF_MESSAGE, NIF_ICON, NIF_TIP = 1, 2, 4
MF_GRAYED, MF_CHECKED, MF_POPUP, MF_SEPARATOR = 0x0001, 0x0008, 0x0010, 0x0800
TPM_RIGHTBUTTON, TPM_NONOTIFY, TPM_RETURNCMD = 0x0002, 0x0080, 0x0100
IMAGE_ICON, LR_LOADFROMFILE = 1, 0x0010
SM_CXSMICON = 49
SM_CYCAPTION, SM_CXSIZEFRAME, SM_CXPADDEDBORDER = 4, 32, 92
MONITOR_DEFAULTTONEAREST = 2
ERROR_ALREADY_EXISTS = 183

LRESULT = ctypes.c_ssize_t
WNDPROC = ctypes.WINFUNCTYPE(LRESULT, wintypes.HWND, wintypes.UINT,
                             wintypes.WPARAM, wintypes.LPARAM)


class WNDCLASSW(ctypes.Structure):
    _fields_ = [
        ("style", wintypes.UINT), ("lpfnWndProc", WNDPROC),
        ("cbClsExtra", ctypes.c_int), ("cbWndExtra", ctypes.c_int),
        ("hInstance", wintypes.HINSTANCE), ("hIcon", wintypes.HICON),
        ("hCursor", wintypes.HANDLE), ("hbrBackground", wintypes.HBRUSH),
        ("lpszMenuName", wintypes.LPCWSTR), ("lpszClassName", wintypes.LPCWSTR)]


class NOTIFYICONDATAW(ctypes.Structure):
    _fields_ = [
        ("cbSize", wintypes.DWORD), ("hWnd", wintypes.HWND), ("uID", wintypes.UINT),
        ("uFlags", wintypes.UINT), ("uCallbackMessage", wintypes.UINT),
        ("hIcon", wintypes.HICON), ("szTip", wintypes.WCHAR * 128),
        ("dwState", wintypes.DWORD), ("dwStateMask", wintypes.DWORD),
        ("szInfo", wintypes.WCHAR * 256), ("uVersion", wintypes.UINT),
        ("szInfoTitle", wintypes.WCHAR * 64), ("dwInfoFlags", wintypes.DWORD),
        ("guidItem", ctypes.c_byte * 16), ("hBalloonIcon", wintypes.HICON)]


class MONITORINFO(ctypes.Structure):
    _fields_ = [("cbSize", wintypes.DWORD), ("rcMonitor", wintypes.RECT),
                ("rcWork", wintypes.RECT), ("dwFlags", wintypes.DWORD)]


def declare(library, name, result, *arguments):
    function = getattr(library, name)
    function.restype, function.argtypes = result, arguments


declare(kernel32, "GetModuleHandleW", wintypes.HMODULE, wintypes.LPCWSTR)
declare(kernel32, "CreateMutexW", wintypes.HANDLE, wintypes.LPVOID, wintypes.BOOL, wintypes.LPCWSTR)
declare(shell32, "Shell_NotifyIconW", wintypes.BOOL, wintypes.DWORD, ctypes.POINTER(NOTIFYICONDATAW))
declare(user32, "RegisterClassW", wintypes.ATOM, ctypes.POINTER(WNDCLASSW))
declare(user32, "RegisterWindowMessageW", wintypes.UINT, wintypes.LPCWSTR)
declare(user32, "CreateWindowExW", wintypes.HWND, wintypes.DWORD, wintypes.LPCWSTR,
        wintypes.LPCWSTR, wintypes.DWORD, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.c_int, wintypes.HWND, wintypes.HMENU, wintypes.HINSTANCE, wintypes.LPVOID)
declare(user32, "DefWindowProcW", LRESULT, wintypes.HWND, wintypes.UINT,
        wintypes.WPARAM, wintypes.LPARAM)
declare(user32, "LoadImageW", wintypes.HANDLE, wintypes.HINSTANCE, wintypes.LPCWSTR,
        wintypes.UINT, ctypes.c_int, ctypes.c_int, wintypes.UINT)
declare(user32, "GetSystemMetrics", ctypes.c_int, ctypes.c_int)
declare(user32, "GetMessageW", ctypes.c_int, ctypes.POINTER(wintypes.MSG), wintypes.HWND,
        wintypes.UINT, wintypes.UINT)
declare(user32, "DispatchMessageW", LRESULT, ctypes.POINTER(wintypes.MSG))
declare(user32, "PostMessageW", wintypes.BOOL, wintypes.HWND, wintypes.UINT,
        wintypes.WPARAM, wintypes.LPARAM)
declare(user32, "CreatePopupMenu", wintypes.HMENU)
declare(user32, "DestroyMenu", wintypes.BOOL, wintypes.HMENU)
declare(user32, "AppendMenuW", wintypes.BOOL, wintypes.HMENU, wintypes.UINT,
        ctypes.c_size_t, wintypes.LPCWSTR)
declare(user32, "TrackPopupMenu", ctypes.c_int, wintypes.HMENU, wintypes.UINT, ctypes.c_int,
        ctypes.c_int, ctypes.c_int, wintypes.HWND, wintypes.LPVOID)
declare(user32, "GetCursorPos", wintypes.BOOL, ctypes.POINTER(wintypes.POINT))
declare(user32, "MonitorFromPoint", wintypes.HMONITOR, wintypes.POINT, wintypes.DWORD)
declare(user32, "GetMonitorInfoW", wintypes.BOOL, wintypes.HMONITOR, ctypes.POINTER(MONITORINFO))
declare(user32, "SetForegroundWindow", wintypes.BOOL, wintypes.HWND)
declare(user32, "MessageBoxW", ctypes.c_int, wintypes.HWND, wintypes.LPCWSTR,
        wintypes.LPCWSTR, wintypes.UINT)


def is_first_copy():
    """False when the app already runs. Windows frees the name when it stops."""
    is_first_copy.handle = kernel32.CreateMutexW(None, False, "Local\\Claudometer")
    return ctypes.get_last_error() != ERROR_ALREADY_EXISTS


def place_near(point, width, height, gap=12):
    """The top left corner for a window of this size (without its title bar and
    borders), just above `point` and never over the taskbar."""
    border = user32.GetSystemMetrics(SM_CXSIZEFRAME) + user32.GetSystemMetrics(SM_CXPADDEDBORDER)
    width += 2 * border
    height += user32.GetSystemMetrics(SM_CYCAPTION) + 2 * border
    info = MONITORINFO(cbSize=ctypes.sizeof(MONITORINFO))
    monitor = user32.MonitorFromPoint(wintypes.POINT(*point), MONITOR_DEFAULTTONEAREST)
    user32.GetMonitorInfoW(monitor, ctypes.byref(info))
    free = info.rcWork
    x = min(point[0] - width // 2, free.right - width - gap)
    y = min(point[1] - height - gap, free.bottom - height - gap)
    return max(x, free.left + gap), max(y, free.top + gap)


def show_message(words):
    user32.MessageBoxW(None, words, "Claudometer", 0x40)


# ---------- The icon and its menu ----------
class TrayIcon(threading.Thread):
    """Has its own thread, because an open menu holds up the thread that shows it."""

    def __init__(self, state, commands):
        super().__init__(daemon=True)
        self.state = state
        self.commands = commands         # "brightness", "weather", "about", "quit" or a name in GAMES
        self.data = None
        self.clicked_at = (0, 0)         # where the mouse was when the menu opened

    def run(self):
        instance = kernel32.GetModuleHandleW(None)
        # Kept on self: Windows calls it for as long as the icon exists.
        self.procedure = WNDPROC(self.on_message)
        self.taskbar_created = user32.RegisterWindowMessageW("TaskbarCreated")
        window_class = WNDCLASSW(lpfnWndProc=self.procedure, hInstance=instance,
                                 lpszClassName=WINDOW_CLASS)
        user32.RegisterClassW(ctypes.byref(window_class))
        window = user32.CreateWindowExW(0, WINDOW_CLASS, "Claudometer", 0, 0, 0, 0, 0,
                                        None, None, instance, None)
        size = user32.GetSystemMetrics(SM_CXSMICON)
        icon = user32.LoadImageW(None, str(ICON_FILE), IMAGE_ICON, size, size, LR_LOADFROMFILE)
        data = NOTIFYICONDATAW(hWnd=window, uID=1, uFlags=NIF_MESSAGE | NIF_ICON | NIF_TIP,
                               uCallbackMessage=WM_TRAY, hIcon=icon, szTip="Claudometer")
        data.cbSize = ctypes.sizeof(data)
        self.data = data
        shell32.Shell_NotifyIconW(NIM_ADD, ctypes.byref(data))

        message = wintypes.MSG()
        while user32.GetMessageW(ctypes.byref(message), None, 0, 0) > 0:
            user32.DispatchMessageW(ctypes.byref(message))

    def on_message(self, window, message, wparam, lparam):
        if message == WM_TRAY and lparam in (WM_LBUTTONUP, WM_RBUTTONUP):
            self.show_menu(window)
            return 0
        if message == self.taskbar_created and self.data:    # Explorer has restarted
            shell32.Shell_NotifyIconW(NIM_ADD, ctypes.byref(self.data))
        return user32.DefWindowProcW(window, message, wparam, lparam)

    def port_choices(self):
        """Pairs of a port and its words for the menu. None finds the board by itself."""
        found = {port.device: port.description or port.device
                 for port in sorted(list_ports.comports(), key=lambda p: (len(p.device), p.device))}
        choices = [(None, "Automatic (recommended)")]
        for port, words in found.items():
            choices.append((port, words if port in words else f"{port}: {words}"))
        if self.state.port and self.state.port not in found:
            choices.append((self.state.port, f"{self.state.port} (not found)"))
        return choices

    def build_menu(self):
        """Returns the menu, and what to do for each number in it."""
        actions = {}
        menu = user32.CreatePopupMenu()

        def add(words, action, flags=0, to=menu):
            number = len(actions) + 1
            actions[number] = action
            user32.AppendMenuW(to, flags, number, words)

        def line():
            user32.AppendMenuW(menu, MF_SEPARATOR, 0, None)

        add(self.state.status, None, MF_GRAYED)
        line()
        for view, words in VIEWS.items():
            add(words, lambda view=view: self.state.change(view=view),
                MF_CHECKED if view == self.state.view else 0)
        line()
        add(f"Brightness: {self.state.brightness}%...", lambda: self.commands.put("brightness"))
        flipped = self.state.flip
        add("Flip the screen upside down", lambda: self.state.change(flip=not flipped),
            MF_CHECKED if flipped else 0)
        extras = user32.CreatePopupMenu()
        state = self.state
        shows = state.show_weather and state.place is not None
        animation = user32.CreatePopupMenu()
        for seconds, words in ANIMATIONS.items():
            add(words, lambda seconds=seconds: state.change(animate=seconds),
                MF_CHECKED if seconds == state.animate else 0, to=animation)
        user32.AppendMenuW(extras, MF_POPUP, animation, "Animation")
        add("Show weather", lambda: self.show_weather(not shows),
            MF_CHECKED if shows else 0, to=extras)
        where = f" ({state.place['name'].split(',')[0]})" if state.place else ""
        add(f"Set area ZIP code{where}...", lambda: self.commands.put("weather"), to=extras)
        games = user32.CreatePopupMenu()
        for name, (title, _, _) in GAMES.items():
            add(f"{title}...", lambda name=name: self.commands.put(name), to=games)
        user32.AppendMenuW(extras, MF_POPUP, games, "Games")
        user32.AppendMenuW(menu, MF_POPUP, extras, "Extras")
        line()
        ports = user32.CreatePopupMenu()
        for port, words in self.port_choices():
            add(words, lambda port=port: self.state.change(port=port),
                MF_CHECKED if port == self.state.port else 0, to=ports)
        user32.AppendMenuW(menu, MF_POPUP, ports, "COM port")
        starts = startup.is_on()
        add("Start with Windows", lambda: startup.turn(not starts), MF_CHECKED if starts else 0)
        add("About Claudometer...", lambda: self.commands.put("about"))
        line()
        add("Quit", lambda: self.commands.put("quit"))
        return menu, actions

    def show_weather(self, on):
        self.state.change(show_weather=on)
        if on and self.state.place is None:
            self.commands.put("weather")     # it needs a place first

    def show_menu(self, window):
        menu, actions = self.build_menu()
        point = wintypes.POINT()
        user32.GetCursorPos(ctypes.byref(point))
        self.clicked_at = (point.x, point.y)
        user32.SetForegroundWindow(window)   # or a click elsewhere does not close the menu
        chosen = user32.TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_NONOTIFY | TPM_RETURNCMD,
                                       point.x, point.y, 0, window, None)
        user32.PostMessageW(window, WM_NULL, 0, 0)
        user32.DestroyMenu(menu)
        if actions.get(chosen):
            actions[chosen]()

    def set_tip(self, words):
        if self.data:
            self.data.szTip = words[:127]
            shell32.Shell_NotifyIconW(NIM_MODIFY, ctypes.byref(self.data))

    def remove(self):
        if self.data:
            shell32.Shell_NotifyIconW(NIM_DELETE, ctypes.byref(self.data))


# ---------- The windows ----------
class Windows:
    def __init__(self, state, version):
        self.state = state
        self.version = version
        self.open_windows = {}
        self.root = tk.Tk()
        self.root.withdraw()
        self.root.iconbitmap(default=str(ICON_FILE))

    def show(self, name, clicked_at):
        window = self.open_windows.get(name)
        if window is None or not window.winfo_exists():
            window = tk.Toplevel(self.root)
            window.withdraw()
            window.resizable(False, False)
            window.attributes("-topmost", True)     # never opens behind another window
            window.bind("<Escape>", lambda _: window.destroy())
            frame = ttk.Frame(window, padding=20)
            frame.pack()
            {"brightness": self.fill_brightness, "weather": self.fill_weather,
             "about": self.fill_about,
             **{game: partial(self.fill_game, game) for game in GAMES}}[name](window, frame)
            window.update_idletasks()
            width, height = window.winfo_reqwidth(), window.winfo_reqheight()
            if name != "about":
                x, y = place_near(clicked_at, width, height)
            else:
                x = (window.winfo_screenwidth() - width) // 2
                y = (window.winfo_screenheight() - height) // 2
            window.geometry(f"+{x}+{y}")
            window.deiconify()
            self.open_windows[name] = window
        window.lift()
        window.focus_force()

    def fill_brightness(self, window, frame):
        window.title("Claudometer brightness")
        label = ttk.Label(frame, font=("Segoe UI", 16))
        label.pack()

        def show_value(value):
            label.config(text=f"{value}%" if value else "Off")

        def moved(position):
            value = round(float(position))
            show_value(value)
            if value != self.state.brightness:
                self.state.change(save=False, brightness=value)

        slider = ttk.Scale(frame, from_=0, to=100, length=300, value=self.state.brightness,
                           command=moved)
        slider.pack(pady=10)
        # Saved when the window closes, not for every step of the slider.
        slider.bind("<Destroy>", lambda _: self.state.change())
        ttk.Label(frame, text="0% is off, 100% is full brightness").pack()
        show_value(self.state.brightness)
        slider.focus_set()

    def fill_weather(self, window, frame):
        window.title("Claudometer area")
        ttk.Label(frame, text="ZIP code or city").grid(row=0, column=0, columnspan=2, sticky="w")
        entry = ttk.Entry(frame, width=36)
        entry.grid(row=1, column=0, pady=6)
        search = ttk.Button(frame, text="Search")
        search.grid(row=1, column=1, padx=(6, 0))
        found = tk.Listbox(frame, height=6, width=50, exportselection=False)
        found.grid(row=2, column=0, columnspan=2, sticky="ew")
        place = self.state.place
        note = ttk.Label(frame, text=f"Now: {place['name']}" if place else "No place chosen")
        note.grid(row=3, column=0, columnspan=2, sticky="w", pady=6)
        use = ttk.Button(frame, text="Use this place", state="disabled")
        use.grid(row=4, column=0, sticky="w")
        ttk.Label(frame, text="Weather data by Open-Meteo.com", foreground="gray40").grid(
            row=5, column=0, columnspan=2, sticky="w", pady=(10, 0))
        places = []
        answers = queue.Queue()

        def ask(name):                   # in the background, so the window stays alive
            try:
                answers.put((weather.find_places(name), "No place found with that name"))
            except Exception:
                answers.put(([], "No answer from Open-Meteo.com. Try again."))

        def start(_=None):
            name = entry.get().strip()
            if name and search.instate(["!disabled"]):
                search.state(["disabled"])
                note.config(text="Searching...")
                threading.Thread(target=ask, args=(name,), daemon=True).start()
                window.after(100, show_answer)

        def show_answer():
            if answers.empty():
                window.after(100, show_answer)
                return
            places[:], problem = answers.get()
            found.delete(0, "end")
            for one in places:
                found.insert("end", one["name"])
            search.state(["!disabled"])
            use.state(["!disabled" if places else "disabled"])
            note.config(text="Choose a place" if places else problem)
            if places:
                found.selection_set(0)

        def choose(_=None):
            if found.curselection():
                self.state.change(place=places[found.curselection()[0]], show_weather=True, weather="none",
                                  temperature="")
                window.destroy()

        search.config(command=start)
        use.config(command=choose)
        entry.bind("<Return>", start)
        found.bind("<Double-Button-1>", choose)
        found.bind("<Return>", choose)
        window.after(50, entry.focus_set)

    def show_game(self, name, clicked_at):
        for other in GAMES:              # one game at a time
            window = self.open_windows.get(other)
            if other != name and window is not None and window.winfo_exists():
                window.destroy()
        self.show(name, clicked_at)

    def fill_game(self, name, window, frame):
        title, press_keys, help_words = GAMES[name]
        window.title(title)
        ttk.Label(frame, text="Look at the pod", font=("Segoe UI", 16)).pack()
        ttk.Label(frame, justify="center", text=help_words).pack(pady=(10, 0))
        ttk.Label(frame, text="Keep this window selected while you play.",
                  foreground="gray40").pack(pady=(10, 0))
        held = set()                     # Windows repeats a key that is held down

        def send(**values):
            self.state.change(save=False, keys=sum(KEYS[key] for key in held), **values)

        def pressed(event):
            if event.keysym in KEYS and event.keysym not in held:
                held.add(event.keysym)
                more = event.keysym in press_keys
                send(presses=(self.state.presses + more) % 256)

        def released(event):
            if event.keysym in held:
                held.discard(event.keysym)
                send()

        def left(_):                     # the releases go to another window
            held.clear()
            send()

        window.bind("<KeyPress>", pressed)
        window.bind("<KeyRelease>", released)
        window.bind("<FocusOut>", left)
        frame.bind("<Destroy>", lambda _: self.state.change(save=False, game="none", keys=0))
        self.state.change(save=False, game=name, keys=0)

    def fill_about(self, window, frame):
        window.title("About Claudometer")
        ttk.Label(frame, text="Claudometer", font=("Segoe UI", 16)).pack()
        ttk.Label(frame, text=f"Version {self.version}").pack(pady=(0, 10))
        ttk.Label(frame, justify="center",
                  text="Shows your Claude and Codex usage\non a small desk screen.").pack()
        ttk.Label(frame, text=self.state.status).pack(pady=10)
        ttk.Button(frame, text="Close", command=window.destroy).pack()


def run(state, version, worker):
    """Shows the icon until the user quits. Returns False if the worker stopped by itself."""
    try:
        ctypes.WinDLL("shcore").SetProcessDpiAwareness(1)    # sharp text on scaled screens
    except OSError:
        pass
    commands = queue.Queue()
    windows = Windows(state, version)
    icon = TrayIcon(state, commands)
    icon.start()
    signal.signal(signal.SIGINT, lambda *_: commands.put("quit"))
    tip = None

    def check():
        nonlocal tip
        while not commands.empty():
            command = commands.get()
            if command == "quit":
                windows.root.quit()
                return
            (windows.show_game if command in GAMES else windows.show)(command, icon.clicked_at)
        if icon.data and tip != state.status:
            tip = state.status
            icon.set_tip(f"Claudometer: {tip}")
        if worker.is_alive():
            windows.root.after(100, check)
        else:
            windows.root.quit()

    check()
    windows.root.mainloop()
    state.change()                       # keeps a brightness that is not saved yet
    icon.remove()
    return worker.is_alive()
