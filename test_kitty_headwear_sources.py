# SPDX-License-Identifier: AGPL-3.0-only
"""Fail-closed exact animation receipts; optional pinned source geometry matrix."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image, PngImagePlugin
import compile_character_layers as c


class KittyHeadwear(unittest.TestCase):
    def test_exact_animation_group_and_ambiguous_front(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);path='icons/mob/clothing/head/kitty-qa.dmi';state='kitty'
            sheet=Image.new('RGBA',(32*20,32))
            frames=[]
            for phase in range(5):
                arts=[]
                for d in range(4):
                    im=Image.new('RGBA',(32,32))
                    # Four common fronts, exactly one distinct phase2 front.
                    value=1 if d==0 and phase!=2 else 10+phase*4+d
                    im.putpixel((10,2),(value,80,100,255))
                    if d!=0 or phase==2:im.putpixel((11,12),(value,80,100,255))
                    sheet.paste(im,((phase*4+d)*32,0));arts.append(im)
                frames.append(tuple(c.pixel_key(c._normal_cardinal_rgba(a)) for a in arts))
            pathabs=root/path;pathabs.parent.mkdir(parents=True)
            meta=PngImagePlugin.PngInfo()
            meta.add_text('Description','# BEGIN DMI\nversion = 4.0\n width = 32\n height = 32\nstate = "kitty"\n dirs = 4\n frames = 5\n# END DMI')
            sheet.save(pathabs,format='PNG',pnginfo=meta)
            groups=tuple(frames);table={}
            for p,keys in enumerate(groups):
                for d,key in enumerate(keys):
                    views=keys if c.KITTY_NATIVE_MASKS[p]&(1<<d) else (key,c.UNKNOWN_VIEW,c.UNKNOWN_VIEW,c.UNKNOWN_VIEW)
                    table[key]=(('Headwear','None'),1<<d,views)
            self.assertFalse(c.verified_backpack_corpus(root))
            with patch.object(c,'KITTY_HEADWEAR_SOURCE',(path,state,groups)):
                self.assertIsNone(c.collect_kitty_headwear(root,table,False))
                proof=c.collect_kitty_headwear(root,table,True)
                self.assertEqual(proof[0],groups)
                self.assertEqual(proof[1],(14,14,15,14,14))
                self.assertEqual(proof[2][1][1][7],0)
                wrong=dict(table);wrong[groups[0][1]]=(('Detail','None'),2,groups[0])
                self.assertIsNone(c.collect_kitty_headwear(root,wrong,True))
                wrong=dict(table);wrong[groups[0][1]]=(('Headwear','None'),2,groups[1])
                self.assertIsNone(c.collect_kitty_headwear(root,wrong,True))
                wrong=dict(table);wrong[groups[0][0]]=(('Headwear','None'),1,groups[0])
                self.assertIsNone(c.collect_kitty_headwear(root,wrong,True))
                wrong=dict(table);wrong[groups[2][0]]=(('Headwear','None'),3,groups[2])
                self.assertIsNone(c.collect_kitty_headwear(root,wrong,True))
                out=root/'generated.h';out.write_text('base\n')
                c.write_kitty_headwear(out,None);self.assertEqual(out.read_text(),'base\n')
                c.write_kitty_headwear(out,proof);self.assertIn('PRIMERA_KITTY_HEADWEAR_PROOF',out.read_text())
                # Whole-source exact hash, not just silhouette.
                sheet.putpixel((32+10,2),(37,80,100,255))
                sheet.save(pathabs,format='PNG',pnginfo=meta)
                self.assertIsNone(c.collect_kitty_headwear(root,table,True))

    def test_real_source_geometry(self):
        root=os.environ.get('PRIMERA_TEST_KITTY_HEADWEAR_ASSETS')
        catalog=os.environ.get('PRIMERA_TEST_KITTY_HEADWEAR_CATALOG')
        if not root or not catalog:self.skipTest('requires full pinned source and generated catalog')
        root=Path(root);catalog=Path(catalog)
        self.assertTrue(c.verified_backpack_corpus(root))
        self.assertIn('PRIMERA_KITTY_HEADWEAR_PROOF',catalog.read_text(encoding='utf-8'))
        from prepare_gags_qa import Sources
        from prepare_mannequin_qa import base
        from wardrobe_qa import pinned_frame
        src=Sources(root,root)
        icon,state,groups=c.KITTY_HEADWEAR_SOURCE
        hats=bytearray()
        for phase in range(5):
            for d in range(4):
                _,raw,_,dirs,count=pinned_frame(src,icon,state,phase,d)
                self.assertEqual((dirs,count,c.pixel_key(raw)),(4,5,groups[phase][d]))
                hats.extend(raw)
        bodies=bytearray()
        for sex in ('m','f'):
            for icon,state,_ in base(sex):
                for d in range(4):bodies.extend(c._normal_cardinal_rgba(src.tile(icon,state,d)[0]))
        compiler=os.environ.get('CXX') or shutil.which('c++') or shutil.which('cl')
        if not compiler:self.skipTest('requires C++17 compiler')
        here=Path(__file__).resolve().parent
        with tempfile.TemporaryDirectory() as t:
            temp=Path(t);fixture=temp/'kitty-source.bin';fixture.write_bytes(hats+bodies)
            binary=temp/('check-kitty.exe' if os.name=='nt' else 'check-kitty')
            source=here/'tests/check_kitty_headwear_geometry.cpp'
            msvc=Path(compiler).stem.lower() in ('cl','clang-cl')
            flags=(['/nologo','/std:c++17','/O1','/EHsc','/I'+str(catalog.parent.resolve()),
                    '/I'+str(here),str(source),'/Fe'+str(binary)] if msvc else
                   ['-std=c++17','-O1','-I',str(catalog.parent.resolve()),'-I',str(here),
                    str(source),'-o',str(binary)])
            subprocess.run([compiler,*flags],cwd=temp,check=True)
            result=subprocess.run([str(binary),str(fixture)],check=True,capture_output=True,text=True)
            self.assertIn('128 exact body/source/tint CPU profiles, 7 negatives, 53952',result.stdout)
            print(result.stdout,end='')


if __name__=='__main__':unittest.main()
