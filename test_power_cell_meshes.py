# SPDX-License-Identifier: AGPL-3.0-only
"""Pinned small power-cell source, charge overlays and exact model bounds."""
import unittest
from collections import defaultdict
from pathlib import Path
from PIL import Image

from asset_utils import default_assets_root, fingerprint
from compile_structures import read_sheet
from power_cell_meshes import BODIES, CHARGE_LAYERS, ICON, STATES, build, recipe
from structure_meshes import Mesh, FACE
from structure_glb import glb

class PowerCellAudit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root=default_assets_root(__file__)
        if not (cls.root/ICON).is_file():
            raise unittest.SkipTest('Set PRIMERA_ROOT to pinned Primera')
        cls.image,cls.states=read_sheet(cls.root/ICON)

    def tiles(self,state):
        for direction,rect in self.states[state]:
            yield direction,self.image.crop(rect)

    def test_actual_bounds_and_charge(self):
        for dm,state in STATES.items():
            style=recipe(dm,ICON,state)
            self.assertTrue(style)
            for direction,tile in self.tiles(state):
                m=Mesh(tile)
                self.assertEqual(build(m,style,state,direction),0)
                faces=[FACE.unpack(face) for face in m.faces]
                xs,ys,zs=(sum(([face[i+j] / 64 for i in range(0,12,3)] for face in faces),[]) for j in range(3))
                self.assertEqual(min(zs),0)
                self.assertLess(max(zs),11)
                self.assertLess(max(max(a)-min(a) for a in (xs,ys,zs)),16)
                self.assertGreater(len(glb(m,state)),128)
                self.assertLessEqual(len(faces),48)
                # All UV samples/regions have actual source opacity.
                for face in faces:
                    self.assertTrue(all(0<=uv<=65535 for uv in face[12:16]))
                if style in ('power_cell','power_megacell'):
                    prefix='cellbig' if style=='power_megacell' else 'cell'
                    l,t,r,b=tile.getchannel('A').getbbox()
                    front=tile.getchannel('A').crop((l,b-6,r,b))
                    self.assertEqual(front.getextrema(),(255,255))
                    for charge in (prefix+'-standard-o1',prefix+'-standard-o2'):
                        overlay=next(self.tiles(charge))[1]
                        a,c,d,e=overlay.getchannel('A').getbbox()
                        self.assertTrue(l<=a<=d<=r and b-6<=c<=e<=b)
        for name in CHARGE_LAYERS:
            self.assertIn(name,self.states)
            self.assertNotIn(name,BODIES)
        self.assertIsNone(recipe('/obj/machinery/cell_charger',ICON,'ccharger'))

    def test_global_source_aliases(self):
        # Full 32px native corpus; alpha shortlist first, since the exact
        # art may also appear on completely different object sheets.
        candidates=defaultdict(set)
        keys={}
        for state in BODIES|CHARGE_LAYERS:
            for _,tile in self.tiles(state):
                key=fingerprint(tile)
                keys[key]=state
                candidates[tile.getchannel('A').tobytes()].add(key)
        count=0
        matches=defaultdict(set)
        for folder in ('icons','modular_bandastation'):
            self.assertTrue((self.root/folder).is_dir())
            for path in sorted((self.root/folder).rglob('*.dmi')):
                with Image.open(path) as source:
                    meta=source.info.get('Description','')
                    if not meta or source.width<32 or source.height<32:continue
                image,states=read_sheet(path)
                # Avoid full-size alpha conversion for each declared frame.
                alpha=image.getchannel('A')
                for state,frames in states.items():
                    for _,rect in frames:
                        if (rect[2]-rect[0],rect[3]-rect[1])!=(32,32):continue
                        count+=1
                        wanted=candidates.get(alpha.crop(rect).tobytes())
                        if wanted:
                            key=fingerprint(image.crop(rect))
                            if key in wanted:matches[key].add((path.relative_to(self.root).as_posix(),state))
        self.assertGreater(count,100000)
        self.assertEqual(set(matches),set(keys))
        # No charger, inventory sheet or unrelated native item may share
        # a loose power-cell or indicator fingerprint.
        for key,state in keys.items():
            self.assertEqual(matches[key],{(ICON,state)},hex(key))
        print(f'{count} source frames audited; {len(keys)} exact battery/status fingerprints have no unrelated alias')

if __name__=='__main__':
    unittest.main()
