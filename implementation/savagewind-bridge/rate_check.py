"""Frame times at a frame rate limit (python rate_check.py 120): standing, turning, sprinting, beside enemies."""
import sys, time
import session as s
from draw_shots import shot
from ground_check import lines
from lead_check import begin, command, end, say

W, SPRINT = 26, 225


def measure(name, during=None, seconds=4):
    """Does it for that long, then asks for the frames of that time (the command tells of the past)."""
    until = time.monotonic() + seconds + .2
    if during: during(until)
    time.sleep(max(0, until - time.monotonic())); began = time.monotonic(); out = s.do(f'frames {seconds}', 20); waited = time.monotonic() - began
    both = lines('both')[-seconds:]; worst = max((b['worst'] for b in both), default=0); lead = all(b['mode'] == 2 for b in both)
    print(f"{name:10} {out['fps_avg']:6.1f} FPS | p50 {out['frame_ms_p50']:.1f}  p95 {out['frame_ms_p95']:.1f}  p99 {out['frame_ms_p99']:.1f}  max {out['frame_ms_max']:.1f} ms | over 33 ms: {out['over_33_ms']} | Steve led all the time: {lead}, Link behind him at most {worst:.2f} units | asked in {waited:.1f} s", flush=True)


def turning(until):
    yaw = 0
    while time.monotonic() < until: yaw += 12; say(f'look {yaw % 360} 5')


if __name__ == '__main__':
    rate = sys.argv[1]; game = begin({'frame_rate': rate})
    try:
        say('key 38'); say('look 0 5'); command('/effect give @s resistance 60 4 true'); time.sleep(3); print('limit', rate); measure('standing'); measure('turning', turning)
        say('look 0 5'); say(f'down {SPRINT}'); say(f'down {W}'); measure('sprinting'); say(f'up {W}'); say(f'up {SPRINT}')
        s.do('teleport 26 118.5 1606'); time.sleep(3); measure('enemies', turning); shot(f'rate-{rate}.png')
    finally: end(game)
    for kind in ('missing', 'draw_error', 'gap'): print(kind, [x for x in lines(kind) if x['ms'] > 40000][:4])
