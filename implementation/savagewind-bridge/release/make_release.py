"""Makes the release for players: BotwCraft-<version>.zip (docs/building.md, "A release").

  python -B release/make_release.py <output folder>

Takes what the builds made (build.ps1: the bridge's library; Gradle: the mod's jar), the launcher, the instructions and
the licences, and a private copy of the Python that runs this script (its standard library only, PSF licence), so that
a player needs no Python of their own. Nothing of the game, of Savage Wind or of Minecraft goes in. The output folder
must be outside the project.
"""
import pathlib, re, shutil, subprocess, sys, zipfile

HERE = pathlib.Path(__file__).resolve().parent
BRIDGE = HERE.parent
PROJECT = BRIDGE.parents[1]
MOD = PROJECT / 'implementation/botwcraft-fabric'
OLDER = PROJECT / 'implementation/botw-live-bridge'   # the Cemu bridge: some licences are kept there
# Parts of Python's standard library the launcher never uses.
UNUSED = ('test', 'idlelib', 'tkinter', 'turtledemo', 'ensurepip', 'site-packages', 'lib2to3', 'venv', 'pydoc_data',
          '__pycache__', 'unittest', 'sqlite3', 'dbm', 'curses', 'distutils')
UNUSED_DLLS = ('_tkinter', 'tcl', 'tk', '_sqlite3', 'sqlite3', '_test', 'xxlimited', '_ctypes_test')


def version():
    return re.search(r'^version=(\S+)', (MOD / 'fabric/gradle.properties').read_text(encoding='utf-8'), re.M).group(1)


def windows_lines(source, target, **fill):
    text = source.read_text(encoding='utf-8')
    for key, value in fill.items(): text = text.replace('{' + key + '}', value)
    target.write_bytes(text.replace('\r\n', '\n').replace('\n', '\r\n').encode('utf-8'))


def python_runtime(target):
    """The running Python, its standard library and extension modules only, with a ._pth file that keeps it to itself
    and the launcher's folder (no user site, no environment variables)."""
    home = pathlib.Path(sys.base_prefix); number = f'{sys.version_info.major}{sys.version_info.minor}'
    target.mkdir(parents=True)
    for name in ('python.exe', 'python3.dll', f'python{number}.dll', 'vcruntime140.dll', 'vcruntime140_1.dll', 'LICENSE.txt'):
        if (home / name).exists(): shutil.copy2(home / name, target / name)
    shutil.copytree(home / 'DLLs', target / 'DLLs', ignore=lambda folder, names: [n for n in names if n.lower().startswith(UNUSED_DLLS) or n.endswith('.ico')])
    shutil.copytree(home / 'Lib', target / 'Lib', ignore=lambda folder, names: [n for n in names if n in UNUSED or n.endswith('.pyc')])
    (target / f'python{number}._pth').write_text('Lib\nDLLs\n..\n', encoding='utf-8')


def main():
    if len(sys.argv) != 2: raise SystemExit(__doc__)
    out = pathlib.Path(sys.argv[1]).resolve()
    if out == PROJECT or PROJECT in out.parents: raise SystemExit('The output folder must be outside the project')
    v = version(); dll = BRIDGE / 'build/botwcraft_savagewind.dll'; jar = MOD / f'fabric/build/libs/botwcraft-{v}.jar'
    for needed in (dll, jar):
        if not needed.exists(): raise SystemExit(f'Missing {needed.name}: build first (docs/building.md)')
    for made, sources in ((dll, [*BRIDGE.glob('*.h'), *BRIDGE.glob('*.cpp'), *BRIDGE.glob('shaders/*')]), (jar, [f for f in (MOD / 'fabric/src').rglob('*') if f.is_file()])):
        newer = [f.name for f in sources if f.stat().st_mtime > made.stat().st_mtime]
        if newer: raise SystemExit(f'{made.name} is older than {", ".join(newer[:4])}: build it again')
    # The library must not need MinGW's own DLLs, which a player does not have (-static links them in).
    needs = re.findall(r'DLL Name: (\S+)', subprocess.run(['objdump', '-p', str(dll)], capture_output=True, text=True, check=True).stdout)
    if any(n.startswith(('libwinpthread', 'libstdc++', 'libgcc')) for n in needs): raise SystemExit(f'The library needs MinGW DLLs: {needs}')
    name = f'BotwCraft-{v}'; root = out / name; archive = out / f'{name}.zip'
    if root.exists() or archive.exists(): raise SystemExit(f'{name} is already there: choose another output folder')
    bridge = root / 'bridge'; (bridge / 'build').mkdir(parents=True); (root / 'Minecraft mod').mkdir(); licenses = root / 'licenses'; licenses.mkdir()
    shutil.copy2(dll, bridge / 'build'); shutil.copy2(jar, root / 'Minecraft mod')
    for script in ('start.py', 'session.py'): shutil.copy2(BRIDGE / script, bridge)
    python_runtime(bridge / 'python')
    windows_lines(HERE / 'HOW TO INSTALL.txt', root / 'HOW TO INSTALL.txt', version=v, python='.'.join(map(str, sys.version_info[:3])))
    windows_lines(BRIDGE / 'Play BotwCraft.bat', root / 'Play BotwCraft.bat')
    shutil.copy2(PROJECT / 'LICENSE', licenses / 'LICENSE-BotwCraft.txt'); shutil.copy2(OLDER / 'NOTICE', licenses / 'NOTICE.txt')
    for file in OLDER.glob('LICENSE-*'): shutil.copy2(file, licenses / (file.name + '.txt'))
    shutil.copy2(MOD / 'LICENSE', licenses / 'LICENSE-Minecraft-mod-SkyCraft.txt'); shutil.copy2(MOD / 'THIRD-PARTY-NOTICES.md', licenses / 'THIRD-PARTY-NOTICES-Minecraft-mod.md')
    shutil.copy2(bridge / 'python/LICENSE.txt', licenses / 'LICENSE-Python.txt')
    # No path of the machine it was made on goes to the players.
    own = [p.encode() for p in {str(pathlib.Path.home()), pathlib.Path.home().as_posix(), str(PROJECT), PROJECT.as_posix()}]
    for file in (f for f in root.rglob('*') if f.is_file() and 'python' not in f.relative_to(root).parts):
        if any(p.lower() in file.read_bytes().lower() for p in own): raise SystemExit(f'{file.name} names a folder of this machine')
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for file in sorted(root.rglob('*')):
            if file.is_file(): z.write(file, file.relative_to(out))
    print(f'{archive.name}: {archive.stat().st_size / 1e6:.1f} MB, {sum(1 for f in root.rglob("*") if f.is_file())} files')


if __name__ == '__main__': main()
