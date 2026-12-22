# How it works

## The idea

Two real games run at the same time and each does what it is good at.

- **Minecraft** (a real Java Edition client with a Fabric mod) owns the player: its movement, its camera, its
  inventory, its blocks.
- **Breath of the Wild** (version 1.9.0 for Switch, as a Windows program by Savage Wind Recomp) owns the world: the land,
  the creatures, the story, the weather, the picture.
- **The bridge** joins them every frame, in both directions.

The Minecraft side is an adapted copy of [SkyCraft](https://github.com/chasmlol/SkyCraft), which does this for Skyrim.
SkyCraft's mod and its shared-memory protocol are kept (renamed BotwCraft here); the Skyrim plugin is replaced by a bridge
for BOTW.

## The processes

```
 ┌───────────────────── savagewind.exe ──────────────────────┐        ┌──────── java.exe ────────┐
 │  the runtime: window, input, sound, Vulkan                │        │  Minecraft 26.3 + Fabric │
 │     │ loads the library SAVAGEWIND_GAME_LIB names         │        │  the mod (botwcraft)     │
 │     ▼                                                     │        │                          │
 │  botwcraft_savagewind.dll: the bridge                     │ shared │  player, world, HUD      │
 │     │ loads the player's own swgame.dll (the game)        │ memory │                          │
 │     ├── between the game and the runtime: chosen calls    │◄──────►│  exports geometry, takes │
 │     ├── between the runtime and Vulkan: adds Minecraft    │        │  collision and input     │
 │     └── between the runtime and SDL: keyboard and mouse   │        │  (its window is hidden)  │
 └───────────────────────────────────────────────────────────┘        └──────────────────────────┘
                 ▲ started by the launcher (start.py, session.py)
```

You only ever see the game's window. Minecraft's own window is hidden; what Minecraft would draw is sent to the bridge and
drawn inside the game's picture.

## How the bridge gets in

Savage Wind turns the game's program into a Windows library on the player's machine (`extracted/swgame.dll`) and loads
it. An environment variable, `SAVAGEWIND_GAME_LIB`, can name another library. The bridge is that library: it loads the
player's own `swgame.dll` and passes its tables on to the runtime. **No file of Savage Wind or of the game is changed.**

The game's memory is the program's own memory, so the bridge reads it directly. It works at these places:

| Place | How | What for |
|---|---|---|
| calls from the game into the runtime (`rt_…`) | the function in the table is replaced, and calls the first one | once a frame, the physics step, the camera's look-at, Link's life and stamina, which of the game's screens are drawn |
| functions of the game | called through the runtime's own way (`calls.h`), in the one moment a frame the game allows it | the pouch, cooking, making arrows, walls and borrowed tools, asking for the water's height |
| Vulkan and SDL calls of `savagewind.exe` | its import table | drawing Minecraft; keyboard and mouse |
| a few functions of `savagewind.exe` | a jump at their start (`patch.h`), only when the bytes there are the known ones | the frame's passes |

A site that is not found is written down (`"missing"` in the log) and left alone. With another version of the game or
another ABI of the library the bridge does nothing and the game runs as itself.

## The shared memory

The bridge and the mod share one block of memory (a named Windows file mapping). Its layout is
`implementation/botwcraft-fabric/protocol/botwcraft_protocol.h`, used by both sides; SkyCraft's layout is kept. The parts:

| Part | Direction | What |
|---|---|---|
| `BotwState` | game → Minecraft | the game's side of the player: its place, the look, a teleport request, the hour of the day, a change of world |
| `McState` | Minecraft → game | the player: position, eye, look, speed, what it does, its health |
| input ring | game side → Minecraft | keyboard and mouse, and small messages (hearts, stamina, saves, effects) |
| collision ring | game → Minecraft | the game's collision around the player, as triangles and filled blocks |
| `WaterGrid` | game → Minecraft | the water's height around the player |
| `ActorTable` | game → Minecraft | the game's creatures and things near the player |
| event ring | Minecraft → game | what the player did: a swing, a hit, a used item |
| `WorldEntities` | Minecraft → game | Minecraft's entities |
| render ring | Minecraft → game | Minecraft's geometry: sections of blocks, the atlas, the player's model |
| overlay slots | Minecraft → game | the pixels of Minecraft's HUD |
| `PouchTable` | game → Minecraft | Link's inventory, the game's own list |
| pouch requests | Minecraft → game | add or take an item, cook, wear; the game's own functions do it |

Single values are guarded by a sequence number (a writer never blocks a reader); streams are single-writer rings. No
side ever waits on a lock of the other.

## A frame, step by step

1. **Input.** While Steve leads, keyboard and mouse events of the game's window go to the input ring instead of Savage
   Wind (`control.h`). The mod's `InputBridge` feeds them to Minecraft as if they were its own.
2. **Minecraft moves its player.** He collides with the game's world: a thread of the bridge reads the game's Havok shapes
   (`shapes.h`), cuts them into regions of 8x8x8 blocks, 64 blocks to each side of the player, and sends them; bodies that
   move are sent every frame (`ground.h`). The mod's `BotwCollision` and `TriCollider` make them solid.
3. **The game follows.** Minecraft's 20 steps a second are smoothed to the game's clock (`tick_clock.h`). Before the physics
   step Link's body gets the speed that brings it to Steve's place, so it keeps its weight and pushes things; too far
   behind, it is put there. The game's camera is written with Steve's eyes before anything reads it, so culling, weather
   and sound have the same view. Link is not drawn.
4. **Minecraft's world goes into the game's frame** (`scene.h`, `frame.h`, `draw.h`). Solid geometry goes into the game's
   G-buffer with its depth, so the game lights, shadows and fogs it as its own, and into its shadow layers; water and glass
   go into the HDR picture before the bloom; the hand, the HUD and the screens go on the window at full size.
5. **The game's world goes into Minecraft.** Creatures become unseen stand-ins that Minecraft can hit and be hit by
   (`actors.h`, the mod's `BotwCombat`); the height of lakes, rivers and pools becomes Minecraft's water (`water.h`); hearts, stamina and effects are carried both ways (`hearts.h`).
6. **Minecraft's blocks go into the game's physics.** Solid blocks near Steve are merged into boxes, and each gets a fixed
   body of the game's physics (`walls.h`).

### Places and sizes

One fixed rule ties the two spaces: a block is 1.3 of the game's metres, and a fixed point of Minecraft's world sits on a
fixed point of the game's. Steve is 1.8 blocks tall, a little taller than Link.

### Time

Nothing in the code assumes a frame rate. The game never waits for Minecraft: it takes the newest state there is.
Minecraft makes one frame for each frame of the game. Its picture of the hand, the HUD and the screens has to go from the
graphics card and back, so it is drawn at most 60 times a second (`-Dbotwcraft.draws`), and only the parts that changed
are sent back to the card.

## Who is in control

There are three modes (`control.h`): **off** (no save loaded, or Minecraft is not there), **follow** (the game leads: you
are Link, or a menu, a talk, a scene is up, and Minecraft's player goes where Link goes) and **lead** (Steve leads). The
bridge changes between them by itself: it gives the lead back whenever the game needs Link and takes it again when that is
over and Steve stands on firm ground. F8 switches by hand.

### Scenes of the game

In a scene the game moves Link and its own camera. The bridge shows that camera, reads Link's skeleton every frame and
draws Steve with his six parts following Link's bones, at Link's height (`demo.h`). Link himself stays hidden.

### Link walks

The game's left stick follows Steve's steps, so the game runs its own walk, run and crouch, with their noise for its
creatures. Sprinting is the game's dash and pays its own stamina. What stops Steve and can be moved is pushed: Link leans
into it and gets the stick.

### Fights

A blow of Minecraft's on a stand-in is given to the game's own damage manager of that creature, with the kind and strength
of the weapon Link holds (`actors.h`). On trees, pots, crates and ore the weapon's own hit area is made live for a moment
at the place under the crosshair (`swing.h`). When Steve holds a tool that is only Minecraft's, Link holds one of the game's
of that kind, made for him and in no pouch (`pouch.h`). An arrow that ends on something of the game's is flown the last bit by one of
the game's own arrows (`arrows.h`).

The other way, a loss of Link's life is refused while Steve leads and goes to Minecraft with the name of who did it, or
as fire (`hearts.h`). When Steve dies, Link gets a last blow of the matching kind, and the game does the rest: its death, a fairy,
its Game Over.

### The pouch

The game's list of what Link carries is the truth for both games (`pouch.h`). The mod shows it as items and asks for
changes; the game's own functions do them, in the game's thread. Cooking puts the materials into the pot of the game's and
starts its scene when the pot burns.

### Runes

Holding a rune item selects it in the game (`runes.h`). What Magnesis holds is where Steve looks: the bridge writes the
angle, the height and the distance that the game's action would work out from the camera stick.

### Saves

Two numbers of the game's saved data say when a save was written or loaded (`saves.h`). The mod keeps what Steve carries
in a file named by the save's time and puts it back on a load (`BotwSaves`).

### Names, numbers and icons

The mod reads the game's English names, the numbers of its weapons, food and armour, and the icons of its items from the
player's own copy, in Savage Wind's `extracted` folder, when it starts (`BotwGameFiles`). Nothing of it is in this
repository or in a release. The icons are written once as a resource pack in Minecraft's own folder.

## Safety rules inside the bridge

- The game's memory is read through functions that cannot crash on a bad address, and a structure is checked (its class,
  counts within limits) before it is trusted.
- Functions of the game are called only in the game's own thread, in the moment it allows.
- Reading shapes and preparing geometry is done by the bridge's own threads; the game never waits for them.
- Everything Minecraft sends is checked (finite numbers, sizes within limits) before it is used.
- When something is not as expected, control goes back to the game, which goes on as itself.

## Where to read on

- [The bridge's source, file by file](bridge-source.md)
- [The Minecraft mod](minecraft-mod.md)
- [Testing](testing.md)
- [The dropped Cemu version](cemu/how-it-works.md), for reference only

Comments in the code often cite "report NN" or "route-NNN". Those are the project's working notes and test runs. They are
not in this repository; the comment itself says what was found.
