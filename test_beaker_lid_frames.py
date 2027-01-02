# SPDX-License-Identifier: AGPL-3.0-only
"""Exact source art/cap fallback contract. D3D assertions in check_environment_qa.h."""
import hashlib
from pathlib import Path
import re
import unittest
from PIL import Image
from asset_utils import fingerprint, default_assets_root
from compile_structures import read_sheet
from portable_item_meshes import recipe
from structure_meshes import FACE, Mesh
from portable_item_meshes import build

ICON='icons/obj/medical/chemical.dmi'
PAIRS={
    'beaker': (0xc9050f8bc2b9be8a,0x03a972021b99db76,0x1220488ca8efc5b0,95),
    'beakerlarge': (0xe8dca2e28674a390,0x43b8e49897ca0652,0xfac3b3221dc4dcd9,149),
    'beakerwhite': (0x802ebee7841b30f7,0x0ba0f2f365e4785a,0x158d2260a484a671,171),
}

FILL_PAIRS={
    'beaker': (0xc17309a3f5966dc6,0xa5b85707ea64d68a,105),
    'beakerlarge': (0x2643d7d9b6eb718d,0x728b4d0e517aa467,200),
    'beakerwhite': (0x2eaeea4be9c36d3e,0x7f0cd2fa1ede9098,230),
}
class BeakerLidAudit(unittest.TestCase):
    def test_actual_pinned_art_and_open_geometry(self):
        path=default_assets_root(__file__)/ICON
        if not path.is_file(): self.skipTest('Set PRIMERA_ROOT to pinned Primera')
        self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(),
                         '39070b44eeea7dfef7c95a3dabea00da67843e90bd5e910c61965efe53f15dba')
        sheet,states=read_sheet(path)
        header=Path(__file__).with_name('beaker_lid_frames.h').read_text()
        self.assertEqual({int(n,16) for n in re.findall(r'case 0x([0-9a-f]+)ull:',header)},
                         {p[0] for p in PAIRS.values()})
        for i,(state,(body,cover,closed,changed)) in enumerate(PAIRS.items()):
            self.assertEqual(len(states[state]),1)
            self.assertEqual(len(states[state+'_lid']),1)
            direction,rect=states[state][0]
            source=sheet.crop(rect); lid=sheet.crop(states[state+'_lid'][0][1]); flat=Image.alpha_composite(source,lid)
            self.assertEqual((source.size,lid.size),((32,32),(32,32)))
            self.assertEqual((fingerprint(source),fingerprint(lid),fingerprint(flat)),(body,cover,closed))
            self.assertEqual(sum(a!=b for a,b in zip(source.getdata(),flat.getdata())),changed)
            path='/obj/item/reagent_containers/cup/beaker'+('','/large','/plastic')[i]
            self.assertEqual(recipe(path,ICON,state),'portable_open_cup')
            self.assertIsNone(recipe(path,ICON,state+'_lid'))
            mesh=Mesh(source);build(mesh,'portable_open_cup',state,direction)
            self.assertEqual(len(mesh.faces),64)
            # Native mesh has a hole down to its inner floor, not a lid.
            top=0; center=[]
            def contains_origin(coords):
                d=[x*y2-x2*y for (x,y),(x2,y2) in zip(coords,coords[1:]+coords[:1])]
                return any(d) and (min(d)>=0 or max(d)<=0)
            for face in mesh.faces:
                f=FACE.unpack(face); pts=[tuple(f[i:i+3]) for i in range(0,12,3)]
                top=max(top,max(z for x,y,z in pts))
                if len({z for x,y,z in pts})==1:
                    xy=[(x,y) for x,y,z in pts]
                    if contains_origin([xy[j] for j in (0,1,2)]) or contains_origin([xy[j] for j in (0,2,3)]):
                        center.append(pts[0][2])
            self.assertTrue(center)
            self.assertLess(max(center),top*.25)

    def test_actual_fill100_does_not_mean_bare_mesh(self):
        root=default_assets_root(__file__)
        path=root/'icons/obj/medical/reagent_fillings.dmi'
        if not path.is_file() or not (root/ICON).is_file():
            self.skipTest('Set PRIMERA_ROOT to pinned Primera')
        self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(),
                         '169d3ad5274e073057c6744b9d087603a906f69eea739214313043fca0ca5b93')
        art,states=read_sheet(path); body,bs=read_sheet(root/ICON)
        for state,(key,flat,count) in FILL_PAIRS.items():
            fill=art.crop(states[state+'100'][0][1]); bare=body.crop(bs[state][0][1])
            composite=Image.alpha_composite(bare,fill)
            self.assertEqual(fingerprint(fill),key)
            self.assertEqual(fingerprint(composite),flat)
            self.assertEqual(sum(a!=b for a,b in zip(bare.getdata(),composite.getdata())),count)
if __name__=='__main__':unittest.main()
