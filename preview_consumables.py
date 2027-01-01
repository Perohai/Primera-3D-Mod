# SPDX-License-Identifier: AGPL-3.0-only
"""Optional NumPy preview: all selected food states, real DMI and fresh GLB."""
import argparse
import math
from pathlib import Path
from tempfile import TemporaryDirectory
from PIL import Image, ImageDraw

from asset_utils import default_assets_root
from compile_structures import read_sheet
import consumable_meshes as consumables
from preview_structures import read_glb, render, font
from structure_meshes import Mesh
from structure_glb import glb


def preview(root, output):
    root, output = root.resolve(), output.resolve()
    if output.exists():
        raise FileExistsError('Use a new output directory')
    output.mkdir(parents=True)
    cache, seen, rows = {}, set(), []
    for icon, initial, style in consumables.ROWS.values():
        if icon not in cache:
            cache[icon] = read_sheet(root / icon)
        source, states = cache[icon]
        for state,_ in [(initial, False), *consumables.variants(style, initial, states)]:
            if (icon, state, style) in seen:
                continue
            seen.add((icon,state,style))
            direction,rect = states[state][0]
            texture=source.crop(rect)
            if texture.getbbox():
                rows.append((style,state,texture,direction))
    rows.sort(key=lambda row:(row[0],row[1]))
    with TemporaryDirectory() as scratch:
        path=Path(scratch)/'view.glb'
        for batch in range(0,len(rows),18):
            chunk=rows[batch:batch+18]
            sheet=Image.new('RGB',(870,48+len(chunk)*116),'#142431')
            draw=ImageDraw.Draw(sheet)
            draw.text((12,8),'DMI | GLB front | GLB 45 deg | GLB side',font=font(20),fill='white')
            for i,(style,state,texture,direction) in enumerate(chunk):
                y=48+i*116
                draw.text((8,y+3),style.removeprefix('food_'),font=font(15),fill='#76ddcf')
                draw.text((8,y+26),state,font=font(13),fill='white')
                tex=texture.resize((88,88),Image.Resampling.NEAREST)
                sheet.paste(tex,(130,y+10),tex)
                mesh=Mesh(texture)
                consumables.build(mesh,style,state,direction)
                path.write_bytes(glb(mesh,state))
                model=read_glb(path)
                for view,yaw in enumerate((0,math.pi/4,math.pi/2)):
                    sheet.paste(render(model,190,106,yaw,.40),(232+view*210,y))
            sheet.save(output / f'food-{batch//18+1}.png')
    print(f'{len(rows)} visible DMI state/style combinations, {len(rows)*3} rendered GLB views')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root',type=Path,default=default_assets_root(__file__))
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    preview(args.assets_root,args.output)
