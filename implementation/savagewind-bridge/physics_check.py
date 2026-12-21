"""Loads the save and lets the bridge list the physics bodies near Link (lab/bridge.log, "physics")."""
import time
import session as s

game = s.start()
try:
    s.wait(game); s.load(); time.sleep(12); print(s.do('frames 5'))
finally:
    s.ask('exit'); print('game ended', game.wait(20))
for line in [l for l in (s.LAB / 'bridge.log').read_text().splitlines() if '"physics"' in l][-2:]: print(line[:2600])
