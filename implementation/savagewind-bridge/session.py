"""Starts Savage Wind with the bridge, on its own save folder and its own settings.

Nothing in Savage Wind's folder is changed by this file: the saves and the settings are copies in lab/, and the
bridge's library is named by an environment variable. (Savage Wind itself writes its log and shader cache there.)
"""
import json
import os
import pathlib
import re
import shutil
import socket
import subprocess
import time

ROOT = pathlib.Path(__file__).resolve().parent
LAB = ROOT / 'lab'
DLL = ROOT / 'build' / 'botwcraft_savagewind.dll'
PORT = 47611
HEADLESS = os.environ.get('BOTWCRAFT_HEADLESS') == '1'                      # for tests: no window
HANDS_OFF = HEADLESS or os.environ.get('BOTWCRAFT_HANDS_OFF') == '1'        # for tests: no sound, and the mouse, keyboard and focus are left alone
DISPLAY = os.environ.get('BOTWCRAFT_DISPLAY')                               # another display for this run: "2 NAME"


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


def start(changes=None, extra=None):
    """Starts the game. local.json "settings" and `changes` are lines of savagewind.ini for the bridge's own copy."""
    unseen = {**({'fullscreen': '0'} if HEADLESS else {}), **({'volume': '0.00'} if HANDS_OFF else {}), **({'display': DISPLAY} if DISPLAY else {})}
    prepare({'start_at_continue': '1', 'discord_rpc': '0', **local().get('settings', {}), **unseen, **(changes or {})})
    home = exe().parent
    env = dict(os.environ, SAVAGEWIND_GAME_LIB=str(DLL), BOTWCRAFT_DIR=LAB.as_posix(),
               BOTWCRAFT_GAME_LIB=str(home / 'extracted' / 'swgame.dll'),
               SAVAGEWIND_SAVE_DIR=(LAB / 'save').as_posix(), SAVAGEWIND_SETTINGS=(LAB / 'savagewind.ini').as_posix(),
               SAVAGEWIND_CONTROL=str(PORT), SAVAGEWIND_NO_LAUNCHER='1', SAVAGEWIND_NO_UPDATE_CHECK='1',
               **({'SAVAGEWIND_HIDDEN': '1'} if HEADLESS else {}),
               **({'SAVAGEWIND_NO_USER_INPUT': '1', 'BOTWCRAFT_HANDS_OFF': '1', 'SDL_WINDOW_ACTIVATE_WHEN_SHOWN': '0', 'SDL_WINDOW_ACTIVATE_WHEN_RAISED': '0', 'SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS': '0'} if HANDS_OFF else {}), **(extra or {}))
    # The bridge's C++ runtime is linked in, but a MinGW folder on the PATH must not give Savage Wind other DLLs.
    return subprocess.Popen([str(exe())], cwd=home, env=env)


def ask(line, timeout=5):
    """One command to Savage Wind's own control port; its answer as a dictionary."""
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
