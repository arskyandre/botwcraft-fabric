# BotwCraft: Breath of the Wild as Minecraft's Steve

Play *The Legend of Zelda: Breath of the Wild* with Minecraft's player, blocks and items.

Two real games run at the same time. A Minecraft: Java Edition client, hidden, owns the player: movement, the camera,
the inventory, placing and breaking blocks. Breath of the Wild, running as a Windows program made by
[Savage Wind Recomp](https://github.com/Revivedx/SavageWindRecomp), supplies the world, its creatures, its story and
its picture. The bridge joins the two every frame, in both directions.

This is a work in progress. It was played mostly on the Great Plateau; the rest of the game is hardly tested.

> **The mod is now made for the Switch version of the game, through Savage Wind Recomp. The version for the Wii U game in
> Cemu is dropped:** it gets no more work, fixes or releases. Versions up to 0.1.2 were for Cemu; from 0.2.0 on you need
> Savage Wind Recomp.

**No game files are in this repository.** You need your own copies of the games.

## What works today

- First person in BOTW's world with Minecraft's movement: walking, jumping, sneaking, sprinting, swimming, climbing
  the game's walls, and the paraglider.
- BOTW's ground, walls, lifts and loose things are solid for Steve, and Steve's blocks are solid for BOTW's creatures.
- Minecraft's blocks, hand, items and creatures are drawn inside BOTW's own frame, so the game lights, shadows and fogs
  them like its own scenery. 60 frames a second.
- Fights both ways, with the game's own reactions: weapons and their durability, bows with the game's arrows, shields
  and the parry.
- One life: Steve's hearts and stamina are Link's. When Steve dies, the game shows its own Game Over.
- One inventory: Link's weapons, clothes, food and materials are items for Steve. Cooking at a burning pot plays the
  game's own cooking scene.
- The runes (Magnesis, Stasis, Cryonis, the two bombs) are Minecraft items.
- Scenes of the game play with BOTW's camera and Steve moving as Link does.
- The game's lakes and pools are water to swim in, and Minecraft's own tools fell its trees and break its ore.
- What Steve carries goes with the game's saves. The player's own saves are never written.

## What you need

- Windows 10 or 11, 64-bit, 16 GB of memory, a graphics card with Vulkan 1.3.
- **Savage Wind Recomp**, set up with your own copy of Breath of the Wild for Switch, **version 1.9.0**. Made and tested
  with Savage Wind 0.6.0-alpha.6.
- **Minecraft: Java Edition 26.3** with Fabric and Fabric API.

## Getting started

- To play from a release: `HOW TO INSTALL.txt` in the zip has every step
  ([the same text here](implementation/savagewind-bridge/release/HOW%20TO%20INSTALL.txt)).
- To build it yourself: [building](docs/building.md).
- How things behave in play, and the keys: [playing](docs/playing.md).

## How it is made

- [How it works](docs/how-it-works.md): the processes, what crosses between them each frame, and who owns what.
- [The bridge's source](docs/bridge-source.md): what each file of the native side does.
- [The Minecraft mod](docs/minecraft-mod.md): the Fabric mod and the shared-memory protocol.
- [Testing](docs/testing.md): for people changing the code.
- [Contributing](CONTRIBUTING.md): the project's rules.

```
implementation/savagewind-bridge   the native side: the library Savage Wind loads, and the launcher
implementation/botwcraft-fabric    the Minecraft side: a Fabric mod, and the protocol both sides share
implementation/botw-live-bridge    the dropped bridge for Cemu; it stays because the mod is still built with some of
                                   its files (shared geometry, the development client, licences)
docs                               how it works, how to build, how to play
```

## Credits

- The Minecraft side is an adapted copy of **[SkyCraft](https://github.com/chasmlol/SkyCraft)** by chasmlol (MIT),
  which does the same for Skyrim. Its mod, its protocol and its ideas are the basis of this project.
- **[Savage Wind Recomp](https://github.com/Revivedx/SavageWindRecomp)** (MIT) runs the game, and is built on LAS Recomp.
- Much of what is known here about the game's code was learnt from the **Breath of the Wild decompilation** project,
  from **BetterVR** by Crementif (MIT) and from **WiiXLaunch-BotW**.

See [NOTICE](implementation/botw-live-bridge/NOTICE) and the licence files beside it.

## Licence

This project is under the [MIT licence](LICENSE). The Minecraft mod is SkyCraft's work, changed; SkyCraft's own MIT
licence and copyright notice are kept in [implementation/botwcraft-fabric/LICENSE](implementation/botwcraft-fabric/LICENSE).
The licences of the other projects whose work is used are beside the [NOTICE](implementation/botw-live-bridge/NOTICE).

The licence covers this project's code and documents only. It gives no right to the game, to Savage Wind or to Minecraft.

This project is not affiliated with Nintendo, Mojang or Microsoft. *The Legend of Zelda* and *Minecraft* are
trademarks of their owners.
