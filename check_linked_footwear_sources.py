# SPDX-License-Identifier: AGPL-3.0-only
"""Independent exact linked-shoe source and CPU geometry controls, no game."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from prepare_gags_qa import Sources

HERE = Path(__file__).resolve().parent
ICON = 'icons/mob/clothing/feet.dmi'
BRIDGE = (15,15,12,19)
PALETTES = ('#b3b3b3#b3b3b4','#65b8e5#b3b3b3',
            '#b3b3b4#65b8e5','#b3b3b3#b3b3b4')


def run(assets):
    src = Sources(assets, assets)
    linked, ordinary = [], []
    for colors in PALETTES:
        plain,_=src.compose(ICON,'sneakers_orange','sneakers',colors)
        chain,_=src.compose(ICON,'sneakers_orange','sneakers_chained',colors)
        for d in range(4):
            ink,_=src.tile(ICON,'sneakers_chained',d)
            overlay=ink.tobytes()
            a,b=plain[d],chain[d]
            # Independent actual fixed layer source-over proof, including
            # those cells already on the boot versus new bridge support.
            assert sum(i==255 for i in overlay[3::4])==(5 if d<2 else 3)
            assert all(v in (0,255) for v in overlay[3::4])
            assert {i for i in range(1024) if b[4*i+3]!=a[4*i+3]}=={31*32+BRIDGE[d]}
            for i in range(0,4096,4):
                assert b[i:i+4]==(overlay[i:i+4] if overlay[i+3] else a[i:i+4])
            i=4*(31*32+BRIDGE[d])
            assert b[i:i+4]==bytes((24,25,30,255))
        linked.append(b''.join(chain))
        ordinary.append(b''.join(plain))
        # The other full source recipes with the regular footprint must
        # stay on the old independent boot geometry without a connector.
        for config in ('sneakers','sneakers_marisa'):
            frames,_=src.compose(ICON,config,'sneakers',colors)
            ordinary.append(b''.join(frames))
    with tempfile.TemporaryDirectory() as tmp:
        work=Path(tmp);a=work/'linked.bin';b=work/'ordinary.bin'
        a.write_bytes(b''.join(linked));b.write_bytes(b''.join(ordinary))
        exe=work/('linked.exe' if os.name=='nt' else 'linked')
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-O2','-I'+str(HERE),
                        str(HERE/'test_linked_footwear.cpp'),'-o',str(exe)],check=True)
        subprocess.run([str(exe),str(a),str(b)],check=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('assets',type=Path)
    run(p.parse_args().assets.resolve())
