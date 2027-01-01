# SPDX-License-Identifier: AGPL-3.0-only
"""Floor grate geometry/alias regressions; no raw game art in the repo."""
from collections import defaultdict
from pathlib import Path
import os
import struct
import unittest
from PIL import Image
from asset_utils import fingerprint
from compile_structures import read_sheet
from station_devices import device_mesh, FLOOR_DEVICE
from structure_meshes import FACE,HINT,Mesh,build_mesh,recipe,KINDS
from structure_glb import glb
import vent_meshes as vent

SOURCE='icons/obj/machines/atmospherics/unary_devices.dmi'
ROOT=os.getenv('PRIMERA_ROOT')


def synthetic():
    image=Image.new('RGBA',(32,32))
    for y in range(6,25):
        for x in range(6,25):
            rim=min(x-6,24-x,y-6,24-y)
            if rim==0 and x in (6,24) and y in (6,24):continue
            gray=150 if rim<3 or (y-6)%2 else 25
            image.putpixel((x,y),(gray,gray,gray,255))
    image.putpixel((7,15),(50,180,185,255))
    return image


class VentGeometry(unittest.TestCase):
    def check_mesh(self,image,mesh):
        # Native floor-scale bounds and no hidden/extra top coverage. Every
        # top face maps exactly to the authored DMI pixel rectangle.
        covered=set()
        for face in mesh.faces:
            a=FACE.unpack(face)
            for z in a[2:12:3]:self.assertGreaterEqual(z/64,.07);self.assertLessEqual(z/64,1.74)
            for x in a[:12:3]+a[1:12:3]:self.assertLessEqual(abs(x/64),10)
            if len(set(a[2:12:3]))!=1:continue # exposed vertical riser
            u,v,r,b=(round(x*32/65535) for x in a[12:16])
            self.assertEqual((min(a[:12:3])/64+16,min(a[1:12:3])/64+16,
                              max(a[:12:3])/64+16,max(a[1:12:3])/64+16),(u,v,r,b))
            for y in range(v,b):
                for x in range(u,r):
                    self.assertNotIn((x,y),covered)
                    covered.add((x,y))
        expected={(x,y) for y in range(32) for x in range(32) if image.getpixel((x,y))[3]>8}
        self.assertEqual(covered,expected)
        self.assertLessEqual(len(mesh.faces),200)
        glb(mesh,'vent') # degenerate quads would fail

    def test_shared_floor_replica_and_no_reorientation(self):
        image=synthetic()
        rows=vent.heights(image,'vent_out');self.assertIsNotNone(rows)
        self.assertGreater(rows[9][12],rows[10][12]+1) # native bars and recess
        self.assertTrue(vent.slats_horizontal(image,(6,6,25,25)))
        style=recipe('/obj/structure/fluff/fake_vent',SOURCE,'vent_out')
        self.assertEqual(style,'floor_vent'); self.assertEqual(KINDS[style],FLOOR_DEVICE)
        fake,flags=build_mesh(style,image,'vent_out',False,0)
        machine,mflags=device_mesh(image,'vent','vent_out')
        self.assertEqual(flags,mflags); self.assertEqual(fake.faces,machine.faces)
        self.check_mesh(image,machine)
        welded=vent.heights(image,'vent_welded');self.assertGreater(welded[10][12],1.0)
        self.assertIsNone(vent.heights(image,'vent_map-3')) # old map-art route unchanged

    @unittest.skipUnless(ROOT,'set PRIMERA_ROOT to pinned source asset root')
    def test_all_actual_native_runtime_frames(self):
        sheet,states=read_sheet(Path(ROOT)/SOURCE); count=0
        for name in sorted(vent.SQUARE|vent.CIRCLE):
            stable=defaultdict(set)
            for d,rect in states[name]:
                image=sheet.crop(rect);rows=vent.heights(image,name)
                self.assertIsNotNone(rows)
                if name in vent.SQUARE-{'vent_welded'}:
                    self.assertEqual(vent.slats_horizontal(image,(6,6,25,25)),d in (1,2))
                stable[d].add(tuple(tuple(row) for row in rows))
                mesh,flags=device_mesh(image,'vent',name); self.assertEqual(flags,16)
                self.check_mesh(image,mesh)
                if name in ('vent_out','scrub_on'):
                    path='/obj/structure/fluff/fake_'+('vent' if name=='vent_out' else 'scrubber')
                    style=recipe(path,SOURCE,name);self.assertEqual(style,'floor_vent')
                    fake,replica_flags=build_mesh(style,image,name,False,0)
                    self.assertEqual(fake.faces,mesh.faces); self.assertEqual(replica_flags,flags)
                count+=1
            self.assertTrue(all(len(groups)==1 for groups in stable.values()),name)
        self.assertEqual(count,436)

    @unittest.skipUnless(ROOT and os.getenv('PRIMERA_TEST_STRUCTURES_BIN'),'set generated final bin and pinned root')
    def test_generated_index_keeps_all_actual_vents_floor_mounted(self):
        raw=Path(os.environ['PRIMERA_TEST_STRUCTURES_BIN']).read_bytes()
        magic,count,total=struct.unpack_from('<4sII',raw);self.assertEqual(magic,b'MDL1')
        index={}
        for i in range(count):
            x=HINT.unpack_from(raw,12+i*HINT.size);index[(x[0],x[3],x[4])]=x
        sheet,states=read_sheet(Path(ROOT)/SOURCE);checked=0
        for name in vent.SQUARE|vent.CIRCLE:
            for _,r in states[name]:
                art=sheet.crop(r);hint=index[(fingerprint(art),*art.size)]
                self.assertEqual((hint[5],hint[6],hint[7],hint[8],hint[9]),(0,FLOOR_DEVICE,16,2,0),name)
                checked+=1
        self.assertEqual(checked,436)
        # Directional cap is the exact extra native art, not a second upright model.
        for name in ('vent_cap','scrub_cap','dpvent_cap'):
            for _,r in states[name]:
                art=sheet.crop(r);self.assertNotIn((fingerprint(art),*art.size),index)

if __name__=='__main__':unittest.main()
