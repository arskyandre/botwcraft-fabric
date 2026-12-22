"""Starts Savage Wind with the bridge, on its own save folder and its own settings.

Nothing in Savage Wind's folder is changed by this file: the saves and the settings are copies in lab/, and the
bridge's library is named by an environment variable. (Savage Wind itself writes its log and shader cache there.)
"""
import ctypes
import ctypes.wintypes as w
import json
import os
import pathlib
import re
import shutil
import socket
import subprocess
import time

ROOT = pathlib.Path(__file__).resolve().parent
LAB = pathlib.Path(os.environ.get('BOTWCRAFT_DATA') or ROOT / 'lab')      # start.py, for play: a folder of its own
DLL = ROOT / 'build' / 'botwcraft_savagewind.dll'
PORT = 47611
DISPLAY = os.environ.get('BOTWCRAFT_DISPLAY')                               # another display for this run: "2 NAME"
AWAY = bool(DISPLAY) and ctypes.windll.user32.GetSystemMetrics(80) < int(DISPLAY.split()[0])   # that display is not connected: no window then, rather than one on the main display
HEADLESS = AWAY or os.environ.get('BOTWCRAFT_HEADLESS') == '1'              # for tests: no window
HANDS_OFF = HEADLESS or os.environ.get('BOTWCRAFT_HANDS_OFF') == '1'        # for tests: no sound, and the mouse, keyboard and focus are left alone


def local(): return json.loads((ROOT / 'local.json').read_text(encoding='utf-8'))


def exe():
    named = local().get('savagewind', '')
    found = pathlib.Path(os.path.expandvars(named))
    if not found.is_file(): raise SystemExit('local.json: "savagewind" must name savagewind.exe (local.example.json)')
    return found


def prepare(changes):
    """The lab's saves (copied once from the player's) and a settings file: the player's with `changes`."""
    LAB.mkdir(exist_ok=True)
    home = exe().parent
    if not (LAB / 'save').exists(): shutil.copytree(home / 'save', LAB / 'save')
    text = (home / 'savagewind.ini').read_text(encoding='utf-8')
    for name, value in changes.items():
        text, n = re.subn(rf'(?m)^{re.escape(name)} = .*$', lambda _: f'{name} = {value}', text)
        if not n: text += f'{name} = {value}\n'
    (LAB / 'savagewind.ini').write_text(text, encoding='utf-8')


class Entry(ctypes.Structure):
    _fields_ = [('size', w.DWORD), ('usage', w.DWORD), ('pid', w.DWORD), ('heap', ctypes.c_size_t), ('module', w.DWORD), ('threads', w.DWORD),
                ('parent', w.DWORD), ('priority', ctypes.c_long), ('flags', w.DWORD), ('name', ctypes.c_char * 260)]


class Game:
    """The Savage Wind started here. At times it starts itself anew at once and the first program ends: then its child is followed, and no other."""
    def __init__(self, first):
        self.first, self.pid, self.handle, self.returncode = first, first.pid, None, None
        self.k = ctypes.WinDLL('kernel32', use_last_error=True); self.k.OpenProcess.restype = self.k.CreateToolhelp32Snapshot.restype = w.HANDLE
        for f in (self.k.WaitForSingleObject, self.k.TerminateProcess): f.argtypes = [w.HANDLE, w.DWORD]
        self.k.CloseHandle.argtypes = [w.HANDLE]; self.k.GetExitCodeProcess.argtypes = [w.HANDLE, ctypes.c_void_p]
        for f in (self.k.Process32First, self.k.Process32Next): f.argtypes = [w.HANDLE, ctypes.c_void_p]

    def child(self):
        """Held open from here on, so that its number cannot come to mean another program."""
        shot = self.k.CreateToolhelp32Snapshot(2, 0); e = Entry(size=ctypes.sizeof(Entry)); more = self.k.Process32First(shot, ctypes.byref(e)); found = None
        while more:
            if e.parent == self.pid and e.name.lower() == b'savagewind.exe': found = e.pid; break
            more = self.k.Process32Next(shot, ctypes.byref(e))
        self.k.CloseHandle(shot)
        if not found: return False
        self.handle = self.k.OpenProcess(0x101001, False, found)   # wait, ask, end
        if self.handle: self.pid = found; print('Savage Wind started itself anew:', found, flush=True)
        return bool(self.handle)

    def poll(self):
        if self.returncode is not None: return self.returncode
        if self.handle is None:
            code = self.first.poll()
            if code is None or self.child(): return None
        elif self.k.WaitForSingleObject(self.handle, 0) == 0: n = w.DWORD(); self.k.GetExitCodeProcess(self.handle, ctypes.byref(n)); code = n.value
        else: return None
        self.returncode = code; return code

    def wait(self, timeout=None):
        until = time.monotonic() + (timeout if timeout is not None else 1e9)
        while self.poll() is None:
            if time.monotonic() > until: raise subprocess.TimeoutExpired('savagewind.exe', timeout)
            time.sleep(.1)
        return self.returncode

    def kill(self):
        if self.poll() is None: self.k.TerminateProcess(self.handle, 1) if self.handle else self.first.kill()


def start(changes=None, extra=None, control=True):
    """Starts the game. local.json "settings" and `changes` are lines of savagewind.ini for the bridge's own copy."""
    unseen = {**({'fullscreen': '0'} if HEADLESS else {}), **({'volume': '0.00'} if HANDS_OFF else {}), **({'display': DISPLAY} if DISPLAY and not AWAY else {})}
    prepare({'start_at_continue': '1', 'discord_rpc': '0', **local().get('settings', {}), **unseen, **(changes or {})})
    home = exe().parent
    env = dict(os.environ, SAVAGEWIND_GAME_LIB=str(DLL), BOTWCRAFT_DIR=LAB.as_posix(),
               BOTWCRAFT_GAME_LIB=str(home / 'extracted' / 'swgame.dll'),
               SAVAGEWIND_SAVE_DIR=(LAB / 'save').as_posix(), SAVAGEWIND_SETTINGS=(LAB / 'savagewind.ini').as_posix(),
               SAVAGEWIND_NO_LAUNCHER='1', SAVAGEWIND_NO_UPDATE_CHECK='1',
               **({'SAVAGEWIND_CONTROL': str(PORT)} if control else {}),   # the port for tests
               **({'SAVAGEWIND_HIDDEN': '1'} if HEADLESS else {}),
               **({'SAVAGEWIND_NO_USER_INPUT': '1', 'BOTWCRAFT_HANDS_OFF': '1', 'SDL_WINDOW_ACTIVATE_WHEN_SHOWN': '0', 'SDL_WINDOW_ACTIVATE_WHEN_RAISED': '0', 'SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS': '0'} if HANDS_OFF else {}), **(extra or {}))
    # The bridge's C++ runtime is linked in, but a MinGW folder on the PATH must not give Savage Wind other DLLs.
    return Game(subprocess.Popen([str(exe())], cwd=home, env=env))


def tell(text):
    """A line for the bridge (link.h: typed). It takes each once, by a number that must be above the last."""
    file = LAB / 'input.txt'; last = [int(l.split()[0]) for l in file.read_text().splitlines() if l.strip()] if file.exists() else []
    with file.open('a') as f: f.write(f'{max(last, default=0) + 1} {text}\n')
    time.sleep(.08)


def ask(line, timeout=5):
    """One command to Savage Wind's own control port; its answer as a dictionary."""
    # Not its "teleport": on its first use it looks for Link's place by trying numbers all over the memory, and the game can die of it.
    if line.startswith('teleport '): tell('go ' + line[9:]); return {'ok': True, 'data': {'by': 'bridge'}}
    with socket.create_connection(('127.0.0.1', PORT), timeout=timeout) as s:
        s.sendall((line + '\n').encode())
        data = b''
        while not data.endswith(b'\n'):
            part = s.recv(65536)
            if not part: break
            data += part
    return json.loads(data)


def wait(game, seconds=90):
    """Until the control port answers."""
    until = time.monotonic() + seconds
    while time.monotonic() < until:
        if game.poll() is not None: raise SystemExit(f'Savage Wind ended ({game.returncode})')
        try: return ask('ping')
        except (OSError, ValueError): time.sleep(.5)
    raise SystemExit('the control port did not answer')


def do(line, timeout=5):
    """A command that must work: its data, or an error."""
    answer = ask(line, timeout)
    if not answer.get('ok'): raise RuntimeError(f'{line}: {answer.get("error")}')
    return answer['data']


def load(seconds=60):
    """From the title screen into the newest save (start_at_continue = 1 puts the title's pointer on Continue)."""
    until = time.monotonic() + seconds
    pressed = 0
    while time.monotonic() < until:
        if ask('pos')['ok']: return
        if do('state')['uptime_s'] > 12 and time.monotonic() - pressed > 6: do('press a'); pressed = time.monotonic()
        time.sleep(.5)
    raise SystemExit('the save did not load')
