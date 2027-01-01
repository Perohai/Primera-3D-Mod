# SPDX-License-Identifier: AGPL-3.0-only
"""Proof-only hair alternate occlusion, independent pinned source regression."""
import os,re,tempfile,unittest
from pathlib import Path
from PIL import Image,PngImagePlugin
from asset_utils import fingerprint
import hair_eye_cover as hair
ROOT=os.getenv('PRIMERA_ROOT')


def synthetic_sheet(path,states):
    path.parent.mkdir(parents=True,exist_ok=True)
    count=sum(len(arts) for _,arts in states)
    image=Image.new('RGBA',(32*count,32));meta=['# BEGIN DMI','version = 4.0',' width = 32',' height = 32'];i=0
    for name,arts in states:
        meta.extend([f'state = "{name}"',f' dirs = {len(arts)}',' frames = 1'])
        for art in arts:image.paste(art,(i*32,0));i+=1
    meta.append('# END DMI');info=PngImagePlugin.PngInfo();info.add_text('Description','\n'.join(meta));image.save(path,format='PNG',pnginfo=info)


def semantic_table(path):
    source=path.read_text(encoding='ascii')
    groups=[tuple(int(x,16) for x in re.findall(r'0x([0-9a-f]+)ull',line))
            for line in source.split('viewHashes[][4] = {',1)[1].split('};',1)[0].splitlines() if line.startswith('{')]
    return {int(k,16):((r,b),int(mask),groups[int(i)]) for k,r,b,mask,i in
            re.findall(r'\{0x([0-9a-f]+)ull,\{Role::(\w+),Region::(\w+),(\d+),(\d+)\}',source)}


class HairEyeCover(unittest.TestCase):
    def test_coverage_union_fractional_and_face(self):
        group1=[Image.new('RGBA',(32,32)) for _ in range(4)]
        group2=[a.copy() for a in group1]
        group1[0].putpixel((13,5),(10,20,30,255)) # upper left neighbour only
        group2[0].putpixel((14,6),(10,20,30,1)) # even partial centre is not clear
        group2[0].putpixel((15,9),(10,20,30,255)) # possible mouth coverage
        self.assertEqual(hair.opacity_union([group1,group2],0,14),1|hair.CENTER)
        self.assertEqual(hair.face_union([group1,group2],0),2)
        # A real neighboring security collar cannot cover the central mouth.
        group2[0].putpixel((15,9),(0,0,0,0))
        group2[0].putpixel((17,9),(10,20,30,255))
        self.assertEqual(hair.face_union([group1,group2],0),0)
        group2[2].putpixel((19,7),(0,0,0,1))
        self.assertEqual(hair.face_union([group1,group2],2),1)
        self.assertEqual(hair.opacity_union([group1,group2],2,18),1<<8)

    def test_global_exact_roster_veto(self):
        blank=Image.new('RGBA',(32,32));shared=blank.copy();shared.putpixel((3,4),(1,2,3,255))
        a=[blank,blank,shared,blank];b=[blank,blank,shared,blank]
        key=fingerprint(shared);source='icons/mob/human/hair.dmi'
        rows=((key,2,0,0,0,0),(key,2,2,0,0,0),(key,2,3,0,0,0))
        record=(rows,shared.getchannel('A').tobytes(),shared.tobytes(),{(source,'a',0,2,4,1),(source,'b',0,2,4,1)})
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);synthetic_sheet(root/source,[('a',a),('b',b)])
            self.assertEqual(hair.exclusive(root,{key:record},minimum=0),((),0))
            (root/'modular_bandastation').mkdir()
            self.assertEqual(hair.exclusive(root,{key:record},minimum=0),(rows,8))
            synthetic_sheet(root/'modular_bandastation'/'unknown.dmi',[('third',[shared])])
            self.assertEqual(hair.exclusive(root,{key:record},minimum=0),((),9))

    def test_held_clearance_rejects_covered_alternate(self):
        group=[Image.new('RGBA',(32,32)) for _ in range(4)]
        for im in group:im.putpixel((17,24),(30,80,120,255))
        self.assertTrue(hair.held_head_clear(group))
        group[2].putpixel((14,6),(1,2,3,1))
        self.assertFalse(hair.held_head_clear(group))

    @unittest.skipUnless(ROOT and Path('character_layers.generated.h').is_file(),'set PRIMERA_ROOT and exact character metadata')
    def test_actual_pinned_7_aliases_reproducible(self):
        root=Path(ROOT);table=semantic_table(Path('character_layers.generated.h'))
        rows,held=hair.collect_face_cover_proofs(root,table);self.assertEqual(len(rows),21)
        self.assertEqual(held,(0x69811ce7d0645a9a,0x8dfa50aea6aceaf6))
        front={r[0]:r for r in rows if r[2]==0}
        expected={0x3a9f3ee71c89b313:(3,0xdf,0x005),0x8b2e9d1eff2b67e6:(2,1,4),
                  0x5e51124b28a5a93e:(3,1,4),0x6497c7559373ea8a:(2,5,0x37),
                  0x575bc44425f84aa9:(3,0xdf,5),0xbc1fc9b8bd4a98c1:(2,0,0),
                  0xed8714e294ac19a2:(2,7,5)}
        self.assertEqual({k:(r[1],r[3],r[4]) for k,r in front.items()},expected)
        self.assertTrue(all(not r[3 if r[1]==2 else 4]&hair.CENTER for r in front.values()))
        self.assertEqual(sum(bool(r[4 if r[1]==2 else 3]&hair.CENTER) for r in front.values()),3)
        self.assertEqual({(r[0],r[2]):r[5] for r in rows if r[5]},
                         {(0x3a9f3ee71c89b313,2):1,(0x6497c7559373ea8a,0):1,(0x6497c7559373ea8a,3):1})
        self.assertTrue(all((r[2] in (0,2,3)) for r in rows))
        with tempfile.TemporaryDirectory() as tmp:
            output=Path(tmp)/'hair_eye_cover.generated.h';hair.write_hair_eye_cover(output,rows,held)
            current=Path('hair_eye_cover.generated.h')
            if current.is_file():self.assertEqual(output.read_bytes(),current.read_bytes())
        # Ordinary semantic mask/role/known front requirements cannot be bypassed.
        key=0x3a9f3ee71c89b313;changed=table.copy();changed[key]=None
        self.assertNotIn(key,hair.candidates(root,changed))

if __name__=='__main__':unittest.main()
