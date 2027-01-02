# SPDX-License-Identifier: AGPL-3.0-only
"""Independent native source turnarounds and drape/hole CPU test, no BYOND."""
from argparse import ArgumentParser
from pathlib import Path
import os
import subprocess
import tempfile

from prepare_gags_qa import Sources

HERE=Path(__file__).resolve().parent
ICON='icons/mob/clothing/suits/jacket.dmi'
COLORS=('#b3b3b3','#b3b3b4','#65b8e5','#b3b3b3')
STATES=('trenchcoat','trenchcoat_t')


def run(assets):
    src=Sources(assets,assets)
    material=[]
    for color in COLORS:
        for state in STATES:
            frames,_=src.compose(ICON,'trenchcoat',state,color)
            assert sum(f[3::4].count(255) for f in frames)==(619 if state=='trenchcoat' else 695)
            assert all(all(a in (0,255) for a in f[3::4]) for f in frames)
            material.append(b''.join(frames))
    with tempfile.TemporaryDirectory() as tmp:
        work=Path(tmp);raw=work/'coat.bin'
        raw.write_bytes(b''.join(material))
        exe=work/('coat.exe' if os.name=='nt' else 'coat')
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-O2','-I'+str(HERE),
                        str(HERE/'test_draped_coat.cpp'),'-o',str(exe)],check=True)
        subprocess.run([str(exe),str(raw)],check=True)


if __name__=='__main__':
    p=ArgumentParser(description=__doc__)
    p.add_argument('assets',type=Path)
    run(p.parse_args().assets.resolve())
