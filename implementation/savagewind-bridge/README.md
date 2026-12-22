# The bridge for Savage Wind Recomp (work in progress)

[Savage Wind Recomp](https://github.com/Revivedx/SavageWindRecomp) runs Breath of the Wild for Switch (1.9.0) as a
Windows program, made on the player's machine from their own copy. This folder is the start of a bridge for it, beside
the one for Cemu (`../botw-live-bridge`). The Minecraft mod and the protocol are the same.

You play as Steve in the game's world: its ground, enemies, damage, hearts, stamina, food, items, runes, shrines, scenes,
saves and Game Over work, and Minecraft is drawn in the game's picture. Blocks are solid for the game's creatures too. Still
open: how armour looks, the cooking pot's screen, the aim at giants, and hits by the game's arrows and thrown things.

## How it gets in
Savage Wind loads the recompiled game from the library that `SAVAGEWIND_GAME_LIB` names. The bridge is that library: it
loads the player's own `swgame.dll` and passes its tables on, with a few of the calls from the game into the runtime
led through the bridge first. No file of Savage Wind or of the game is changed. It works with game version 1.9.0 and
library ABI 4; anything else runs without the bridge.

## Files
- `probe.cpp`, `gamelib.h`: the library and its hooks. `game.h`: what is read each frame. `physics.h`: the physics world.
  `link.h`: the shared memory with Minecraft.
- `Play BotwCraft.bat`, `start.py`: one start for both games, for playing (its saves are a copy, in `play/`).
- `session.py`: starts the game with its own copy of the saves and settings (in `lab/`) and speaks to its control port.
- `havok_layout.py`: prints the layout of Havok's classes, from descriptions in the player's copy of the game.
- `link_check.py`, `physics_check.py`: short runs that check the above. `link_check.py` needs the Minecraft side of the
  Cemu bridge set up.

## Build and play
Build with `build.ps1`, then double-click `Play BotwCraft.bat`. The first time it asks for `savagewind.exe` and copies your
saves to `play/save`; the mod plays on that copy and never writes to your own. It keeps a backup before every start. It opens
the Minecraft Launcher: press Play on a Fabric installation with the BotwCraft mod. To start another Minecraft, name its
command in `local.json` (`"minecraft"`, a list). Then choose Continue in the game.

For the tests, copy `local.example.json` to `local.json` and name your `savagewind.exe`.
