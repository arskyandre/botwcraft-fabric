# The bridge for Savage Wind Recomp (work in progress)

[Savage Wind Recomp](https://github.com/Revivedx/SavageWindRecomp) runs Breath of the Wild for Switch (1.9.0) as a
Windows program, made on the player's machine from their own copy. This folder is the start of a bridge for it, beside
the one for Cemu (`../botw-live-bridge`). The Minecraft mod and the protocol are the same.

It works so far: the time of day both ways (`/time set` too), and Minecraft's player is put where Link stands. The
bridge can list the bodies of the game's physics world. Not yet: ground in Minecraft, Steve leading, Minecraft drawn in
the game's picture, enemies, items. It is not playable.

## How it gets in
Savage Wind loads the recompiled game from the library that `SAVAGEWIND_GAME_LIB` names. The bridge is that library: it
loads the player's own `swgame.dll` and passes its tables on, with a few of the calls from the game into the runtime
led through the bridge first. No file of Savage Wind or of the game is changed. It works with game version 1.9.0 and
library ABI 4; anything else runs without the bridge.

## Files
- `probe.cpp`, `gamelib.h`: the library and its hooks. `game.h`: what is read each frame. `physics.h`: the physics world.
  `link.h`: the shared memory with Minecraft.
- `session.py`: starts the game with its own copy of the saves and settings (in `lab/`) and speaks to its control port.
- `havok_layout.py`: prints the layout of Havok's classes, from descriptions in the player's copy of the game.
- `link_check.py`, `physics_check.py`: short runs that check the above. `link_check.py` needs the Minecraft side of the
  Cemu bridge set up.

## Build and run
Copy `local.example.json` to `local.json` and name your `savagewind.exe`. Then `build.ps1`, then `link_check.py`.
