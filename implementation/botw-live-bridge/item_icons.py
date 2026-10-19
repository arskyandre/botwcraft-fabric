"""The game's item icons as a Minecraft resource pack, made from the player's copy of the game (nothing of the game's
is kept in the project): UI/StockItem/<actor>.sbitemico (Yaz0, a BFRES with one texture, gx2.py) for every item, as
lab/minecraft/resourcepacks/botw-icons. The pack gives the mod's botw_item (report 88) the icon of the game's thing it
is, by its component botwcraft:botw_name. The launcher (client.py) makes it once and switches it on.

  python -B item_icons.py           makes the pack if it is missing, prints how many icons
  python -B item_icons.py --again   makes it anew
"""
import io, json, os, pathlib, sys

import gx2
import local
from actor_pack import yaz0

LAB = pathlib.Path(__file__).resolve().parent / 'lab'
PACK = LAB / 'minecraft' / 'resourcepacks' / 'botw-icons'
SIZE = 24  # pixels; the game's are 96. 48 made Minecraft's item atlas 4096x2048, too large for the render ring (route-418)
FORMAT = 97  # Minecraft 26.3's resource format, as the lab's skin pack


def folders():
    """The game's UI/StockItem folders, in the order of local.json "game_content" (the update's first), else beside
    the game's code (as actor_names.py)."""
    places = list(local.SETTINGS.get('game_content', []))
    if local.SETTINGS.get('game'):
        places.append(str(pathlib.Path(os.path.expandvars(local.SETTINGS['game'])).parent.parent / 'content'))
    return [pathlib.Path(p) / 'UI' / 'StockItem' for p in places if (pathlib.Path(p) / 'UI' / 'StockItem').is_dir()]


def make():
    from PIL import Image
    found = {}
    for folder in folders():
        for file in folder.glob('*.sbitemico'):
            found.setdefault(file.stem, file)
    if not found:
        return 0
    cases = []
    for name in sorted(found):
        data = yaz0(found[name].read_bytes())
        width, height, pixels = gx2.decode(data[data.find(b'FTEX'):])
        key = name.lower()
        image = Image.frombytes('RGBA', (width, height), pixels).resize((SIZE, SIZE), Image.LANCZOS)
        texture = PACK / 'assets/botwcraft/textures/item/botw' / (key + '.png')
        texture.parent.mkdir(parents=True, exist_ok=True)
        buffer = io.BytesIO(); image.save(buffer, 'PNG'); texture.write_bytes(buffer.getvalue())
        model = PACK / 'assets/botwcraft/models/item/botw' / (key + '.json')
        model.parent.mkdir(parents=True, exist_ok=True)
        model.write_text(json.dumps({'parent': 'minecraft:item/generated', 'textures': {'layer0': f'botwcraft:item/botw/{key}'}}))
        cases.append({'when': name, 'model': {'type': 'minecraft:model', 'model': f'botwcraft:item/botw/{key}'}})
    cases += shared_icons(found)
    definition = {'model': {'type': 'minecraft:select', 'property': 'minecraft:component', 'component': 'botwcraft:botw_name',
                            'cases': cases, 'fallback': {'type': 'minecraft:model', 'model': 'botwcraft:item/botw_item'}}}
    target = PACK / 'assets/botwcraft/items/botw_item.json'
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(definition))
    (PACK / 'pack.mcmeta').write_text(json.dumps({'pack': {'description': "The game's item icons, from your copy of the game", 'min_format': FORMAT, 'max_format': FORMAT}}))
    return len(cases)


def shared_icons(found):
    """Things with no icon of their own that show another's: the game draws armour with upgrade stars (Armor_002_Upper,
    the Hylian Tunic with one star) with the icon of the same armour without stars. Found by the game's English name
    and the same body part (actor_names.py); the lowest number wins."""
    import actor_names
    names = actor_names.read()
    by_name = {}
    for actor in sorted(found):
        if actor in names:
            by_name.setdefault((names[actor], actor.rsplit('_', 1)[-1]), actor)
    cases = []
    for actor, text in sorted(names.items()):
        if actor in found or not actor.startswith('Armor_'):
            continue
        base = by_name.get((text, actor.rsplit('_', 1)[-1]))
        if base:
            cases.append({'when': actor, 'model': {'type': 'minecraft:model', 'model': f'botwcraft:item/botw/{base.lower()}'}})
    return cases


def ensure(again=False):
    """The pack's folder, made first if needed; None when the game's icons are not found."""
    if (PACK / 'pack.mcmeta').is_file() and not again:
        return PACK
    try:
        count = make()
    except (OSError, KeyError, AssertionError, ValueError) as error:
        print(f'item icons: not made ({error})', file=sys.stderr); return None
    return PACK if count else None


if __name__ == '__main__':
    import time
    began = time.time()
    pack = ensure('--again' in sys.argv)
    print(pack, len(list((PACK / 'assets/botwcraft/textures/item/botw').glob('*.png'))) if pack else 0, 'icons', f'{time.time() - began:.1f} s')
