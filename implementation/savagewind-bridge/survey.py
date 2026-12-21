"""Writes down one frame of the game: lab/survey-N.txt (frame.h). `python -B survey.py [settings name=value ...]`"""
import glob, sys, time
import session as s

changes = dict(a.split('=', 1) for a in sys.argv[1:])
game = s.start(changes)
try:
    s.wait(game); s.load(); time.sleep(3)
    for i in range(2): (s.LAB / 'survey.txt').write_text(str(time.time())); time.sleep(1.5)
    print(s.do('frames 2'))
finally: s.ask('exit'); game.wait(20)
print(sorted(glob.glob(str(s.LAB / 'survey-*.txt')))[-2:])
