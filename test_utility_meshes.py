# SPDX-License-Identifier: AGPL-3.0-only
"""Audit bespoke utility meshes on their exact pinned native DMI frames."""
import json
import math
import unittest
from pathlib import Path

from structure_meshes import Mesh, FACE
import utility_meshes as utility
from compile_structures import read_sheet
from asset_utils import default_assets_root


class UtilityModelTests(unittest.TestCase):
    def test_exact_registration(self):
        data=json.loads((Path(__file__).parent/'models/primera.json').read_text(encoding='utf8'))['structures']
        claimed={}
        for path,(icon,state,*_) in data.items():
            style=utility.recipe(path,icon,state)
            if style: claimed.setdefault(style,[]).append(path)
        self.assertEqual(set(claimed),utility.STYLES)
        self.assertGreaterEqual(sum(map(len,claimed.values())),15)
        self.assertIsNone(utility.recipe('/obj/item/flatpack','icons/obj/structures.dmi','flatcart'))
        self.assertIsNone(utility.recipe('/obj/structure/flatpack_cart','icons/obj/structures.dmi','flatcart_flat'))
        self.assertIsNone(utility.recipe('/obj/structure/weightmachine','icons/obj/fluff/gym_equipment.dmi','stacklifter-o'))
        self.assertEqual(set(utility.kinds().values()),{54})

    def test_real_frames(self):
        root=default_assets_root(__file__)
        if not (root/'icons/obj/structures.dmi').exists():
            self.skipTest('Set PRIMERA_ROOT to the pinned local Primera artwork')
        frames=0; faces=0; shapes=set()
        for (icon,initial),(path,style) in utility._RULES.items():
            im,states=read_sheet(root/icon)
            self.assertIn(initial,states)
            for state,_ in [(initial,False),*utility.variants(style,initial,states)]:
                for direction,rect in states[state]:
                    tile=im.crop(rect)
                    if tile.getchannel('A').getextrema()[1]<=8:
                        continue
                    mesh=Mesh(tile)
                    self.assertEqual(utility.build(mesh,style,state,direction),0)
                    self.assertGreater(len(mesh.faces),6)
                    self.assertLessEqual(len(mesh.faces),200)
                    extrema=[[],[],[]]
                    for f in mesh.faces:
                        unpacked=FACE.unpack(f)
                        xyz=unpacked[:12]
                        uv=unpacked[12:16]
                        self.assertTrue(all(0<=v<=65535 for v in uv))
                        # Both UV anchors belong to the source sprite canvas.
                        self.assertLessEqual(uv[0],uv[2])
                        self.assertLessEqual(uv[1],uv[3])
                        # Every position is finite and remains inside its tile;
                        # check both triangles instead of just the first three
                        # points to reject cap/side degeneracy.
                        points=[tuple(float(c)/64 for c in xyz[i:i+3]) for i in range(0,12,3)]
                        for point in points:
                            for i,value in enumerate(point):
                                self.assertTrue(math.isfinite(value))
                                extrema[i].append(value)
                        for a,b,c in ((points[0],points[1],points[2]),(points[0],points[2],points[3])):
                            p=[b[i]-a[i] for i in range(3)]
                            q=[c[i]-a[i] for i in range(3)]
                            cross=[p[1]*q[2]-p[2]*q[1],p[2]*q[0]-p[0]*q[2],p[0]*q[1]-p[1]*q[0]]
                            self.assertGreater(sum(v*v for v in cross),1e-9)
                        self.assertGreater(unpacked[-2],0)
                        self.assertEqual(unpacked[-1],255)
                    self.assertLessEqual(max(abs(v) for v in extrema[0]+extrema[1]),16)
                    self.assertGreaterEqual(min(extrema[2]),0)
                    self.assertLessEqual(max(extrema[2]),32.0)
                    self.assertGreater(max(extrema[0])-min(extrema[0]),3)
                    self.assertGreater(max(extrema[1])-min(extrema[1]),3)
                    self.assertGreater(max(extrema[2])-min(extrema[2]),2)
                    frames+=1;faces+=len(mesh.faces);shapes.add(style)
        self.assertEqual(shapes,utility.STYLES)
        print(f"Utility geometry: {len(shapes)} styles, {frames} actual source frames, {faces} quads checked")

    def test_open_morgue_passage_and_closed_drawer(self):
        from PIL import Image
        art=Image.new('RGBA',(32,32),(100,110,120,255))
        def front_blocks(state):
            mesh=Mesh(art);utility.build(mesh,'utility_morgue',state,1)
            blocks=0
            for f in mesh.faces:
                pts=[tuple(c/64 for c in FACE.unpack(f)[i:i+3]) for i in range(0,12,3)]
                if min(p[0] for p in pts)<-3<3<max(p[0] for p in pts) and \
                   min(p[1] for p in pts)>12 and min(p[2] for p in pts)<7<max(p[2] for p in pts):
                    blocks+=1
            return blocks
        self.assertEqual(front_blocks('morgue0'),0)
        self.assertGreater(front_blocks('morgue1'),0)


if __name__=='__main__':
    unittest.main()
