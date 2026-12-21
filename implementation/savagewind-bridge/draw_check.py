"""Minecraft in the game's picture: a few blocks are put before Steve, and pictures of them taken (lab/draw-*.png)."""
import json, time
import session as s
from ground_check import lines
from lead_check import begin, command, end, say
from draw_shots import shot

SNEAK = 224
game = begin()
try:
    say('look 0 5'); say('key 38'); time.sleep(.5); shot('draw-0.png')
    for line in ('/fill ~-3 ~ ~5 ~-3 ~3 ~5 stone', '/fill ~-2 ~ ~5 ~-1 ~2 ~5 glass', '/setblock ~0 ~ ~5 water', '/fill ~1 ~ ~5 ~2 ~2 ~5 oak_leaves[persistent=true]', '/setblock ~-3 ~4 ~5 torch',
                 '/fill ~3 ~ ~4 ~4 ~3 ~7 oak_planks', '/setblock ~2 ~ ~4 poppy', '/summon pig ~-1 ~1 ~3'): command(line)
    time.sleep(1.5); shot('draw-1.png'); before = lines('both')[-1]
    say(f'down {SNEAK}'); time.sleep(1.5); crouched = lines('both')[-1]; say(f'up {SNEAK}'); time.sleep(1.2); after = lines('both')[-1]
    say('look 40 20'); time.sleep(.4); shot('draw-2.png')
    say('key 62'); time.sleep(.6); shot('draw-3.png'); print(json.dumps(s.do('frames 4', 10))[:600])
finally: end(game)
for name, b in (('standing', before), ('crouched', crouched), ('after', after)): print(name, '%08x' % b['link_state'], b['mc_flags'])
for x in lines('drawn')[-3:]: print(x)
for kind in ('draw_error', 'missing', 'bad_message', 'render_ring', 'window', 'draw_ready', 'moved_by_game', 'gap', 'minecraft'):
    found = lines(kind); print(kind, len(found), found[:6])
