"""Both games: Link walks on the land, and the ground given to Minecraft must lie under his feet (lab/bridge.log)."""
import json, statistics, subprocess, sys, time
import session as s

CLIENT = s.ROOT.parent / 'botw-live-bridge' / 'client.py'


def lines(kind):
    out = []
    for line in (s.LAB / 'bridge.log').read_text(encoding='utf-8', errors='replace').splitlines():
        if f'"event":"{kind}"' in line:
            try: out.append(json.loads(line))
            except ValueError: pass
    return out


if __name__ == '__main__':
    game = s.start()
    try:
        s.wait(game); s.load(); print('loaded')
        subprocess.run([sys.executable, '-B', str(CLIENT), 'start'], capture_output=True, text=True)
        until = time.monotonic() + 45
        while time.monotonic() < until:
            both = lines('both')
            if both and both[-1]['mc_flags'] & 1 and lines('ground'): break
            time.sleep(1)
        for x, y in ((0, 1), (1, 0), (0, -1), (-1, 0)):
            s.do(f'stick l {x} {y} 150'); time.sleep(2.7)
        time.sleep(1.5); s.do('shot ground.png', 20); print(s.do('frames 5'))
    finally:
        print(subprocess.run([sys.executable, '-B', str(CLIENT), 'stop'], capture_output=True, text=True).stdout[-160:])
        s.ask('exit'); print('game ended', game.wait(20))
    grounds = lines('ground')
    for g in grounds[:3] + grounds[-2:]: print(json.dumps(g))
    off = [g['at'][1] - g['under'] for g in grounds if g['under'] > -9000]
    if off: print(f'feet over the ground, blocks: median {statistics.median(off):.4f}, from {min(off):.4f} to {max(off):.4f}, {len(off)} of {len(grounds)} looks')
    print(json.dumps(lines('both')[-1]))
