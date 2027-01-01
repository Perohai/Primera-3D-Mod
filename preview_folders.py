# SPDX-License-Identifier: AGPL-3.0-only
"""Source/8-angle GLB comparison for the exact folders (optional NumPy).

This is a local CPU material/shape preview, not a game or D3D9 capture.
"""
import argparse
from math import pi
from pathlib import Path
from tempfile import TemporaryDirectory

from PIL import Image, ImageDraw

from asset_utils import default_assets_root
from compile_structures import read_sheet
from folder_meshes import FRAMES, ICON, STYLE, build
from preview_structures import read_glb, render, font
from structure_glb import glb
from structure_meshes import Mesh


def preview(root, output):
    sheet, states = read_sheet(root/ICON)
    page=Image.new('RGB',(1190,556),'#172534')
    draw=ImageDraw.Draw(page)
    draw.text((20,13),'Primera 3D  /  Empty folders',font=font(24,True),fill='white')
    draw.text((20,46),'Pinned source pixels and eight CPU-rendered model views. Not a game screenshot.',
              font=font(14),fill='#cfdde1')
    draw.text((32,75),'DMI',font=font(14,True),fill='white')
    for n in range(8):
        draw.text((119+n*134,75),str(n*45)+'°',font=font(14),fill='white')
    with TemporaryDirectory() as d:
        tmp=Path(d)/'folder.glb'
        for i,state in enumerate(FRAMES):
            y=101+i*89
            direction,rect=states[state][0]
            tile=sheet.crop(rect); m=Mesh(tile); build(m,STYLE,state,direction)
            tmp.write_bytes(glb(m,state)); model=read_glb(tmp)
            art=tile.crop(tile.getbbox()).resize((53,57),Image.Resampling.NEAREST)
            page.paste(art,(27,y+1),art)
            draw.text((12,y+60),state.replace('folder_', ''),font=font(13),fill='white')
            for n in range(8):
                page.paste(render(model,128,77,n*pi/4,.53),(110+n*134,y))
    # Local review images are not distributed with the source patch.
    with output.open('xb') as out:
        page.save(out,'PNG')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--assets-root',type=Path,default=default_assets_root(__file__))
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args(); preview(a.assets_root,a.output)
