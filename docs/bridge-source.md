# The bridge's source

`implementation/savagewind-bridge` is one library, `botwcraft_savagewind.dll`: `probe.cpp` includes every header below.
The comment at the top of each file tells how its part works and what was found out about the game; this page is the map.

## The way in

| File | What |
|---|---|
| `probe.cpp` | The library's start: loads the player's own `swgame.dll`, passes its tables on, puts the bridge's functions in place, writes the log. |
| `gamelib.h` | The layout of what Savage Wind hands over (its `runtime/gamelib.h` and `runtime/cpu.h`), only the parts that are read. |
| `calls.h` | Calls functions of the game, in the one moment of a frame when the game allows it. |
| `patch.h` | A jump at the start of a function of `savagewind.exe`, only when the bytes there are the known ones. |
| `link.h` | The shared memory with Minecraft: its thread, the state both ways, input and events. |
| `game.h` | What is read of the game once a frame: Link, the camera, the clock, the state of the game. |

## Steve and Link

| File | What |
|---|---|
| `control.h` | Who leads. Steve's keyboard and mouse; Link's body, stick, buttons and the camera while Steve leads. |
| `tick_clock.h` | Minecraft's 20 steps a second on the game's clock. |
| `hearts.h` | One life for two: hearts, stamina, hurts and what they came from, effects, death. |
| `pouch.h` | The game's pouch for Minecraft and Minecraft's requests to it; what Link holds and wears; borrowed tools; cooking. |
| `runes.h` | The runes and the paraglider from Minecraft's items. |
| `prompt.h` | What A would do here, also for things Link's camera does not see. |
| `demo.h` | Scenes and talks of the game with Steve in Link's place. |
| `saves.h` | Tells Minecraft when a save was written or loaded. |
| `hud.h` | Leaves out the game's screens that Minecraft's HUD replaces. |
| `sounds.h` | Sounds of the game that do not fit Steve. |

## The two worlds

| File | What |
|---|---|
| `physics.h` | The game's two physics worlds and where they are stepped. |
| `shapes.h`, `hull.h` | Havok's shapes to triangles. |
| `ground.h` | The game's solid world to Minecraft: regions for what is fixed, a message a frame for what moves. |
| `water.h` | The game's water to Minecraft: how high it stands over each column of blocks around Steve. |
| `walls.h` | Minecraft's solid blocks as bodies of the game's physics. |
| `actors.h` | The game's creatures as stand-ins in Minecraft, and Minecraft's blows on them. |
| `swing.h` | A click on the game's trees, pots, crates and rocks: the weapon in Link's hand strikes there. |
| `arrows.h` | An arrow that ends on something of the game's becomes one of the game's own arrows. |

## The picture

| File | What |
|---|---|
| `frame.h` | Which passes the game's frame has, and where the drawing is told the camera. |
| `scene.h` | What Minecraft draws, as buffers and textures on the graphics card. |
| `things.h` | Shapes made here for arrows, dropped items, cracks and outlines. |
| `draw.h`, `shaders/` | Drawing all that into the game's G-buffer, its shadow layers, its HDR picture and the window. |

## Shared with other folders

| File | What |
|---|---|
| `../botwcraft-fabric/protocol/botwcraft_protocol.h` | The layout of the shared memory, the same for the mod and both bridges. |
| `../botw-live-bridge/native_geometry.h` | Triangle and box tests, filling of blocks. |
| `../botw-live-bridge/vendor/` | The Vulkan headers (fetched, not in Git). |

## Scripts

| File | What |
|---|---|
| `build.ps1`, `build.sh` | Build the shaders and the library ([building](building.md)). |
| `start.py`, `Play BotwCraft.bat` | The start for playing: saves, backups, both games. |
| `session.py` | Starts Savage Wind with the bridge on a save folder and settings of its own, and talks to its debug port. |
| `*_check.py`, `rate_check.py`, `survey.py`, `peek.py` | Tests and measuring ([testing](testing.md)). |
| `havok_layout.py` | Prints the layout of Havok's classes, from the descriptions the game's program carries. |
| `release/make_release.py` | Makes the package for players. |
