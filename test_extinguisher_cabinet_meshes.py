# SPDX-License-Identifier: AGPL-3.0-only
"""Actual authored cabinet sources, mounted-only alias, visible doors."""
import os,struct,unittest
from pathlib import Path
from PIL import Image
from asset_utils import fingerprint
from compile_structures import read_sheet,variants
from structure_meshes import FACE,HINT,Mesh,build_mesh,recipe,KINDS
from structure_glb import glb
import extinguisher_cabinet_meshes as cabinet
ROOT=os.getenv('PRIMERA_ROOT')
PATH='/obj/structure/extinguisher_cabinet'


class ExtinguisherCabinet(unittest.TestCase):
    def test_attachment_kind_and_exact_scope(self):
        self.assertEqual(recipe(PATH,cabinet.SOURCE,cabinet.BASE),cabinet.STYLE)
        self.assertEqual(recipe(PATH+'/directional/east',cabinet.SOURCE,cabinet.BASE),cabinet.STYLE)
        self.assertNotEqual(recipe('/obj/item/wallframe/extinguisher_cabinet',cabinet.SOURCE,cabinet.BASE),cabinet.STYLE)
        self.assertEqual(KINDS[cabinet.STYLE],58) # mounted gate, not generic wall/portable prop
        states={s:[] for s in cabinet.STATES+cabinet.DOORS}
        self.assertEqual([s for s,_ in variants(cabinet.STYLE,cabinet.BASE,'',states)],list(cabinet.STATES))

    @unittest.skipUnless(ROOT,'set PRIMERA_ROOT to pinned source asset root')
    def test_actual_base_and_doors(self):
        sheet,states=read_sheet(Path(ROOT)/cabinet.SOURCE)
        opened=sheet.crop(states['door_open'][0][1]);closed=sheet.crop(states['door'][0][1]);count=0
        for name in cabinet.STATES:
            base=sheet.crop(states[name][0][1]);mesh,flags=build_mesh(cabinet.STYLE,base,name)
            self.assertEqual(flags,1);self.assertLess(len(mesh.faces),40)
            self.assertEqual(base.size,(32,32));self.assertEqual(base.getbbox(),(9,6,23,27))
            faces=[FACE.unpack(f) for f in mesh.faces]
            for f in faces:
                self.assertTrue(all(0<=y/64<=6.1 for y in f[1:12:3])) # wall outward only
                self.assertTrue(all(-21<=z/64<=0 for z in f[2:12:3]))
            wing=faces[-1];u,v,r,b=(round(x*32/65535) for x in wing[12:16])
            self.assertEqual((u,v,r,b),(23,11,30,27))
            for overlay,visible in [(None,False),(closed,False),(opened,True)]:
                actual=Image.alpha_composite(base,overlay) if overlay else base
                self.assertEqual(bool(actual.crop((u,v,r,b)).getchannel('A').getbbox()),visible)
                mesh.image=actual;glb(mesh,name) # validates nondegenerate exported geometry
                count+=1
        self.assertEqual(count,15)

    @unittest.skipUnless(ROOT and os.getenv('PRIMERA_TEST_STRUCTURES_BIN'),'set generated final bin and pinned root')
    def test_compiler_mounted_raw_and_composed_bindings(self):
        raw=Path(os.environ['PRIMERA_TEST_STRUCTURES_BIN']).read_bytes();magic,n,total=struct.unpack_from('<4sII',raw);self.assertEqual(magic,b'MDL1')
        lookup={}
        for i in range(n):
            x=HINT.unpack_from(raw,12+i*HINT.size);lookup[(x[0],x[3],x[4])]=x
        sheet,states=read_sheet(Path(ROOT)/cabinet.SOURCE)
        unique=set()
        for name in cabinet.STATES:
            base=sheet.crop(states[name][0][1]);raw_hint=lookup[(fingerprint(base),*base.size)]
            for overlay in (None,*cabinet.DOORS):
                actual=Image.alpha_composite(base,sheet.crop(states[overlay][0][1])) if overlay else base
                key=(fingerprint(actual),*actual.size);unique.add(key);hint=lookup[key]
                self.assertEqual((hint[5],hint[6],hint[7],hint[8],hint[9]),(0,58,1,2,0))
                self.assertEqual(hint[2],raw_hint[2])
                start=12+n*HINT.size
                geom=lambda h:raw[start+h[1]*FACE.size:start+(h[1]+h[2])*FACE.size]
                self.assertEqual(geom(hint),geom(raw_hint))
        self.assertEqual(len(unique),15)
        for door in cabinet.DOORS:
            art=sheet.crop(states[door][0][1]);self.assertNotIn((fingerprint(art),*art.size),lookup)

if __name__=='__main__':unittest.main()
