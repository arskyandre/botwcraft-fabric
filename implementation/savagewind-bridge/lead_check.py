"""Steve leads: keys go to Minecraft's player, and Link's body and the camera must follow (lab/bridge.log, pictures)."""
import json, pathlib, shutil, statistics, subprocess, sys, time
import session as s
from ground_check import lines, CLIENT

say = s.tell


def shot(name):
    s.do(f'shot {name}', 20); shutil.move(s.exe().parent / name, s.LAB / name)


def command(text):
    """A line in Minecraft's chat."""
    say('key 23'); time.sleep(.25); say('text ' + text); time.sleep(.15); say('key 40'); time.sleep(.25)


def begin(changes=None):
    """Both games, until Steve leads."""
    (s.LAB / 'input.txt').write_text(''); game = s.start(changes)
    s.wait(game)   # the shared memory is there: both load at once
    client = subprocess.Popen([sys.executable, '-B', str(CLIENT), 'start'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    s.load(); client.wait(90)
    until = time.monotonic() + 45
    while time.monotonic() < until:
        both = lines('both')
        if both and both[-1]['mode'] == 2: return game
        time.sleep(.5)
    print('Steve does not lead:', json.dumps(lines('both')[-1])); return game


def end(game):
    subprocess.run([sys.executable, '-B', str(CLIENT), 'stop'], capture_output=True, text=True)
    if game.poll() is not None: print('the game had ended already (its window closed, if this is 0):', game.returncode); return
    try: s.ask('exit'); print('game ended', game.wait(20))
    except (OSError, ValueError, subprocess.TimeoutExpired): game.kill(); print('game did not answer (it crashed or hangs): closed', game.wait(20))   # this run's own game only


if __name__ == '__main__':
    W, SNEAK, SPRINT = 26, 224, 225; game = begin(); looks = []

    def look(name):
        both = lines('both')[-1]; looks.append((name, both)); return both
    try:
        for yaw in (0, 90, 200):
            say(f'look {yaw} 5'); say(f'down {W}'); time.sleep(1.1); look(f'walk {yaw}'); say(f'up {W}')
        say(f'down {SNEAK}'); time.sleep(1.8); look('sneak'); say(f'up {SNEAK}'); time.sleep(1.8); look('up again')
        say(f'down {SPRINT}'); say(f'down {W}'); time.sleep(2.1); look('sprint'); shot('lead.png'); say(f'up {W}'); say(f'up {SPRINT}')
        print(s.do('frames 3'))
    finally: end(game)
    for name, b in looks: print(name, {k: b[k] for k in ('sent', 'steve', 'drives', 'places', 'error', 'worst', 'look', 'link_yaw', 'mc_flags', 'life')}, 'state %08x' % b['link_state'])
    for kind in ('mode', 'lead', 'moved_by_game', 'missing', 'screens'):
        for x in lines(kind)[:8]: print(x)
