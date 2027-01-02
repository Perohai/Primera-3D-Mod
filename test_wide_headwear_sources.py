# SPDX-License-Identifier: AGPL-3.0-only
"""Source pin/profile regression; all game art optional, real pin test uses offline C++."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image
import compile_character_layers as c
from test_character_layers import fixture


class WideHeadwear(unittest.TestCase):
    def test_source_group_never_admitted_by_width_alone(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);rel='icons/mob/clothing/head/sample.dmi'
            arts=[]
            for d in range(4):
                a=Image.new('RGBA',(32,32))
                # Distinct complete material, projected top support identical.
                start=(14,14,15,14)[d]
                for x in range(start,start+3):a.putpixel((x,0),(60,60,60,255))
                for y in range(1,12):
                    for x in range(4,27):
                        if x==15:continue
                        a.putpixel((x,y),(10+d,y,x,255))
                arts.append(a)
            fixture(root,rel,[('sample',arts)])
            keys=tuple(c.pixel_key(c._normal_cardinal_rgba(a)) for a in arts)
            table=c.collect(root)
            self.assertFalse(c.verified_backpack_corpus(root))
            with patch.object(c,'WIDE_HEADWEAR_SOURCE',(rel,'sample',keys)):
                self.assertIsNone(c.collect_wide_headwear(root,table,False))
                proof=c.collect_wide_headwear(root,table,True)
                self.assertIsNotNone(proof)
                self.assertEqual(proof[0],keys)
                self.assertEqual(proof[2],14)
                wrong=dict(table);wrong[keys[0]]=(('Detail','None'),1,keys)
                self.assertIsNone(c.collect_wide_headwear(root,wrong,True))
                wrong=dict(table);wrong[keys[0]]=(('Headwear','None'),3,keys)
                self.assertIsNone(c.collect_wide_headwear(root,wrong,True))
                wrong=dict(table);wrong[keys[0]]=(('Headwear','None'),1,keys[::-1])
                self.assertIsNone(c.collect_wide_headwear(root,wrong,True))
                out=root/'metadata.h';out.write_text('base\n')
                c.write_wide_headwear(out,None);self.assertEqual(out.read_text(),'base\n')
                c.write_wide_headwear(out,proof)
                self.assertIn('PRIMERA_WIDE_HEADWEAR_PROOF',out.read_text())

    def test_real_source_geometry(self):
        root=os.environ.get('PRIMERA_TEST_WIDE_HEADWEAR_ASSETS')
        catalog=os.environ.get('PRIMERA_TEST_WIDE_HEADWEAR_CATALOG')
        if not root or not catalog:self.skipTest('requires full pinned source and generated catalog')
        root=Path(root);catalog=Path(catalog)
        self.assertTrue(c.verified_backpack_corpus(root))
        self.assertTrue(catalog.is_file())
        self.assertIn('PRIMERA_WIDE_HEADWEAR_PROOF',catalog.read_text(encoding='utf-8'))
        path,state,keys=c.WIDE_HEADWEAR_SOURCE
        matches=[arts for name,d,arts in c._cardinal_art_groups(root/path) if name==state and d==4]
        self.assertEqual(len(matches),1)
        raw=tuple(c._normal_cardinal_rgba(a) for a in matches[0])
        self.assertEqual(tuple(c.pixel_key(r) for r in raw),keys)
        compiler=os.environ.get('CXX') or shutil.which('c++') or shutil.which('cl')
        if not compiler:self.skipTest('requires C++17 compiler')
        here=Path(__file__).resolve().parent
        with tempfile.TemporaryDirectory() as t:
            temp=Path(t)
            fixture_path=temp/'fancy-hat.bin';fixture_path.write_bytes(b''.join(raw))
            binary=temp/('check-wide.exe' if os.name=='nt' else 'check-wide')
            source=here/'tests/check_wide_headwear_geometry.cpp'
            msvc=Path(compiler).stem.lower() in ('cl','clang-cl')
            flags=(['/nologo','/std:c++17','/O1','/EHsc','/I'+str(catalog.parent.resolve()),
                    '/I'+str(here),str(source),'/Fe'+str(binary)] if msvc else
                   ['-std=c++17','-O1','-I',str(catalog.parent.resolve()),'-I',str(here),
                    str(source),'-o',str(binary)])
            subprocess.run([compiler,*flags],cwd=temp,check=True)
            result=subprocess.run([str(binary),str(fixture_path)],check=True,capture_output=True,text=True)
            self.assertIn('490 source walls',result.stdout)
            print(result.stdout,end='')


if __name__=='__main__':unittest.main()
