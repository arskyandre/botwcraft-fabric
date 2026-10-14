"""Starts BOTWCraft for one session: the release's launcher (run by "Play BOTWCraft.bat").

The first time, it finds Cemu and the game (or asks for them) and writes local.json beside it. Then, every time: a
copy of the game's saves, the bridge's graphic pack put into Cemu, and Cemu started with the bridge by session.py,
which also puts Cemu's settings back when Cemu closes. Minecraft is started by the player, with the BotwCraft mod;
it finds the bridge by itself, opens its world and hides its window.

In the release this file sits in the `bridge` folder, beside session.py and the other scripts it uses.
"""
import ctypes, ctypes.wintypes as W, hashlib, json, os, pathlib, shutil, subprocess, sys, time
import xml.etree.ElementTree as E

ROOT = pathlib.Path(__file__).resolve().parent
LAB = ROOT / 'lab'
SETTINGS = ROOT / 'local.json'
TITLE = '00050000101c9400'   # Breath of the Wild, Wii U, US
UPDATE = '0005000e101c9400'
# The lab files a play session starts with (native_route.py: run() and play()).
STARTING = {'background.txt': '0', 'observer.txt': '2', 'integrate.txt': '7', 'follow-states.txt': '0 188080 0 25',
            'damage-event.txt': '1', 'actors.txt': '1 5000 1', 'damage-to-botw.txt': '3', 'water.txt': '1 256 5000 1',
            'game-camera.txt': '1', 'frame-survey.txt': '', 'control-at-start.txt': '1'}


def say(text=''):
    print(text, flush=True)


def stop(text):
    say(); say('  ' + text.replace('\n', '\n  ')); say()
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
    ofn = OFN(lStructSize=ctypes.sizeof(OFN), lpstrFilter=pattern, lpstrFile=ctypes.cast(buffer, W.LPWSTR), nMaxFile=1024,
              lpstrTitle=title, Flags=0x00001000 | 0x00000800 | 0x00080000)   # file and path must exist, Explorer style
    return pathlib.Path(buffer.value) if ctypes.windll.comdlg32.GetOpenFileNameW(ctypes.byref(ofn)) else None


def cemu_data(cemu):
    """Where a Cemu keeps settings.xml (the same rule as local.cemu_data)."""
    if (cemu.parent / 'portable').is_dir(): return cemu.parent / 'portable'
    if (cemu.parent / 'settings.xml').exists(): return cemu.parent
    return pathlib.Path(os.environ['APPDATA']) / 'Cemu'


def find_game(data):
    """The game as Cemu lists it (title_list_cache.xml): its code/U-King.rpx, or its .wua/.wux file."""
    try: titles = {t.get('titleId', '').lower(): t for t in E.parse(data / 'title_list_cache.xml').getroot()}
    except (OSError, E.ParseError): return None, False
    base = titles.get(TITLE)
    update = titles.get(UPDATE)
    has_update = update is not None and update.get('version') == '208'
    if base is None: return None, has_update
    place = pathlib.Path(base.findtext('path') or '')
    game = place / 'code' / 'U-King.rpx' if place.is_dir() else place
    return (game if game.exists() else None), has_update


def configure():
    """local.json: Cemu and the game, found or asked for once."""
    try: known = json.loads(SETTINGS.read_text(encoding='utf-8'))
    except (OSError, ValueError): known = {}
    cemu = pathlib.Path(known['cemu']) if known.get('cemu') else None
    if cemu is None or not cemu.exists():
        say('Please choose Cemu.exe (Cemu 2.6) in the window that opened.')
        cemu = ask_file('BOTWCraft: where is Cemu.exe? (Cemu 2.6)', 'Cemu.exe\0Cemu.exe\0Programs\0*.exe\0\0')
        if cemu is None: stop('No Cemu.exe was chosen. Start BOTWCraft again and choose Cemu.exe.')
    import local   # read only for the Cemu build it checks
    if hashlib.sha256(cemu.read_bytes()).hexdigest() != local.CEMU_SHA256:
        stop(f'This Cemu is not the version BOTWCraft needs:\n{cemu}\n\nBOTWCraft works only with Cemu 2.6 (the official Windows build).\n'
             'Install Cemu 2.6, then start BOTWCraft again. To choose another Cemu.exe, delete bridge\\local.json.')
    game = pathlib.Path(known['game']) if known.get('game') else None
    if game is None or not game.exists():
        game, has_update = find_game(cemu_data(cemu))
        if game is None:
            say("Cemu's game list has no Breath of the Wild (US). Please choose the game's U-King.rpx (in its code folder).")
            game = ask_file("BOTWCraft: the game's code\\U-King.rpx", 'U-King.rpx\0U-King.rpx\0Wii U games\0*.rpx;*.wua;*.wux\0\0')
            if game is None: stop('No game was chosen. Start BOTWCraft again and choose U-King.rpx.')
        elif not has_update:
            say('Note: Cemu does not list update v208 of the game. BOTWCraft needs it; the bridge stops with a message without it.')
    known.update(cemu=str(cemu), game=str(game), keep_my_graphic_packs=known.get('keep_my_graphic_packs', True))
    SETTINGS.write_text(json.dumps(known, indent=2), encoding='utf-8')
    return cemu, game


def cemu_running():
    found = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq Cemu.exe', '/NH'], capture_output=True, text=True)
    return 'cemu.exe' in found.stdout.lower()


def main():
    os.system('title BOTWCraft')
    say('BOTWCraft: Breath of the Wild x Minecraft'); say()
    if cemu_running(): stop('Cemu is already running. Close Cemu, then start BOTWCraft again.')
    cemu, game = configure()
    import importlib, local
    importlib.reload(local)   # local.json was (re)written by configure()
    import session
    # BOTWCRAFT_TEST=1, for testing a release: the lab's own saves (bridge/lab/mlc01) and the secondary display.
    test = os.environ.get('BOTWCRAFT_TEST') == '1'
    data = local.cemu_data()
    session.restore_settings()   # a session before that ended without putting them back (a crash, a power cut)
    # The bridge's graphic pack, into Cemu's own graphicPacks (switched on only for this session, by session.py).
    pack = data / 'graphicPacks' / 'NativeBridge'
    pack.mkdir(parents=True, exist_ok=True)
    for file in (ROOT / 'pack').iterdir(): shutil.copy2(file, pack / file.name)
    # A copy of the game's saves before every session: the game saves by itself while you play, and the mod is young.
    saves = local.cemu_mlc() / 'usr/save/00050000/101c9400'
    if saves.is_dir():
        copy = ROOT.parent / 'save-backups' / time.strftime('%Y-%m-%d_%H-%M-%S')
        shutil.copytree(saves, copy); say(f'Your saves were copied to: {copy}')
    for name, value in STARTING.items(): (LAB / name).write_text(value)
    if test: (LAB / 'background.txt').write_text('2')
    say('Starting Cemu with the bridge...')
    for attempt in (1, 2):
        started = subprocess.run([sys.executable, '-B', str(ROOT / 'session.py'), 'start', '--camera-probe', '--live-ipc'] + (['--private-saves'] if test else []), cwd=ROOT,
                                 capture_output=True, text=True)
        if not started.returncode: break
        (LAB / f'start-failure-{attempt}.log').write_text(started.stdout + started.stderr)
        if attempt == 2:
            reason = (started.stderr.strip().splitlines() or ['unknown'])[-1]
            stop(f'Cemu could not be started with the bridge.\n{reason}\n\nThe details are in bridge\\lab\\start-failure-2.log.')
        time.sleep(5)
    owned = json.loads((LAB / 'process.json').read_text())
    # What the play plan turns on once the session is up (native_route.py): the stream of the game's world to
    # Minecraft, and Minecraft's picture drawn in the game's.
    (LAB / 'native-stream.txt').write_text('1'); (LAB / 'live-render.txt').write_text('1'); (LAB / 'render.txt').write_text('0 0 0 0 0')
    time.sleep(8)
    try:
        import rig
        rig.maximize(LAB)
    except Exception: pass   # a window that is not up yet stays as Cemu opens it
    say(); say('Cemu is running. Now:')
    say('  1. Start Minecraft 26.3 with Fabric and the BotwCraft mod (if it is not running already).')
    say('     Its window goes away by itself when it has found the game; that is normal.')
    say('  2. In the game, choose Continue or a save with your controller (or G for A, Backspace for B).')
    say('  3. When the save has loaded, you play as Steve. F8 switches between Minecraft and the game.')
    say(); say('Close Cemu to end the session. This window closes by itself then.')
    while True:
        handle = ctypes.windll.kernel32.OpenProcess(0x00100000, False, owned['pid'])   # SYNCHRONIZE
        if not handle: break
        ctypes.windll.kernel32.WaitForSingleObject(ctypes.c_void_p(handle), 0xFFFFFFFF); ctypes.windll.kernel32.CloseHandle(ctypes.c_void_p(handle))
        break
    for attempt in range(20):
        try: session.restore_settings(); break
        except RuntimeError: time.sleep(.5)
    say('Cemu has closed and its settings are back as they were. Goodbye!')


if __name__ == '__main__':
    try: main()
    except SystemExit: raise
    except BaseException as error:
        import traceback
        (LAB / 'start-error.log').write_text(traceback.format_exc())
        stop(f'Something went wrong: {error!r}\nThe details are in bridge\\lab\\start-error.log.')
