"""The game's shadow layers, saved with Steve's camera and with the game's own at the same place (lab/shadow-<name>/)."""
import shutil, sys, time
import numpy as np
import session as s
from ground_check import lines
from draw_shots import shot


def keep(name):
    into = s.LAB / f'shadow-{name}'; into.mkdir(exist_ok=True)
    for f in [*s.LAB.glob('*.raw'), *s.LAB.glob('*-stage*.bin')]: shutil.move(f, into / f.name)   # what an earlier survey left
    before = time.time(); (s.LAB / 'survey.txt').write_text(str(time.time_ns())); time.sleep(1.6)
    for f in [*s.LAB.glob('*.raw'), *s.LAB.glob('*-stage*.bin')]:
        if f.stat().st_mtime > before: shutil.move(f, into / f.name)
    shot(f'shadow-{name}.png')


def read(d, name, t=np.float32): return np.frombuffer(next(d.glob(name)).read_bytes(), t)


def camera(d):
    for at in ('linear', 'geometry'):
        for stage in (0, 5):
            for slot in (5, 1, 0):
                c = read(d, f'{at}-stage{stage}-slot{slot}.bin') if (d / f'{at}-stage{stage}-slot{slot}.bin').is_file() else []
                if len(c) >= 80 and c[15] == 1 and not np.any(c[12:15]) and c[72] > 0 and c[73] > c[72] * 100: return c[:16].reshape(4, 4), c[16:32].reshape(4, 4)
    raise ValueError('no camera')


def check(name):
    d = s.LAB / f'shadow-{name}'; V, P = camera(d)
    w12 = read(d, 'linear-stage5-slot12.bin'); depth = read(d, 'geometry-depth-*.raw').reshape(1080, 1920); mask = read(d, 'lighting-0-fmt37-*.raw', np.uint8).reshape(540, 960, 4)[..., 0]
    print(f'== {name}: FOV {2 * np.degrees(np.arctan(1 / P[1, 1])):.1f}, layers end at', w12[:3].round(2), 'light', w12[112:115].round(3))
    ys, xs = np.mgrid[2:1080:4, 2:1920:4]; z = depth[ys, xs].ravel(); q = np.stack([(xs + .5) / 960 - 1, 1 - (ys + .5) / 540, depth[ys, xs] * 2 - 1, np.ones(xs.shape)], -1).reshape(-1, 4) @ np.linalg.inv(P.astype(float) @ V).T
    p = np.c_[q[:, :3] / q[:, 3:], np.ones(len(q))]; far = -(p @ V.T)[:, 2]; m = mask[ys.ravel() // 2, xs.ravel() // 2]; own = read(d, 'shadow2-stage0-slot12.bin')
    print('   matrices the same while the layers were drawn:', np.abs(own[12:60] - w12[12:60]).max())
    axis = w12[20:23] / np.linalg.norm(w12[20:23]); print('   the first layer looks along', axis.round(3), 'as the sunlight does:', bool(axis @ w12[112:115] > .999), '; distance seen', np.percentile(far[z < .99999], (0, 50, 100)).round(1))
    for i in range(3):
        M = w12[12 + 16 * i:28 + 16 * i].reshape(4, 4).astype(float); u = p @ M.T; u = u[:, :3] / u[:, 3:]; layer = read(d, f'shadow{i}-depth-*.raw', np.uint16).reshape(2048, 2048) / 65535
        band = (z < .99999) & (far > (w12[i - 1] if i else 0)) & (far <= w12[i]); fits = ((u > 0) & (u < 1)).all(1) & band
        if not fits.any(): print('   layer', i, 'pixels', band.sum(), 'none inside its picture; written', (layer < 1).mean().round(3)); continue
        stored = layer[(u[fits, 1] * 2047).astype(int), (u[fits, 0] * 2047).astype(int)]; hidden = stored < u[fits, 2] - .003
        print(f'   layer {i}: pixels {band.sum()}, inside {fits.sum() / band.sum():.3f}, by its picture in shadow {hidden.mean():.3f}, on the surface {(np.abs(stored - u[fits, 2]) < .003).mean():.3f}, nearer casters by {np.median((u[fits, 2] - stored)[hidden]) if hidden.any() else 0:.3f}; the game says shadow {(m[fits] < 12).mean():.3f}; written {(layer < 1).mean():.3f}')


if __name__ == '__main__':
    names = ('steve-0', 'game-0', 'steve-40', 'steve-down')
    if len(sys.argv) < 2:
        from lead_check import begin, end, say
        game = begin()
        try:
            say('key 38'); say('look 0 5'); time.sleep(.8); keep('steve-0'); say('lead 0'); time.sleep(1.5); keep('game-0'); say('lead 1'); time.sleep(1.2); say('look 40 10'); time.sleep(.8); keep('steve-40'); say('look 40 80'); time.sleep(.8); keep('steve-down')
        finally: end(game)
    for n in names:
        try: check(n)
        except Exception as e: print(n, repr(e))
    for kind in ('missing', 'no_sun', 'draw_error', 'gap'): print(kind, lines(kind)[:3])
