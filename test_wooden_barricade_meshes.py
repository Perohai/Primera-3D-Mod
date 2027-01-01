# SPDX-License-Identifier: AGPL-3.0-only
"""Pinned full-tile cube versus opening plank native alpha invariants."""
import argparse
from collections import defaultdict
from pathlib import Path
import unittest

from PIL import Image
from asset_utils import fingerprint
from compile_structures import read_sheet
from structure_meshes import FACE, Mesh, build_mesh, recipe
import wooden_barricade_meshes as barricades

ASSETS=None


class WoodenBarricadeTests(unittest.TestCase):
    def test_exact_recipe_and_legacy_kind(self):
        for path,state in barricades.STATES.items():
            self.assertEqual(recipe(path,barricades.SOURCE,state),barricades.STYLE)
        self.assertIsNone(barricades.recipe('/obj/structure/barricade/security',barricades.SOURCE,'barrier1'))
        self.assertIsNone(barricades.recipe(barricades.ROOT,barricades.SOURCE,'plankbarricade'))
        self.assertIsNone(barricades.recipe(barricades.ROOT,'icons/unverified.dmi','woodenbarricade'))
        self.assertEqual(barricades.kinds(),{barricades.STYLE:54})
        self.assertEqual(barricades.items(),{})

    def test_cutout_and_closed_volume_synthetic(self):
        image=Image.new('RGBA',(32,32))
        for x,y in [(2,0),(3,0),(3,1),(4,2),(4,3),(31,30)]:
            image.putpixel((x,y),(128,73,39,255))
        self.assertFalse(barricades.cube_masks(image))
        boards=barricades.split_boards(image,'plankbarricade')
        self.assertEqual(set.union(*(set(mask) for mask,_,_ in boards)),
                         {(2,0),(3,0),(3,1),(4,2),(4,3),(31,30)})
        for mask,center,depth in boards:
            mesh=Mesh(image);barricades.extrude_board(mesh,mask,center,depth)
            self.check_closed(mesh)

    def check_closed(self,mesh):
        # Faces can meet at T-junctions after run merging; subdivide their
        # collinear edges at every endpoint. Every boundary segment must be
        # closed by an even number of faces, never left open.
        intervals=defaultdict(list)
        for raw in mesh.faces:
            data=FACE.unpack(raw)
            pts=[tuple(data[i:i+3]) for i in range(0,12,3)]
            self.assertEqual(len(set(pts)),4)
            self.assertGreaterEqual(min(p[2] for p in pts),0)
            self.assertTrue(all(0<=u<=65535 for u in data[12:16]))
            self.assertEqual(data[17],255)
            for i,a in enumerate(pts):
                b=pts[(i+1)%4]
                axes=[j for j in range(3) if a[j]!=b[j]]
                self.assertEqual(len(axes),1)
                k=axes[0];key=(k,*(a[j] for j in range(3) if j!=k))
                intervals[key].append((min(a[k],b[k]),max(a[k],b[k])))
        for segments in intervals.values():
            events=defaultdict(int)
            for a,b in segments:
                events[a]+=1;events[b]-=1
            active=0
            for x,delta in sorted(events.items()):
                active+=delta
                self.assertEqual(active%2,0,f'open edge at {x}')
            self.assertEqual(active,0)

    def exterior_pixels(self,model,im,quarter=None,roof=False):
        # The production quads use exact source cutouts; native picking also
        # rejects texture alpha<=8. Test the actual exterior planes and UVs.
        def turn(x,y,z):
            if roof:return x,16-z,32.
            return ((x,y,z),(-y,x,z),(-x,-y,z),(y,-x,z))[quarter]
        axis=2 if roof else (1 if quarter%2==0 else 0)
        plane=32*64 if roof else (16 if quarter in (0,3) else -16)*64
        faces=[]
        for raw in model.faces:
            p=FACE.unpack(raw);verts=[tuple(p[i:i+3]) for i in range(0,12,3)]
            if all(v[axis]==plane for v in verts):
                a,b,c,d=verts;u0,v0,u1,v1=p[12:16]
                faces.append((a,b,d,u0,v0,u1,v1))
        visible={}
        for y in range(32):
            for x in range(32):
                point=tuple(v*64 for v in turn(x+.5-16,16.,31.5-y))
                for a,b,d,u0,v0,u1,v1 in faces:
                    delta=[point[j]-a[j] for j in range(3)]
                    ab=[b[j]-a[j] for j in range(3)];ad=[d[j]-a[j] for j in range(3)]
                    aa=sum(v*v for v in ab);dd=sum(v*v for v in ad)
                    if not aa or not dd:continue
                    u=sum(x*y for x,y in zip(delta,ab))/aa
                    v=sum(x*y for x,y in zip(delta,ad))/dd
                    if not (0<u<1 and 0<v<1):continue
                    tx=min(31,int((u0+(u1-u0)*u)*32/65535))
                    ty=min(31,int((v0+(v1-v0)*v)*32/65535))
                    value=im.getpixel((tx,ty))
                    if value[3]>8:
                        self.assertNotIn((x,y),visible,'duplicate exterior coplanar coverage')
                        visible[x,y]=value
        return visible

    @unittest.skipIf(ASSETS is None,'requires --assets-root')
    def test_pinned_models(self):
        self.check_pinned()

    def check_pinned(self):
        sheet,states=read_sheet(ASSETS/barricades.SOURCE)
        expected={
            'woodenbarricade':(0x8eb9d13c5b981bd2,True,854),
            'woodenbarricade_snow':(0x38ee4fcfb32c3eba,True,858),
            'plankbarricade':(0xd882517cae15b87c,False,733),
            'plankbarricade_snow':(0x5acbaa18a71df3db,False,733),
        }
        for path,state in barricades.STATES.items():
            self.assertEqual(len(states[state]),1)
            direction,rect=states[state][0]
            self.assertEqual(direction,0)
            im=sheet.crop(rect);fp,cube,opaque=expected[state]
            self.assertEqual(fingerprint(im),fp)
            support=barricades.source_support(im)
            self.assertEqual(len(support),opaque)
            if cube:
                wall,top=barricades.cube_masks(im)
                self.assertEqual(set(wall)|{(x,y) for y in range(32) for x in (*range(4),*range(28,32))},support)
                self.assertTrue(top<wall)
                # Verify physically closed contours with run geometry; compact
                # production varies only alpha-equivalent front/back quads.
                for mask in (wall,top):
                    single=Mesh(im);barricades.extrude_board(single,mask,0,4);self.check_closed(single)
                single=Mesh(im);barricades.corner_post(single,single.quad);self.check_closed(single)
            else:
                boards=barricades.split_boards(im,state)
                self.assertEqual(len(boards),3)
                self.assertEqual(set.union(*(set(mask) for mask,_,_ in boards)),support)
                self.assertGreater(len({(center,depth) for _,center,depth in boards}),1)
                for mask,center,depth in boards:
                    single=Mesh(im);barricades.extrude_board(single,mask,center,depth);self.check_closed(single)
            model,flags=build_mesh(recipe(path,barricades.SOURCE,state),im,state,False,direction)
            self.assertEqual(flags,0)
            self.assertLess(len(model.faces),600 if cube else 150)
            pts=[tuple(FACE.unpack(raw)[i:i+3]) for raw in model.faces for i in range(0,12,3)]
            self.assertEqual(min(p[0] for p in pts),-16*64)
            self.assertEqual(max(p[0] for p in pts),16*64)
            self.assertEqual(min(p[2] for p in pts),0)
            self.assertEqual(max(p[2] for p in pts),im.getbbox()[3]*64)
            if cube:
                self.assertEqual(min(p[1] for p in pts),-16*64)
                self.assertEqual(max(p[1] for p in pts),16*64)
                for q in range(4):
                    visible=self.exterior_pixels(model,im,q)
                    self.assertEqual(set(visible),support)
                    self.assertEqual(visible,{p:im.getpixel(p) for p in support},'cardinal source art changed')
                self.assertEqual(set(self.exterior_pixels(model,im,roof=True)),support)
                self.assertLess(len(support),1024,'top became a solid cap')
            else:
                depth=max(p[1] for p in pts)-min(p[1] for p in pts)
                self.assertGreater(depth,6*64)
                self.assertLess(depth,7*64,'opening planks became a full-tile obstacle')
                projected=set()
                for raw in model.faces:
                    p=FACE.unpack(raw)
                    if len(set(p[1:12:3]))!=1:continue
                    xs,zs=p[0:12:3],p[2:12:3]
                    for x in range(32):
                        for y in range(32):
                            px=(x+.5-16)*64;pz=(im.getbbox()[3]-y-.5)*64
                            if min(xs)<px<max(xs) and min(zs)<pz<max(zs):projected.add((x,y))
                self.assertEqual(projected,support)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--assets-root',type=Path)
    args,rest=p.parse_known_args();ASSETS=args.assets_root
    if ASSETS is not None:WoodenBarricadeTests.test_pinned_models=WoodenBarricadeTests.check_pinned
    unittest.main(argv=['test_wooden_barricade_meshes.py',*rest])
