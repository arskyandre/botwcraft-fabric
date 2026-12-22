# Playing

How things behave when you play. To install the mod, follow `HOW TO INSTALL.txt` of a release, or
[build it](building.md).

## Start and end

Double-click `Play BotwCraft.bat`. It

1. copies your Breath of the Wild saves for the mod (the first time only) and makes a backup of the mod's own saves
   (every other time),
2. starts Savage Wind with the bridge,
3. opens the Minecraft Launcher, where you press Play on the installation with the mod (or starts the Minecraft that
   `local.json` names).

Choose Continue or New Game in the game. When the save has loaded, you are Steve, where Link stood. Close the game to
end; Minecraft then saves and closes by itself.

## Controls

You play with **mouse and keyboard, as in Minecraft** (Minecraft's own key settings): walk, jump, sneak, sprint, the
hotbar, the inventory, attack and use.

| Key | What |
|---|---|
| G | the game's A button (talk, pick up, open, confirm) |
| Backspace | the game's B button (back, cancel) |
| F7 | the game's menu, open and closed |
| M | the game's map |
| H | whistle |
| Arrow keys | the game's D-pad |
| F8 | hands control to the game (you are Link, with Savage Wind's own keys or a controller) and back to Minecraft |
| Mouse wheel button, held | the arrow wheel: point at a kind of arrow, let go to pick it (a short click is Minecraft's pick block) |
| Right mouse button with a BOTW shield | guard; a left click while it is up is the game's parry |

While a menu, a talk or a scene of the game is up, the mouse and the keyboard are Savage Wind's, with the keys set
there; G, Backspace and F7 keep working too.

## Moving

- **Walking** makes the game's noise, so its creatures hear Steve. **Sneaking** is the game's crouch: almost no noise.
- **Sprinting** is the game's dash and costs Link's stamina.
- **Climbing**: jump into a wall and keep the forward key held. Let go and Steve slides down; sneak to hold on; step back
  to drop off. Going up costs stamina by the height: a full wheel lasts 25 blocks. Walls the game does not let Link climb
  (the stone inside shrines) are not climbed.
- **Falling** hurts from the height where it hurts Link, about 15 blocks, not from Minecraft's 3.
- **The paraglider**: jump again in the air, once the game has given it to Link.
- Steve pushes what he walks into: a round boulder rolls.
- **Swimming** is Minecraft's, in the game's lakes, rivers and pools: jump to go up, sneak to go down, and mind the air.
- Without stamina there is no sprint and no climbing until it is full again. It fills up on the ground.

## Hearts and dying

Steve's hearts are Link's, the yellow ones too. Only Steve is hurt: a blow in the game goes to Minecraft, where
the game's armour and Minecraft's shield count.

When Steve's hearts run out, Link dies in the game, in the way that fits (a blow, fire, a shot, a fall). A fairy or
Mipha's Grace brings both back on the spot. Otherwise the game shows its own Game Over; **Continue** (G) loads the last
save, and what Steve carries goes back to that save too.

## Fighting

- Aim with the crosshair and strike as in Minecraft, with Minecraft's wait between blows. The weapon in Steve's hand is
  the one Link holds: the game's own damage and durability count, and its creatures react by the game's rules.
- Weapons also fell trees and break pots, crates and ore, as Link's do. Minecraft's own tools do too: an axe fells a tree, a
  pickaxe breaks ore.
- The game's fire is Minecraft's fire: fire resistance and fire protection count.
- Arrows are the game's where they land: fire, ice, shock, bomb and ancient arrows do there what they do for Link.
- A stone Talus is hurt only at its ore, as in the game.
- Minecraft's creatures come at night, and blows and arrows work on them as in Minecraft. A witch's potion takes half of
  Steve's full health at most, so one alone does not kill him while he has few hearts.

## Things

- What Link carries is in the **BOTW Pouch** (the button above Minecraft's inventory). What the game gives you waits there
  until you take it out. Shift-click a stack in the inventory to put it back.
- Food heals by the game's amount. There is no hunger. Dishes give their effects to Link and, where Minecraft has one like
  it, to Steve.
- **Cooking**: right-click a cooking pot, put up to five things in and click Cook. At a burning pot the game plays its own
  cooking scene. Flint and steel or a fire arrow lights a pot that is out; an unlit pot cooks without the scene.
- **Clothes**: helmet, chestplate and leggings are Link's head, body and legs. Minecraft's armour becomes the game's.
- **Runes** are items, given when the game has given them to Link. Hold one: the right mouse button is A, the left is B, the
  wheel moves what Magnesis holds nearer or farther. For the bombs the right button brings one out and then sets it off,
  the left throws it.

## Blocks

Blocks are solid for the game's creatures and things too. They stay where they are whichever save is loaded: only
what Steve carries goes with the game's saves.

The time of day is one for both games. `/time set` in Minecraft changes it in Breath of the Wild.

## Your saves

- The mod plays on its own copy, in `play/save` beside the launcher. Your saves and settings in Savage Wind's folder are
  read and never written.
- Before every start that copy is backed up to `play/backups/<date_time>`. To go back, close the game and copy a backup's
  content over `play/save`.
- With each save of the game's, by itself or from its menu, what Steve carries is kept: inventory, clothes, ender chest,
  experience. Loading that save brings it back. Before anything is put back, what Steve had is written to
  `before-load-<time>.dat` in Minecraft's world folder (`saves/BotwCraft/botwcraft-saves`), so a load never loses things for
  good.

## Settings

- The picture, the frame rate and the sound: set them in Savage Wind by itself. The mod reads the same settings at each
  start.
- `local.json` beside the launcher: `"savagewind"` (where `savagewind.exe` is), `"settings"` (lines of `savagewind.ini` that
  differ while the mod runs, for example `{"fullscreen_mode": "borderless"}`), `"minecraft"` (a command that starts
  Minecraft, as a list).
- Tested at 1920x1080, mostly with a limit of 60 frames a second. Without a limit, one spot on the Great Plateau ran at
  about 147 frames a second, against 157 for the game by itself (RTX 2060). Long play above 60 is hardly tried.

## What does not work yet

- Mostly the Great Plateau was played. Elsewhere, expect things nobody has seen yet.
- The Stalnox, the guardians and the bosses were not tried.
- Playing Steve with a controller: a controller works while you are Link (F8), not for Steve.
- Multiplayer (SkyCraft has it) was not tried.
- The bridge is made for one version of the game (1.9.0) and tested with one version of Savage Wind. With another, the
  game may run without Minecraft; the launcher says what is missing.

## If something goes wrong

| What you see | What to do |
|---|---|
| The launcher's window says what is missing | do what it says |
| The game runs, but no hand and no hotbar of Minecraft's | is Minecraft started, with the mod and Fabric API? Has the save loaded? Press F8 once |
| You are Link | F8 |
| Another `savagewind.exe` should be used | move `local.json` away and start again |

Logs for a report: `play/bridge.log`, `savagewind.log` beside `savagewind.exe`, and `logs/latest.log` of Minecraft's folder.
