# The dropped bridge for Cemu

> **This version is dropped.** The mod is now made for the Switch game through Savage Wind Recomp:
> [`implementation/savagewind-bridge`](../savagewind-bridge/README.md). Nothing here gets fixes any more. The folder stays
> because the mod still uses some of its files: `native_geometry.h`, the development client (`client.py`, `setup_mod.py`,
> `mod_build.py` and what they import), `vendor/` and the [NOTICE](NOTICE) with the licences.

What it was: the bridge's DLL for Cemu (a Vulkan layer and the game's hooks in one), the Cemu graphic pack with the game's
patches, and the Python launcher.

| To do | Command (in this folder) |
|---|---|
| Build and install | `./build.ps1 -Install` |
| Build the Minecraft mod | `python -B setup_mod.py` once, then `python -B mod_build.py` |
| Play | `play.cmd` |
| Put Cemu's settings back after a crash | `python -B session.py restore` |

Before the first build, copy `local.example.json` to `local.json` and fill it in.

- [Building](../../docs/cemu/building.md)
- [Playing](../../docs/cemu/playing.md)
- [How it works](../../docs/cemu/how-it-works.md)
- [What each file does](../../docs/cemu/bridge-source.md)
- [Automatic test runs](../../docs/cemu/testing.md)

`lab/` (made by the build, not in Git) is the bridge's working folder. Credits and licences: [NOTICE](NOTICE).
