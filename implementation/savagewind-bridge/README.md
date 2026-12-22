# The bridge for Savage Wind Recomp

[Savage Wind Recomp](https://github.com/Revivedx/SavageWindRecomp) runs Breath of the Wild for Switch (1.9.0) as a
Windows program, made on the player's machine from their own copy. This folder joins it with Minecraft.

| To do | How |
|---|---|
| Build | `./build.ps1` (then `build/botwcraft_savagewind.dll`) |
| Play | double-click `Play BotwCraft.bat` |
| Make a release | `python -B release/make_release.py <folder outside the project>` |

- [Building](../../docs/building.md)
- [Playing](../../docs/playing.md)
- [How it works](../../docs/how-it-works.md)
- [What each file does](../../docs/bridge-source.md)
- [Testing](../../docs/testing.md)

`build/`, `play/` (the player's saves of the mod, backups and logs), `lab/` (the same for tests) and `local.json` (paths
of this machine; `local.example.json` shows it) are not in Git.
