"""The game's numbers for its weapons, armour, arrows and food, for the mod (report 88, steps 7-10): read from the player's copy
of the game (Actor/ActorInfo.product.sbyml) into lab/item-info.json at Minecraft's launch (client.py). Nothing of the
game's goes into the project.

  {"Weapon_Sword_001": {"kind": "WeaponSmallSword", "attack": 5, "life": 20, "guard": 0}, "Armor_002_Upper": {"kind":
   "ArmorUpper", "defence": 5, "stars": 2, "icon": "Armor_001_Upper"}, "Item_Fruit_A": {"kind": "Item", "heal": 2}, ...}

heal is in the game's quarter hearts. "_format" says which fields the file has: an older file is written anew.

  python -B item_info.py           writes the file if it is missing
  python -B item_info.py --again   writes it anew
"""
import json, os, pathlib, sys

import byml
import local

LAB = pathlib.Path(__file__).resolve().parent / 'lab'
OUT = LAB / 'item-info.json'
# ActorInfo's names → the file's.
FIELDS = {'profile': 'kind', 'attackPower': 'attack', 'generalLife': 'life', 'weaponCommonGuardPower': 'guard',
          'armorDefenceAddLevel': 'defence', 'armorStarNum': 'stars', 'armorNextRankName': 'next', 'itemUseIconActorName': 'icon',
          'cureItemHitPointRecover': 'heal', 'cureItemEffectType': 'effect', 'cureItemEffectLevel': 'effectLevel',
          'cureItemEffectiveTime': 'effectTime'}
FORMAT = 2


def folders():
    """The content folders, the update's first (as actor_names.py)."""
    places = list(local.SETTINGS.get('game_content', []))
    if local.SETTINGS.get('game'):
        places.append(str(pathlib.Path(os.path.expandvars(local.SETTINGS['game'])).parent.parent / 'content'))
    return [pathlib.Path(os.path.expandvars(p)) for p in places]


def read():
    """{actor: its numbers} for every weapon, armour and arrow; {} when the game's ActorInfo is not found."""
    for folder in folders():
        file = folder / 'Actor/ActorInfo.product.sbyml'
        if not file.is_file():
            continue
        out = {}
        for actor in byml.read(file.read_bytes())['Actors']:
            profile = actor.get('profile', '')
            if not (profile.startswith('Weapon') or profile.startswith('Armor') or profile == 'Bullet' or actor.get('itemUseIconActorName')
                    or actor.get('cureItemHitPointRecover')):
                continue
            out[actor['name']] = {short: actor[name] for name, short in FIELDS.items() if actor.get(name) not in (None, '', 'None')}
        out['_format'] = FORMAT
        return out
    return {}


def ensure(again=False):
    """The file's path, written first if needed; None when the game's ActorInfo is not found."""
    if OUT.is_file() and not again:
        try:
            if json.loads(OUT.read_text(encoding='utf-8')).get('_format') == FORMAT:
                return OUT
        except (OSError, ValueError):
            pass
    try:
        info = read()
    except (OSError, KeyError, AssertionError, ValueError) as error:
        print(f'item info: not read ({error})', file=sys.stderr); return None
    if not info:
        return None
    LAB.mkdir(exist_ok=True)
    OUT.write_text(json.dumps(info, sort_keys=True, indent=0), encoding='utf-8')
    return OUT


def load():
    """The file's contents (made first if needed), or {}."""
    path = ensure()
    return json.loads(path.read_text(encoding='utf-8')) if path else {}


if __name__ == '__main__':
    path = ensure(again='--again' in sys.argv)
    print(path, len(json.loads(path.read_text(encoding='utf-8'))) if path else 'not found')
