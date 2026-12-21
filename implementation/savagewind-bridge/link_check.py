"""The first checks of the link: Link's position and the time of day in Minecraft, and /time set in the game."""
import json
import pathlib
import shutil
import subprocess
import sys
import time
import session as s

BRIDGE = s.ROOT.parent / 'botw-live-bridge'


def last(event='both'):
    lines = [json.loads(l) for l in (s.LAB / 'bridge.log').read_text().splitlines() if l.startswith('{')]
    return next((l for l in reversed(lines) if l['event'] == event), None)


def client(action): return subprocess.run([sys.executable, '-B', 'client.py', action], cwd=BRIDGE, capture_output=True, text=True)


def shot(name):
    s.do(f'shot {name}', 20)
    shutil.move(s.exe().parent / name, s.LAB / name)


def main():
    (s.LAB / 'input.txt').write_text('')
    game = s.start()
    try:
        s.wait(game)
        s.load()
        print('in the world', flush=True)
        r = client('start'); print('minecraft:', r.stdout.strip()[-120:], r.stderr.strip()[-300:], flush=True)
        until = time.monotonic() + 90
        while time.monotonic() < until and not (last()['mc_flags'] & 1): time.sleep(1)
        print('minecraft in its world:', last(), flush=True); time.sleep(3)
        before = last(); s.do('stick l 0 1 120'); time.sleep(4); after = last()
        print('walked:', before['link'], '->', after['link'], 'steve', after['steve'], 'asked', after['sent'], flush=True)
        print('game hour', last()['hour'], s.do('state'), flush=True)
        (s.LAB / 'input.txt').write_text('1 key 23\n'); time.sleep(1)
        with (s.LAB / 'input.txt').open('a') as f: f.write('2 text /time set 14000\n')
        time.sleep(1)
        with (s.LAB / 'input.txt').open('a') as f: f.write('3 key 40\n')
        time.sleep(3); print('set:', last('world_time'), 'hour', last()['hour'], flush=True); shot('shot-2.png')
    finally:
        print(client('stop').stdout.strip()[-200:])
        try: s.ask('exit'); print('game ended', game.wait(20))
        except Exception as e: print('exit:', e)


if __name__ == '__main__': main()
