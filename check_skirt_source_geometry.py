# SPDX-License-Identifier: AGPL-3.0-only
"""CPU check for the actual short-skirt DMI source geometry, no BYOND/D3D.

Runs geometry independently of source matcher/recipe admission. Both exact
fits and all 3 palettes are regenerated from the pinned DM/JSON/DMI Git tree.
"""
import argparse
from pathlib import Path
import os
import subprocess
import tempfile

from prepare_gags_qa import Sources
from prepare_assistant_stage_qa import fitted_frames

HERE = Path(__file__).resolve().parent
COLORS = ('#b3b3b3', '#b3b3b4', '#65b8e5')


def run(assets, output):
    src = Sources(assets, assets)
    native, fitted = [], []
    for color in COLORS:
        frames, _ = src.compose('icons/mob/clothing/under/color.dmi',
                                'jumpsuit_worn', 'jumpskirt', color)
        female, _ = fitted_frames(src, frames, 'jumpskirt')
        native.append(frames)
        fitted.append(female)
    raw = b''.join(b''.join(frames) for frames in native+fitted)
    if len(raw) != 6*4*4096:
        raise ValueError('Invalid source fixture size')
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        source = work/'source.bin'
        source.write_bytes(raw)
        exe = work/('skirt.exe' if os.name == 'nt' else 'skirt')
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-O2','-I'+str(HERE),
                        str(HERE/'tests/check_skirt_source_geometry.cpp'),'-o',str(exe)], check=True)
        report = subprocess.check_output([str(exe),str(source)],text=True)
    if output:
        output.write_text(report,encoding='utf-8')
    print(report, end='')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('assets',type=Path)
    p.add_argument('--output',type=Path)
    a=p.parse_args()
    run(a.assets.resolve(),a.output)
