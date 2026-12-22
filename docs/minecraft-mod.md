# The Minecraft mod

`implementation/botwcraft-fabric` is a copy of [SkyCraft](https://github.com/chasmlol/SkyCraft) by chasmlol (MIT),
revision `bfcaf178524b92c2cdeb88e4ce0f13ef9ded6f32`, adapted for BOTW where the game needed it. It is a Fabric mod
for Minecraft: Java Edition 26.3 (Java 25, Fabric Loader 0.19.5, Fabric API).

Here the mod is called **BotwCraft**: its id in Minecraft is `botwcraft`, its packages are `dev.botwcraft`, and
what SkyCraft names `Sky…` or `Skyrim…` is named `Botw…` (`SkyLink` is `BotwLink`, `SkyrimActorEntity` is
`BotwActorEntity`, and so on). The rename was done by rule over the whole mod, so a few comments that were written
about Skyrim now say BOTW where they describe something only Skyrim has (form ids, skills). To compare a file with
SkyCraft's, undo those name rules first.

```
implementation/botwcraft-fabric
  protocol/botwcraft_protocol.h   the shared memory's layout, used by the mod (as Proto.java) and by the bridge's DLL
  fabric/                        the Gradle project of the mod
    src/main/java/dev/botwcraft/          both sides: the link, collision, combat, runes, mixins of the server
    src/client/java/dev/botwcraft/client/ the client: exporters, input, the per-frame glue, mixins of the client
    src/main/resources/                  fabric.mod.json, the mixin lists, the rune items' models and pictures
  retained/                      the Gradle build made by setup_mod.py (not in Git)
```

## What the mod does

It makes a normal Minecraft client into the player's half of the bridge.

| Part | Classes | What |
|---|---|---|
| The link | `link/BotwLink`, `link/Proto` | Opens the shared memory when the other game appears, reads and writes its parts, notices when the other game is gone. `Proto` is the layout of `botwcraft_protocol.h` in Java. |
| The frame | `client/BotwClient`, `client/BotwCraftClient` | The per-frame glue on the render thread: publish the player's state, take the other game's state, drive the exporters. |
| The world | `client/MirrorWorld` | Opens (or makes) an empty "mirror" world by itself. The player stands in it; the other game's land comes in as collision only. |
| Input | `client/InputBridge` | Takes keyboard and mouse events from the input ring and feeds them to Minecraft, so Minecraft is played while its window is hidden. |
| Collision | `world/BotwCollision`, `world/TriCollider`, `world/BotwTri`, `world/BotwRay`, `world/BotwEdge`, `world/BotwClip`, `client/BotwCollider` | The other game's triangles and filled blocks as solid ground for Minecraft's player, entities and rays. |
| Water | `world/BotwWater` | The other game's water as Minecraft's water. |
| Drawing out | `client/render/WorldExporter`, `AvatarExporter`, `BotwAtlas`, `BlockLightColors`, `client/FrameExporter` | What Minecraft would draw (block sections, the player's model and hand, the textures, the HUD's pixels), written to the render ring and the overlay slots instead of the screen. |
| Combat | `combat/BotwCombat`, `combat/BotwActorEntity`, `client/ProxySync`, `client/BotwSwing` | The other game's creatures as unseen stand-in entities at their exact places: Minecraft's weapons hit them, and their hits come back as Minecraft damage. |
| Runes | `rune/BotwRunes` | BOTW only: the rune items. The rune in the main hand is told to the game every frame. |
| Saves | `save/BotwSaves` | BOTW only: what the player carries is written to a file with each save of the game's and put back when the game loads that save. |
| Link's inventory | `item/BotwItemSync`, `item/BotwMatches`, `item/BotwItems`, `item/BotwArmor`, `item/BotwPouchMenu`, `client/BotwPouch`, `client/BotwPouchScreens` | BOTW only: one item, two views. The game's list of what Link carries comes over (`PouchTable`); a thing with a Minecraft match is that Minecraft item, the rest one `botw_item` named by the game. Changes on either side reach the other through the game's own functions; what the game gains waits in the pouch. The pouch screen (a button in the inventory) shows the pouch in the game's sections: click or shift-click takes, shift-click on an inventory stack puts it back. `botw_item` shows the game's own icon when the launcher's icon pack is on. Weapons, bows and shields are each their own stack with the game's durability (`item/BotwItemInfo`, from the launcher's `item_info.py`); a weapon in the main hand is Link's equipped one (`item/BotwWeapons`): the game wears it, hits BOTW enemies with its own damage, and the durability is one number for both games; on Minecraft's mobs it hits for 2 + attack/6. The helmet, chestplate and leggings slots are BOTW's head, body and legs (`item/BotwArmor`): what Steve wears there Link wears, so the game's own defence counts (no Minecraft armour points; boots stay Minecraft's). Minecraft's helmets, chestplates and leggings become the game's armour as they reach the player: leather, chainmail, copper and gold the Hylian set, iron the Soldier's, diamond the Soldier's with one star, netherite the Ancient with one star (more stars from the Great Fairies, as in the game); swords too (`item/BotwCrafted`: wooden the Tree Branch, stone, copper and gold the Traveler's Sword, iron the Soldier's Broadsword, diamond the Knight's Broadsword), and the bow and shield (the Traveler's Bow, the Wooden Shield; the crossbow stays Minecraft's). The game's bows are `botw_bow` (`item/BotwBowItem`: Minecraft's bow, its arrows a little stronger the stronger the game's bow); its shields block as Minecraft's shield does (a point of durability a block). The bow and shield in Steve's hands are Link's (`item/BotwGear`, the pouch request `kPouchGear`: the game makes them on Link), with one durability for both games; a raised BOTW shield is told to the bridge (`kMcGuard`), which holds the game's ZL so Link guards by the game's own rules; a left click while it is up is the game's A, the parry (`client/ShieldParry`, `kMcParry`). A hit the game still lets through a shield up for 0.3 s is not blocked again by Minecraft; in the raise's first moments Minecraft's shield blocks. In the inventory they show the game's icon, in the hand Minecraft's bow and shield. No hunger with BOTW (`item/BotwFood`): the food bar stays full and hidden, nothing heals by itself, food can always be eaten and heals the game's amount (Minecraft's own food its nutrition in half hearts). Dishes (meals, elixirs) are each their own stack with the game's numbers (`botw_dish`): eaten by Steve they heal that amount, give Link the effect through the bridge and Steve its Minecraft match (Strength, Resistance, Speed, Fire Resistance, absorption). A BOTW cooking pot, right-clicked, opens a screen of five places (`item/BotwPotMenu`, Minecraft's hopper screen with a Cook button): the game's own cooking makes the dish from one thing a place and it goes to the inventory. The game's arrows on Minecraft's bow (`item/BotwArrows`, `client/ArrowHud`, `client/ArrowWheel`): holding the mouse wheel's button for 0.3 s opens a wheel of the kinds the player carries (normal, fire, ice, shock, bomb, ancient); the mouse points at one (the look stays: the bridge sends the moves as such while `kMcPointer` is told) and letting go picks it; while the bow is drawn the mouse wheel steps through them too; an icon right of the hotbar shows the kind and count. Where they land in Minecraft they burn, freeze, stun (a mob drops what it holds), explode (no blocks broken) or strike hard, and the game's count goes down; a Flame bow's arrows light fire too. On the game's own world and creatures the game makes the effect itself (the bridge makes the actors its rods and bombs make there: a burst of fire, frost, a shock, a blast). `/pouch` for tests (`/pouch pot` opens the pot screen anywhere, `/pouch arrow N` picks the arrow kind). |
| Names of the game's creatures | `combat/BotwNames` | BOTW only: a creature's stand-in carries the game's English name (from `-Dbotwcraft.actorNames`), so Minecraft's death message names who killed the player. |
| Climbing and stamina | `world/BotwClimb`, `client/BotwClimbClient`, `client/StaminaHud`, `mixin/LivingEntityClimbMixin` | BOTW only: the player climbs the game's walls by Minecraft's ladder rules; going up costs the game's stamina, which a row of the HUD shows. |
| Walking with Link | `client/BotwClient` (`McState.pushX/Z`), `client/mixin/EntityCollideMixin`, `client/mixin/LocalPlayerSprintMixin` | BOTW only: what collision took from the player's step goes to the bridge as a push; no sprint while the game's stamina is used up (sprinting is the game's dash). |
| Digging | `world/BotwDig`, `world/BotwDigBlast`, `client/BotwDigClient`, `client/render/DigWalls` | SkyCraft's digging into the other game's ground. Not used for BOTW yet. |
| Multiplayer | `net/BotwNet` | SkyCraft's multiplayer. Not tried with BOTW. |

The mixins (`mixin/`, `client/mixin/`) are the places where Minecraft's own code is changed: block collisions,
swimming and climbing, projectiles, the window (hidden), the frame limiter, the world-opening flow.

## What was changed for BOTW

- The mod's name, id, packages and class names (see above). The shared memory has its own name
  (`Local\BotwCraft_v1`), so this bridge and SkyCraft never meet.
- The collider: BOTW's ground has other slopes and edges than Skyrim's; the walkable slope is a setting
  (`-Dbotwcraft.walkableDegrees`).
- The rune items (`rune/BotwRunes`, the five item models and pictures) and what the mod tells the game about the held
  rune.
- Hearts tied to Link's hearts (the game's yellow hearts and stamina effects of dishes stay the game's own when Steve eats).
- What the player carries goes with the game's saves (`save/BotwSaves`).
- Link's inventory and Minecraft's are one (`item/`): the game's things are Minecraft items, counted once in both games.
- Climbing the game's walls after a jump, at Minecraft's ladder speed unless set (`-Dbotwcraft.climbSpeed`), and the game's stamina in the HUD.
- The game's names, numbers and icons, read from the player's own copy (`item/BotwGameFiles` with Savage Wind; the Cemu
  launcher's files with Cemu).
- Small changes for scenes of the game's (the player's model is exported while the game's camera is shown).

Each change says in a comment why it was made. `git log` on this folder has the rest.

## How it is started

**For players** it is a normal Fabric mod: its jar and Fabric API lie in the `mods` folder of an installation of the
Minecraft Launcher, and it finds the running game by itself ([playing](playing.md)).

**For work on it** `client.py` starts the Fabric **development client** from the Gradle build, with

- `-Dbotwcraft.link=Local\BotwCraft_v1`: the shared memory's name,
- `-Dbotwcraft.startHidden=true`: no window,
- `-Dbotwcraft.quitWithBotw=true`: save and quit when the other game is gone,
- an offline player name, and `lab/minecraft` as the game folder (not your own `.minecraft`).

Minecraft itself is downloaded by Gradle from Mojang's servers when the mod is built. It is not in this repository.

## Changing the mod

Edit the Java sources, then:

```powershell
python -B mod_build.py
```

and start a session. `mod_build.py` compiles only what changed and runs the collider's offline check
(`TriColliderCheck`). The unit tests of the Gradle project (`./gradlew test`) cover the collider and the rays.

## Licence

SkyCraft is MIT (`implementation/botwcraft-fabric/LICENSE`). `THIRD-PARTY-NOTICES.md` is SkyCraft's own list.
