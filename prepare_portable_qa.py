# SPDX-License-Identifier: AGPL-3.0-only
"""Extract exact native world item and table frames for optional offscreen D3D9 QA.

The output directory must be new. The local pinned Primera artwork is not part
of the source repository, and these generated RGBA files must not be published.
"""
import argparse
from pathlib import Path

from asset_utils import fingerprint
from compile_structures import read_sheet

FRAMES = (
    ('wrench','icons/obj/tools.dmi','wrench',0x065f7f4c2f161a10),
    ('backpack','icons/obj/storage/backpack.dmi','backpack',0x94808f4655b0b38d),
    ('cola','icons/obj/drinks/soda.dmi','cola',0xea897c14c3f39a92),
    ('table','icons/obj/smooth_structures/table.dmi','table-0',0xce02fff5ed0ca811),
)

def extract(root:Path,output:Path):
    frames={}
    for name,path,state,expected in FRAMES:
        image,states=read_sheet(root/path)
        _,rect=states[state][0]
        tile=image.crop(rect)
        if tile.size!=(32,32) or fingerprint(tile)!=expected:
            raise ValueError(f'Unexpected art version: {path}#{state}; use pinned Primera 756b2da')
        frames[name]=tile.tobytes()
    output.mkdir(parents=True,exist_ok=False)
    for name,bytes_ in frames.items():
        (output/(name+'.rgba')).write_bytes(bytes_)
    print(f'Prepared {len(frames)} exact visible frame inputs in {output}')

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('assets_root',type=Path)
    ap.add_argument('output',type=Path)
    a=ap.parse_args()
    extract(a.assets_root,a.output)
