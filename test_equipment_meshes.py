# SPDX-License-Identifier: AGPL-3.0-only
"""Standalone equipment-mesh checks, optionally against pinned Primera DMI."""
import argparse
from pathlib import Path
from collections import Counter
from PIL import Image, ImageDraw
from asset_utils import fingerprint
from structure_meshes import Mesh, FACE
from structure_glb import glb
from compile_structures import read_sheet
import equipment_meshes as equipment


def validate(tile, style, state, direction):
    mesh = Mesh(tile)
    assert equipment.build(mesh, style, state, direction) == 0, 'loose item must not support other items'
    assert 0 < len(mesh.faces) <= 160, (style, 'unbounded face count')
    dimensions = [[], [], []]
    for face in mesh.faces:
        record = FACE.unpack(face)
        a,b,c,d = [record[i:i+3] for i in range(0,12,3)]
        v = [b[i]-a[i] for i in range(3)]
        w = [d[i]-a[i] for i in range(3)]
        normal = tuple(v[(i+1)%3]*w[(i+2)%3]-v[(i+2)%3]*w[(i+1)%3] for i in range(3))
        assert any(normal), (style, state, 'degenerate quad')
        for point in (a,b,c,d):
            assert point[2] >= 0, (style, state, 'below floor')
            for axis in range(3):
                assert abs(point[axis]) < 32*64, (style, state, 'tile footprint')
                dimensions[axis].append(point[axis])
    for vals in dimensions:
        assert max(vals) > min(vals), (style, 'planar item')
    model = glb(mesh, style+'/'+state)
    assert model[:4] == b'glTF'
    return len(mesh.faces)


def synthetic():
    tile = Image.new('RGBA',(32,32))
    draw = ImageDraw.Draw(tile)
    draw.rounded_rectangle((4,5,27,25),6,fill='#87aecb')
    draw.rectangle((9,13,22,18),fill='#345678')
    draw.rectangle((10,15,20,16),fill='#edb540')
    draw.rectangle((28,8,29,11),fill='#c04020')
    for style in equipment.STYLES:
        validate(tile,style,'test',0)
    assert equipment.recipe('/obj/item/nonexistent','icons/obj/storage/backpack.dmi','backpack') is None
    assert equipment.recipe('/obj/item/storage/backpack','icons/mob/clothing/back.dmi','backpack') is None
    assert equipment.recipe('/obj/item/storage/backpack','icons/obj/storage/backpack.dmi','wrong') is None
    known = {'hardhat0_yellow','hardhat1_yellow','hardhat2_yellow','hardhat1_blue'}
    assert list(equipment.variants('eq_hardhat','hardhat0_yellow',known)) == [('hardhat1_yellow',False)]
    assert list(equipment.variants('eq_pack','backpack',{'backpack','backpack-unrelated'})) == []
    print('Synthetic models:',len(equipment.STYLES),'styles passed')


def real(root):
    cache, seen, counts = {}, {}, Counter()
    for path,(icon,state,style) in equipment._RECORDS.items():
        assert path.startswith('/obj/item/')
        assert icon.startswith(('icons/obj/','icons/map_icons/')) and '/mob/' not in icon
        assert equipment.recipe(path,icon,state)==style
        if icon not in cache:
            cache[icon]=read_sheet(root/icon)
        sheet,states=cache[icon]
        assert state in states, (path,icon,state,'missing exact world sprite')
        records=[(state,False),*equipment.variants(style,state,states)]
        for variant,_ in records:
            for direction,rect in states[variant]:
                tile=sheet.crop(rect)
                assert tile.getbbox(), (path,variant,'blank registered frame')
                validate(tile,style,variant,direction)
                key=(fingerprint(tile),*tile.size)
                assert key not in seen or seen[key]==style, (path,variant,'ambiguous equipment mesh')
                seen[key]=style
                counts[style]+=1
    assert set(counts)==set(equipment.STYLES)
    print('Real equipment sprites:', len(equipment.items()),'paths,',
          sum(counts.values()),'frame occurrences,',len(seen),'unique hashes')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root',type=Path)
    args=parser.parse_args()
    synthetic()
    if args.assets_root:
        real(args.assets_root)
