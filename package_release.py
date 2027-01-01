# SPDX-License-Identifier: AGPL-3.0-only
"""Create the standalone client ZIP from an explicit runtime-only allowlist."""
from pathlib import Path
import argparse
import hashlib
import json
import re
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parent
FILES = {
    'Primera-3D.exe': 'bin/Primera-3D.exe',
    'compatibility.json': 'compatibility.json',
    'bin/launch.exe': 'bin/launch.exe',
    'bin/scene_probe.dll': 'bin/scene_probe.dll',
    'licenses/LICENSE': 'LICENSE',
    'licenses/AUTHORS.md': 'AUTHORS.md',
    'licenses/THIRD_PARTY.md': 'THIRD_PARTY.md',
    'licenses/ASSET_CREDITS.txt': 'ASSET_CREDITS.txt',
    'README.md': 'README.md',
    'BUILD_INFO.txt': 'bin/BUILD_INFO.txt',
}


def write_build_info(root=None):
    """Record the checked-out source and expected compatibility, not the machine or account."""
    root = ROOT if root is None else root
    compatibility = json.loads((root / 'compatibility.json').read_text(encoding='utf-8'))
    lines = [
        'Primera 3D - character development build',
        'BYOND target: ' + compatibility['byondVersion'] + ' ' + compatibility['architecture'],
        'Asset repository: ' + compatibility['assetRepository'],
        'Expected asset revision: ' + compatibility['assetBaselineCommit'],
    ]
    def git(*args):
        return subprocess.check_output(['git', *args], cwd=root, text=True,
                                       stderr=subprocess.DEVNULL).strip()
    try:
        if Path(git('rev-parse', '--show-toplevel')).resolve() != root.resolve():
            raise ValueError('Source export, not repository root')
        revision = git('rev-parse', '--verify', 'HEAD')
        dirty = bool(git('status', '--porcelain'))
        # Do not reference a commit merely because it is the current parent of dirty edits.
        if not dirty and re.fullmatch(r'[0-9a-f]{40}', revision):
            lines.append('Source revision at packaging: ' + revision)
            try:
                origin = git('remote', 'get-url', 'origin')
            except subprocess.CalledProcessError:
                origin = ''
            if origin in ('https://github.com/Perohai/Primera-3D-Mod.git',
                          'https://github.com/Perohai/Primera-3D-Mod',
                          'git@github.com:Perohai/Primera-3D-Mod.git'):
                lines.append('Source: https://github.com/Perohai/Primera-3D-Mod/tree/' + revision)
        else:
            lines.append('Source revision: dirty or invalid checkout; retain the exact source separately')
    except (OSError, subprocess.CalledProcessError, ValueError):
        lines.append('Source revision: unavailable (source export); retain the exact source separately')
    info = root / 'bin/BUILD_INFO.txt'
    info.parent.mkdir(parents=True, exist_ok=True)
    if info.is_symlink() or info.resolve() != info.absolute():
        raise ValueError('Refusing symlinked build information')
    info.write_text('\n'.join(lines) + '\n', encoding='utf-8')


def package(destination):
    write_build_info()
    destination.parent.mkdir(parents=True,exist_ok=True)
    for name,relative in FILES.items():
        path = ROOT / relative
        if not path.is_file() or path.resolve() != path or path.is_symlink():
            raise ValueError(f'Invalid runtime file: {name}')
    with zipfile.ZipFile(destination,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6) as archive:
        for name,relative in FILES.items():
            archive.write(ROOT / relative,name)
    with zipfile.ZipFile(destination) as archive:
        assert set(archive.namelist())==set(FILES)
        assert archive.testzip() is None
        for name,relative in FILES.items():
            assert archive.read(name)==(ROOT/relative).read_bytes()
    print(destination, destination.stat().st_size, hashlib.sha256(destination.read_bytes()).hexdigest())


def installer(wix):
    obj = ROOT / 'bin/Primera-3D.wixobj'
    target = ROOT / 'package/Primera-3D.msi'
    subprocess.run([wix/'candle.exe', '-nologo', '-out', obj, 'Installer.wxs'], cwd=ROOT, check=True)
    subprocess.run([wix/'light.exe', '-nologo', '-spdb', '-cultures:ru-ru', '-ext', wix/'WixUIExtension.dll',
                    '-out', target, obj], cwd=ROOT, check=True)
    print(target, target.stat().st_size, hashlib.sha256(target.read_bytes()).hexdigest())


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--wix', type=Path, help='Also build the MSI with WiX 3.14.1 from this directory')
    args = parser.parse_args()
    package(ROOT/'package/Primera-3D.zip')
    if args.wix:
        installer(args.wix.resolve())
