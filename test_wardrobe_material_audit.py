# SPDX-License-Identifier: AGPL-3.0-only
import csv
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from PIL import Image
from PIL.PngImagePlugin import PngInfo
import prepare_gags_qa
import wardrobe_material_audit as audit


def frame(*pixels):
    raw = bytearray(4096)
    for i, rgba in enumerate(pixels):
        raw[i*4:i*4+4] = bytes(rgba)
    return bytes(raw)


class MaterialAuditTests(unittest.TestCase):
    def test_partition_counts_partial_alpha_and_observed_palette(self):
        a=frame((1,2,3,255),(1,2,3,127),(1,2,3,80),(5,6,7,255),(0,0,0,0),(1,2,3,255))
        b=frame((1,2,3,255),(3,2,1,127),(1,2,3,81),(8,9,10,255),(0,0,0,0),(4,5,6,255))
        counts=audit.split_pixels([a,b,a], {bytes((1,2,3)), bytes((3,2,1))})
        self.assertEqual((counts['exact_visible'],counts['exact_clear'],
            counts['same_alpha_different_rgb'],counts['uncertain_alpha']), (1,1019,3,1))
        self.assertEqual((counts['rgb_options_all_observed'],counts['rgb_options_some_observed'],
            counts['rgb_options_none_observed']), (1,1,1))
        self.assertEqual(counts['alternatives'], 2)
        with self.assertRaises(ValueError): audit.split_pixels([], set())
        with self.assertRaises(ValueError): audit.split_pixels([b'x'], set())

    def test_end_to_end_nonmatching_source_must_be_pinned(self):
        with TemporaryDirectory() as folder:
            root=Path(folder)
            def git(*args):
                return subprocess.check_output(['git','-C',str(root),*args],text=True).strip()
            git('init','-q')
            native=frame((3,5,7,255))
            blue=frame((1,1,255,255))
            def write_dmi(icon,frames):
                name=root/icon; name.parent.mkdir(parents=True,exist_ok=True)
                im=Image.new('RGBA',(32*len(frames),32))
                for n,art in enumerate(frames):
                    im.paste(Image.frombytes('RGBA',(32,32),art),(n*32,0))
                meta=PngInfo()
                meta.add_text('Description','# BEGIN DMI\nversion = 4.0\nwidth = 32\nheight = 32\n'
                             f'state = "example"\n dirs = {len(frames)}\n frames = 1\n# END DMI')
                im.save(name, format='PNG', pnginfo=meta)
            worn='icons/mob/clothing/suits/test.dmi'
            other='icons/obj/example.dmi'
            spare='icons/obj/nonmatching.dmi'
            write_dmi(worn,[native,blue,blue,blue])
            write_dmi(other,[native])
            write_dmi(spare,[frame((9,9,9,255))])
            git('add','icons')
            git('-c','user.email=fixture@example.invalid','-c','user.name=Fixture','commit','-qm','fixture')
            pin=git('rev-parse','HEAD')
            item=dict(icon=worn,state='example',phase=0,direction='s',role='Outer',status='model',
                      raw_hash=audit.hash32(native),alias_count=2,cross_role_alias_count=1,
                      alpha_ambiguity=0,rgb_only_ambiguity=1,borrowed_sides='',
                      issues='n:unproven_alternate_or_side_texture')
            source=root/'audit.csv'
            def write_rows():
                with source.open('w',newline='') as f:
                    w=csv.DictWriter(f,item);w.writeheader();w.writerow(item)
            write_rows()
            with patch.object(audit,'PIN',pin), patch.object(prepare_gags_qa,'PIN',pin):
                out=root/'out'
                self.assertEqual(audit.main([str(root),str(root),str(out),'--shortlist',str(source)]),0)
                group=json.loads((out/'groups.json').read_text())[0]
                self.assertEqual(group['alias_count'],2)
                self.assertEqual(group['sides']['n']['alternatives'],2)
                self.assertEqual(group['sides']['n']['role_only_alternatives'],1)
                self.assertEqual(group['sides']['n']['same_alpha_different_rgb'],1)
                with (out/'unmarked.csv').open() as f:
                    self.assertEqual(list(csv.DictReader(f))[0]['only_cross_role_disagrees'],'n')
                item['alias_count']=1
                write_rows()
                self.assertEqual(audit.main([str(root),str(root),str(root/'bad-csv'),'--shortlist',str(source)]),1)
                write_dmi(spare,[frame((0,5,5,127))])
                with self.assertRaisesRegex(ValueError,'does not match pinned'):
                    audit.verify_corpus(root,root)
                (root/other).unlink()
                with self.assertRaisesRegex(ValueError,'inventory differs'): audit.verify_corpus(root,root)

    def test_incompatible_native_or_unproved_role_rejected(self):
        blank=bytes(4096); raw=frame((0,1,2,255))
        with self.assertRaisesRegex(ValueError,'incoming'):
            audit.analyze_key(raw,0,'Outer',[({'role':'Outer'},(blank,raw,raw,raw))])
        with self.assertRaisesRegex(ValueError,'same-role'):
            audit.analyze_key(raw,0,'Outer',[({'role':'Unknown'},(raw,raw,raw,raw))])


if __name__=='__main__':
    unittest.main()
