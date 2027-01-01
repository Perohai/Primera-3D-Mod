# SPDX-License-Identifier: AGPL-3.0-only
"""Optional NumPy contact sheets: every new battery body + real charge colors."""
import argparse
import math
from pathlib import Path
from tempfile import TemporaryDirectory
from PIL import Image, ImageDraw
from asset_utils import default_assets_root
from compile_structures import read_sheet
from power_cell_meshes import ICON, STATES, recipe, build
from structure_meshes import Mesh
from structure_glb import glb
from preview_structures import read_glb, render, font

def preview(root, output):
    sheet, states=read_sheet(root/ICON)
    output.mkdir(parents=True,exist_ok=False)
    paths={state:path for path,state in STATES.items()}
    rows=[(s,None) for s in STATES.values()]
    rows += [('cell','cell-standard-o1'),('cell','cell-standard-o2'),
             ('cellbig','cellbig-standard-o1'),('cellbig','cellbig-standard-o2')]
    with TemporaryDirectory() as scratch:
        path=Path(scratch)/'cell.glb'
        for start in range(0,len(rows),8):
            chunk=rows[start:start+8]
            contact=Image.new('RGB',(780,40+100*len(chunk)),'#142431')
            draw=ImageDraw.Draw(contact)
            draw.text((10,9),'Actual DMI | front | 45 deg | side',font=font(18),fill='white')
            for i,(state,charge) in enumerate(chunk):
                direction,rect=states[state][0]
                base=sheet.crop(rect);mesh=Mesh(base)
                build(mesh,recipe(paths[state],ICON,state),state,direction)
                # Keep geometry unchanged; test the real native overlay
                # composed into precisely the same material.
                art=Image.alpha_composite(base,sheet.crop(states[charge][0][1])) if charge else base
                mesh.image=art
                path.write_bytes(glb(mesh,state));model=read_glb(path)
                y=40+i*100
                draw.text((8,y+4),state,font=font(12),fill='white')
                if charge:draw.text((8,y+23),charge,font=font(9),fill='white')
                enlarged=art.resize((86,86),Image.Resampling.NEAREST)
                contact.paste(enlarged,(100,y+5),enlarged)
                for v,yaw in enumerate((0,math.pi/4,math.pi/2)):
                    contact.paste(render(model,185,97,yaw,.40),(195+195*v,y))
            contact.save(output/f'power-cells-{start//8+1}.png')
    print(f'{len(rows)} exact source body/charge inputs; {len(rows)*3} GLB views')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--assets-root',type=Path,default=default_assets_root(__file__))
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args()
    preview(a.assets_root,a.output)
