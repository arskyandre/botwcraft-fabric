"""Makes the release zip: BOTWCraft-<version>.zip, for players (docs/cemu/building.md, "A release").

  python -B release/make_release.py <output folder>

Takes what the builds made (build.ps1: the DLL, its shaders and fixture; Gradle: the mod's jar), the scripts a
session needs, the instructions and the licences, and a private copy of the Python that runs this script (its
standard library only, PSF licence), so that a player needs no Python of their own. Nothing of the game, of Cemu or
of Minecraft goes in. The output folder must be outside the project.
"""
import pathlib, re, shutil, subprocess, sys, zipfile

HERE = pathlib.Path(__file__).resolve().parent
BRIDGE = HERE.parent
PROJECT = BRIDGE.parents[1]
MOD = PROJECT / 'implementation/botwcraft-fabric'
SCRIPTS = ('session.py', 'launch.py', 'identity.py', 'local.py', 'rig.py')
# Parts of Python's standard library a session never uses.
UNUSED = ('test', 'idlelib', 'tkinter', 'turtledemo', 'ensurepip', 'site-packages', 'lib2to3', 'venv', 'pydoc_data',
          '__pycache__', 'unittest', 'sqlite3', 'dbm', 'curses', 'distutils')
UNUSED_DLLS = ('_tkinter', 'tcl', 'tk', '_sqlite3', 'sqlite3', '_test', 'xxlimited', '_ctypes_test')


def version():
    text = (MOD / 'fabric/gradle.properties').read_text(encoding='utf-8')
    return re.search(r'^version=(\S+)', text, re.M).group(1)


def windows_lines(source, target, **fill):
    text = source.read_text(encoding='utf-8')
    for key, value in fill.items(): text = text.replace('{' + key + '}', value)
    target.write_bytes(text.replace('\r\n', '\n').replace('\n', '\r\n').encode('utf-8'))


def python_runtime(target):
    """The running Python, its standard library and extension modules only, with a ._pth file that keeps it to
    itself and the bridge's folder (no user site, no environment variables)."""
    home = pathlib.Path(sys.base_prefix)
    target.mkdir(parents=True)
    for name in ('python.exe', 'pythonw.exe', 'python3.dll', f'python{sys.version_info.major}{sys.version_info.minor}.dll',
                 'vcruntime140.dll', 'vcruntime140_1.dll', 'LICENSE.txt'):
        if (home / name).exists(): shutil.copy2(home / name, target / name)
    shutil.copytree(home / 'DLLs', target / 'DLLs',
                    ignore=lambda folder, names: [n for n in names if n.lower().startswith(UNUSED_DLLS) or n.endswith('.ico')])
    shutil.copytree(home / 'Lib', target / 'Lib', ignore=lambda folder, names: [n for n in names if n in UNUSED or n.endswith('.pyc')])
    (target / f'python{sys.version_info.major}{sys.version_info.minor}._pth').write_text('Lib\nDLLs\n..\n', encoding='utf-8')


def main():
    out = pathlib.Path(sys.argv[1]).resolve()
    assert PROJECT not in out.parents and out != PROJECT, 'The output folder must be outside the project'
    v = version()
    dll = BRIDGE / 'build/botw_live_bridge.dll'
    jar = MOD / f'fabric/build/libs/botwcraft-{v}.jar'
    for needed in (dll, BRIDGE / 'build/fixture/mesh.vert.spv', jar):
        if not needed.exists(): raise SystemExit(f'Missing {needed}: build first (docs/cemu/building.md)')
    # The DLL must not need MinGW's own DLLs, which a player does not have (build.ps1 links them in).
    imports = subprocess.run(['objdump', '-p', str(dll)], capture_output=True, text=True).stdout
    assert 'DLL Name' not in imports or not re.search(r'DLL Name: (libwinpthread|libstdc\+\+|libgcc)', imports), 'The DLL needs MinGW DLLs'
    name = f'BOTWCraft-{v}'
    root = out / name
    if root.exists() or (out / f'{name}.zip').exists(): raise SystemExit(f'{root} or its zip exists already: choose another output folder')
    bridge = root / 'bridge'
    (bridge / 'lab/fixture').mkdir(parents=True)
    shutil.copy2(dll, bridge / 'lab')
    shutil.copy2(BRIDGE / 'layer.json', bridge / 'lab')
    for file in (BRIDGE / 'build/fixture').iterdir(): shutil.copy2(file, bridge / 'lab/fixture')
    shutil.copytree(BRIDGE / 'pack', bridge / 'pack')
    for script in SCRIPTS: shutil.copy2(BRIDGE / script, bridge / script)
    shutil.copy2(HERE / 'start.py', bridge / 'start.py')
    python_runtime(bridge / 'python')
    (root / 'Minecraft mod').mkdir()
    shutil.copy2(jar, root / 'Minecraft mod' / jar.name)
    python = '.'.join(map(str, sys.version_info[:3]))
    windows_lines(HERE / 'HOW TO INSTALL.txt', root / 'HOW TO INSTALL.txt', version=v, python=python)
    windows_lines(HERE / 'Play BOTWCraft.bat', root / 'Play BOTWCraft.bat')
    licenses = root / 'licenses'
    licenses.mkdir()
    shutil.copy2(PROJECT / 'LICENSE', licenses / 'LICENSE-BOTWCraft.txt')
    shutil.copy2(BRIDGE / 'NOTICE', licenses / 'NOTICE.txt')
    for file in BRIDGE.glob('LICENSE-*'): shutil.copy2(file, licenses / (file.name + '.txt'))
    shutil.copy2(MOD / 'LICENSE', licenses / 'LICENSE-BotwCraft-mod-SkyCraft.txt')
    shutil.copy2(MOD / 'THIRD-PARTY-NOTICES.md', licenses / 'THIRD-PARTY-NOTICES-mod.md')
    shutil.copy2(bridge / 'python/LICENSE.txt', licenses / 'LICENSE-Python.txt')
    with zipfile.ZipFile(out / f'{name}.zip', 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for file in sorted(root.rglob('*')):
            if file.is_file(): archive.write(file, file.relative_to(out))
    size = (out / f'{name}.zip').stat().st_size
    print(f'{out / name}.zip: {size / 1e6:.1f} MB, {sum(1 for f in root.rglob("*") if f.is_file())} files')


if __name__ == '__main__':
    main()
