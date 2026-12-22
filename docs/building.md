# Building

Everything is built on Windows 10 or 11, 64-bit. Nothing of the game is needed to build; the game is needed to play.

## What to install

| What | Used for | Notes |
|---|---|---|
| Git | getting the sources | |
| Python 3.13 | the launcher and the build scripts | `pip install pillow numpy` for the test scripts only |
| MinGW-w64 `g++` with C++23 | the bridge's library | a recent MSYS2 or WinLibs build (GCC 13 or newer) |
| `glslangValidator` | the bridge's shaders | in the Vulkan SDK, or MSYS2's `glslang` package |
| JDK 25 | the Minecraft mod | for example Eclipse Temurin 25 |

## 1. Get the sources

```powershell
git clone <this repository> botwcraft
cd botwcraft
git clone https://github.com/KhronosGroup/Vulkan-Headers implementation/botw-live-bridge/vendor/Vulkan-Headers
git -C implementation/botw-live-bridge/vendor/Vulkan-Headers checkout 9a0f3099c8a9607a7c0f3127d8abfdc19a93e8c5
```

The Vulkan headers are only used to compile.

## 2. Build the bridge

In `implementation/savagewind-bridge`:

```powershell
./build.ps1
```

`-Gxx` and `-Glslang` name the two tools when they are not on the PATH. This compiles the shaders into
`build/shaders.h` and the library `build/botwcraft_savagewind.dll`. The game must be closed. (`build.sh` does the same
from MSYS2's or Git's shell.)

## 3. Build the Minecraft mod

In `implementation/botwcraft-fabric/fabric`, with `JAVA_HOME` naming the JDK 25:

```powershell
./gradlew build
```

The first time, Gradle downloads Minecraft 26.3, Fabric and the mod's libraries (about 1.2 GB, some minutes). The mod is
then `build/libs/botwcraft-<version>.jar`. Put it, with Fabric API, into the `mods` folder of a Fabric installation of
Minecraft 26.3, as `HOW TO INSTALL.txt` describes in its Step 3.

## 4. Play

Double-click `implementation/savagewind-bridge/Play BotwCraft.bat`. See [playing](playing.md).

## Working on the mod: the quick way

Gradle takes half a minute for each change, and the jar has to be copied. For work on the mod there is a development
client. It is in `implementation/botw-live-bridge`, the folder of the dropped Cemu version:

1. Copy `local.example.json` to `local.json` there and fill in `jdk`. The entries about Cemu and the Wii U game are of
   the dropped version: leave them out.
2. Once: `python -B setup_mod.py`. It copies the Gradle project to `implementation/botwcraft-fabric/retained` (not in
   Git), builds it and writes the start files of the development client.
3. After every change: `python -B mod_build.py`. It compiles what changed with `javac` (seconds) and runs the collider's
   offline check.
4. In `implementation/savagewind-bridge/local.json`, name that client as the Minecraft to start:

```json
{
  "savagewind": "C:/Games/Savage Wind/savagewind.exe",
  "settings": {"fullscreen_mode": "borderless"},
  "minecraft": ["python", "-B", "../botw-live-bridge/client.py", "start"]
}
```

`Play BotwCraft.bat` then starts both games by itself, with no launcher in between. If the mod's dependencies change
(`gradle.properties`, `build.gradle`), move `retained` away and run `setup_mod.py` again.

## A release

A release is one zip for players: the bridge's library, the launcher with a private copy of the Python that makes the
zip (standard library only), the mod's jar, `HOW TO INSTALL.txt` and the licences. Nothing of the game, of Savage Wind
or of Minecraft is in it.

1. Set the version in `implementation/botwcraft-fabric/fabric/gradle.properties`.
2. Build the bridge and the mod (2 and 3 above).
3. In `implementation/savagewind-bridge`:

```powershell
python -B release/make_release.py <a folder outside the project>
```

It refuses when a build is older than its sources, when the library needs a DLL that players do not have, and when a file
names a folder of your machine. Unpack the zip and start it once as a player would before giving it to anyone.
