"""One start for the whole mod: Savage Wind with the bridge, and Minecraft (run by "Play BotwCraft.bat").

The first time it finds savagewind.exe, or asks for it, and copies the player's saves to play/save. The mod plays on that
copy only: the player's own saves and settings are read and never written. Every start keeps a copy of the mod's saves
in play/backups first.

local.json (made here; local.example.json shows it):
  "savagewind"  savagewind.exe
  "settings"    lines of savagewind.ini that differ while the mod runs
  "minecraft"   a command that starts Minecraft with the mod, as a list. Without it the Minecraft Launcher is opened.
"""
import ctypes, ctypes.wintypes as W, json, os, pathlib, shutil, subprocess, sys, time

ROOT = pathlib.Path(__file__).resolve().parent
PLAY = pathlib.Path(os.environ.setdefault('BOTWCRAFT_DATA', str(ROOT / 'play')))   # session.py works in it
SETTINGS = ROOT / 'local.json'
sys.path.insert(0, str(ROOT))


def say(text=''): print('  ' + text if text else '', flush=True)


def stop(text):
    say(); [say(line) for line in text.split('\n')]; say()
    raise SystemExit(1)


def ask_file(title, pattern):
    """Windows' own Open dialog; None when it is cancelled."""
    class OFN(ctypes.Structure):
        _fields_ = [('lStructSize', W.DWORD), ('hwndOwner', W.HWND), ('hInstance', W.HINSTANCE), ('lpstrFilter', W.LPCWSTR),
                    ('lpstrCustomFilter', W.LPWSTR), ('nMaxCustFilter', W.DWORD), ('nFilterIndex', W.DWORD), ('lpstrFile', W.LPWSTR),
                    ('nMaxFile', W.DWORD), ('lpstrFileTitle', W.LPWSTR), ('nMaxFileTitle', W.DWORD), ('lpstrInitialDir', W.LPCWSTR),
                    ('lpstrTitle', W.LPCWSTR), ('Flags', W.DWORD), ('nFileOffset', W.WORD), ('nFileExtension', W.WORD),
                    ('lpstrDefExt', W.LPCWSTR), ('lCustData', W.LPARAM), ('lpfnHook', ctypes.c_void_p), ('lpTemplateName', W.LPCWSTR),
                    ('pvReserved', ctypes.c_void_p), ('dwReserved', W.DWORD), ('FlagsEx', W.DWORD)]
    buffer = ctypes.create_unicode_buffer(1024)
    ofn = OFN(lStructSize=ctypes.sizeof(OFN), lpstrFilter=pattern, lpstrFile=ctypes.cast(buffer, W.LPWSTR), nMaxFile=1024, lpstrTitle=title, Flags=0x00081800)
    return pathlib.Path(buffer.value) if ctypes.windll.comdlg32.GetOpenFileNameW(ctypes.byref(ofn)) else None


def running(name):
    return name.lower().encode() in subprocess.run(['tasklist', '/fi', f'imagename eq {name}', '/nh'], capture_output=True).stdout.lower()


def configure():
    try: known = json.loads(SETTINGS.read_text(encoding='utf-8'))
    except FileNotFoundError: known = {}
    except ValueError as e: stop(f'local.json cannot be read ({e}).\nCorrect it, or move it away and start again.')
    exe = pathlib.Path(os.path.expandvars(known.get('savagewind', '')))
    if not exe.is_file():
        say('Please choose savagewind.exe in the window that opened.')
        exe = ask_file('BotwCraft: where is savagewind.exe?', 'savagewind.exe\0savagewind.exe\0\0')
        if exe is None: stop('No savagewind.exe was chosen. Start again and choose it.')
        known['savagewind'] = exe.as_posix(); SETTINGS.write_text(json.dumps(known, indent=2), encoding='utf-8')
    home = exe.parent
    if not (home / 'extracted' / 'swgame.dll').is_file(): stop('Savage Wind has not made its game library yet.\nStart Savage Wind once by itself and let it finish its setup, then start BotwCraft again.')
    if not (home / 'savagewind.ini').is_file() or not (home / 'save').is_dir(): stop('Savage Wind has no settings or saves yet.\nStart it once by itself, then start BotwCraft again.')
    if not (ROOT / 'build' / 'botwcraft_savagewind.dll').is_file(): stop('The bridge is not built: build/botwcraft_savagewind.dll is missing.\nRun build.ps1 first (docs/building.md).')
    return known


def back_up():
    saves = PLAY / 'save'
    if saves.is_dir(): shutil.copytree(saves, PLAY / 'backups' / time.strftime('%Y-%m-%d_%H-%M-%S'))
    else: say('Your Breath of the Wild saves are copied for the mod. Your own stay as they are.')


def minecraft(known):
    """True when something was started that brings Minecraft up."""
    command = known.get('minecraft')
    if command:
        try: subprocess.Popen([os.path.expandvars(c) for c in command], cwd=ROOT, env=dict(os.environ, BOTWCRAFT_SAVAGEWIND='1'), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); return True
        except OSError as e: say(f'Minecraft could not be started by the command in local.json: {e}'); return False
    for place in (r'%ProgramFiles(x86)%\Minecraft Launcher\MinecraftLauncher.exe', r'%ProgramFiles%\Minecraft Launcher\MinecraftLauncher.exe'):
        path = os.path.expandvars(place)
        if os.path.exists(path):
            try: subprocess.Popen([path]); return True
            except OSError: pass
    store = 'Microsoft.4297127D64EC6_8wekyb3d8bbwe'   # the Minecraft Launcher from the Microsoft Store has no file to start, only a name
    if (pathlib.Path(os.environ.get('LOCALAPPDATA', '')) / 'Packages' / store).is_dir():
        try: subprocess.Popen(['explorer.exe', rf'shell:AppsFolder\{store}!Minecraft']); return True
        except OSError: pass
    return False


def seen(kind):
    """The bridge's own records of one kind in this session."""
    out = []
    try: text = (PLAY / 'bridge.log').read_text(encoding='utf-8', errors='replace')
    except OSError: return out
    for line in text.splitlines():
        if f'"event":"{kind}"' in line:
            try: out.append(json.loads(line))
            except ValueError: pass
    return out


def main():
    os.system('title BotwCraft'); say(); say('BotwCraft: Breath of the Wild x Minecraft'); say()
    if running('savagewind.exe'): stop('Savage Wind is already running. Close it, then start BotwCraft again.')
    known = configure(); PLAY.mkdir(parents=True, exist_ok=True); back_up()
    log = PLAY / 'bridge.log'
    if log.exists(): log.replace(PLAY / 'bridge-before.log')
    (PLAY / 'input.txt').write_text('')
    import session
    say('Starting Savage Wind...'); game = session.start(control=False)
    until = time.monotonic() + 60
    while not seen('loaded'):
        if game.poll() is not None: stop(f'Savage Wind closed again at once (code {game.returncode}).\nIts own log, savagewind.log, says why.')
        if time.monotonic() > until: say('The bridge did not start: Savage Wind runs without the mod.\nIt needs game version 1.9.0 and a Savage Wind this bridge knows.'); break
        time.sleep(.3)
    missing = [e['name'] for e in seen('missing')]
    if missing: say('This Savage Wind is not the version the bridge was made for. Missing: ' + ', '.join(missing[:6]))
    if not seen('ipc_refused') and minecraft(known): say('Starting Minecraft...' if known.get('minecraft') else 'The Minecraft Launcher opens: press Play on the Fabric installation with BotwCraft.')
    else: say('Please start Minecraft yourself (Fabric, with the BotwCraft mod).')
    say(); say('In the game choose Continue. When the save has loaded, you play as Steve.')
    say('G is A, Backspace is B. F8 changes between Minecraft and the game.'); say('Close the game to end; this window then closes by itself.'); say()
    told = False
    while game.poll() is None:
        if not told and any(e['connected'] for e in seen('minecraft')): told = True; say('Minecraft is connected.')
        time.sleep(1)
    if game.returncode: stop(f'Savage Wind ended with an error (code {game.returncode}).\nFor a report: bridge.log in {PLAY}, and savagewind.log beside savagewind.exe.')
    say('The game was closed. Goodbye.'); return 0


if __name__ == '__main__': raise SystemExit(main())
