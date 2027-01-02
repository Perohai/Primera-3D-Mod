# SPDX-License-Identifier: AGPL-3.0-only
"""Pure QA regression: prove the report can't silently accept missing angles or fallback."""
import contextlib
import csv
import hashlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image, ImageFile

import mannequin_qa as qa


FIELDS = ('case','native','elevation','octant','model','reason','actual_facing','regions','roles',
          'require_model','pick','visible','red','red_largest','blue','blue_largest','green',
          'green_largest','green_top','green_bottom','cyan','cyan_top','cyan_bottom','bbox_top','bbox_bottom')


class MannequinGateTests(unittest.TestCase):
    def fixture(self,where,fixture='diagnostic-arms',policy='complete',role='Headwear',
                native='s',model=True,unsupported=0,limit=0):
        input_dir=where/'inputs';input_dir.mkdir()
        results=where/'results';results.mkdir()
        content=b'MNQ1synthetic-qa-gate-not-rendered-art'
        (input_dir/'mannequin-input.bin').write_bytes(content)
        name=fixture+'-'+native
        layers=[{'icon':'icons/mob/example.dmi','state':'example','phase':0,'role':role}]
        desc={'id':name,'fixture':fixture,'policy':policy,'native_direction':native,'elevations':1,
              'require_model':False,'layers':layers,'omitted_blank':[]}
        manifest={'cases':[desc],'view_count':8,'input_sha256':hashlib.sha256(content).hexdigest(),
                  'profile':role if policy=='profile' else '', 'profile_limit':limit,
                  'profile_counts':{'unsupported_states':unsupported,'registered_states':1}}
        path=input_dir/'mannequin-input.json'
        path.write_text(json.dumps(manifest),encoding='utf-8')
        rows=[]
        for side in range(8):
            row=dict.fromkeys(FIELDS,0)
            row.update(case=name,octant=side,model=int(model),reason=0 if model else 20,
                       actual_facing='snew'.index(native) if model else 255,regions=0x7e,
                       roles=(1<<qa.ROLE_BITS[role]) if model else 0,pick=int(model),visible=1000,
                       red=100,red_largest=100,blue=100,blue_largest=100,
                       green=5 if side==0 else 0,cyan=5 if side==0 else 0,
                       green_top=10,green_bottom=12,cyan_top=10,cyan_bottom=12,bbox_top=1,bbox_bottom=100)
            rows.append(row)
        Image.new('RGB',(qa.CELL_W*8,qa.CELL_H)).save(results/(name+'.bmp'))
        self.write(results,rows)
        return path,results,rows

    @staticmethod
    def write(results,rows):
        with (results/'metrics.tsv').open('w',newline='',encoding='utf-8') as stream:
            writer=csv.DictWriter(stream,FIELDS,delimiter='\t')
            writer.writeheader();writer.writerows(rows)

    def test_missing_duplicate_and_wrong_sheet(self):
        with tempfile.TemporaryDirectory() as temp:
            path,results,rows=self.fixture(Path(temp))
            self.write(results,rows[:-1])
            with self.assertRaisesRegex(ValueError,'Missing/extra'):
                qa.load_results(path,results)
            self.write(results,rows+[rows[0]])
            with self.assertRaisesRegex(ValueError,'Unknown/duplicate'):
                qa.load_results(path,results)
            self.write(results,rows)
            Image.new('RGB',(5,5)).save(results/'diagnostic-arms-s.bmp')
            with self.assertRaisesRegex(ValueError,'Invalid sheet'):
                qa.load_results(path,results)

    def test_incomplete_capture_never_passes_no_sheets(self):
        # Header size alone is insufficient: file transfers can keep a valid
        # BMP header or PNG IHDR but lose part of the actual capture.
        for archive_png in (False,True):
            with self.subTest(archive_png=archive_png), tempfile.TemporaryDirectory() as temp:
                where=Path(temp);path,results,_=self.fixture(where)
                capture=results/'diagnostic-arms-s.bmp'
                if archive_png:
                    saved=results/'lossless-archive'/('diagnostic-arms-s.png')
                    saved.parent.mkdir()
                    with Image.open(capture) as image:image.save(saved)
                    capture.unlink();capture=saved
                original=capture.read_bytes()
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(qa.main(path,results,where/'intact-report',
                                             strict=True,make_sheets=False),0)
                if archive_png:
                    self.assertEqual(original[-8:-4],b'IEND')
                    capture.write_bytes(original[:-12])
                else:
                    capture.write_bytes(original[:len(original)//2])
                # Both damaged files retain the expected header dimensions.
                with Image.open(capture) as image:
                    self.assertEqual(image.size,(qa.CELL_W*8,qa.CELL_H))
                rejected_report=where/'incomplete-report'
                with contextlib.redirect_stdout(io.StringIO()), \
                        self.assertRaisesRegex(ValueError,'Invalid or incomplete rendered sheet: diagnostic-arms-s'):
                    qa.main(path,results,rejected_report,strict=True,make_sheets=False)
                self.assertFalse(rejected_report.exists())

    def test_incomplete_baseline_is_rejected_before_report(self):
        with tempfile.TemporaryDirectory() as temp:
            where=Path(temp)
            before=where/'before';before.mkdir()
            after=where/'after';after.mkdir()
            _,old,_=self.fixture(before)
            path,new,_=self.fixture(after)
            capture=old/'diagnostic-arms-s.bmp'
            raw=capture.read_bytes();capture.write_bytes(raw[:len(raw)//2])
            output=where/'comparison'
            with contextlib.redirect_stdout(io.StringIO()), \
                    self.assertRaisesRegex(ValueError,'Invalid or incomplete rendered sheet: diagnostic-arms-s'):
                qa.main(path,new,output,baseline=old,strict=True,make_sheets=False)
            self.assertFalse(output.exists())

    def test_relaxed_decode_or_wrong_format_is_not_a_capture(self):
        with tempfile.TemporaryDirectory() as temp:
            where=Path(temp);path,results,_=self.fixture(where)
            with patch.object(ImageFile,'LOAD_TRUNCATED_IMAGES',True):
                with self.assertRaisesRegex(ValueError,'Relaxed truncated image'):
                    qa.load_results(path,results)
            target=results/'diagnostic-arms-s.bmp'
            # Pillow guesses format from bytes, but the contract is the
            # actual BMP or a lossless archived PNG, not a renamed JPEG.
            Image.new('RGB',(qa.CELL_W*8,qa.CELL_H)).save(target,format='JPEG')
            with self.assertRaisesRegex(ValueError,'Invalid sheet format'):
                qa.load_results(path,results)

    def test_defects_separate_from_valid_sample_count(self):
        with tempfile.TemporaryDirectory() as temp:
            path,results,rows=self.fixture(Path(temp))
            rows[0]['red_largest']=51;rows[4]['green']=2
            self.write(results,rows)
            config,expected,viewrows=qa.load_results(path,results)
            report=qa.audit(config,expected,viewrows)
            self.assertEqual(report['counts']['camera_views'],8)
            self.assertEqual(len(report['defects']),2)
            self.assertTrue(any('fragmented' in d['issue'] for d in report['defects']))
            self.assertTrue(any('rear' in d['issue'] for d in report['defects']))

    def test_new_profile_fallback_or_unsupported_never_passes_strict(self):
        for model,unsupported,limit in ((False,0,0),(True,1,0),(True,0,1),(True,0,0)):
            with self.subTest(model=model,unsupported=unsupported,limit=limit), tempfile.TemporaryDirectory() as temp:
                where=Path(temp)
                path,results,rows=self.fixture(where,fixture='profile-0000-example',policy='profile',
                                                role='Control',model=model,unsupported=unsupported,limit=limit)
                with contextlib.redirect_stdout(io.StringIO()):
                    exit_code=qa.main(path,results,where/'report',strict_profile=True,make_sheets=False)
                self.assertEqual(exit_code,int(not model or unsupported>0 or limit>0))
                report=json.loads((where/'report'/'report.json').read_text(encoding='utf-8'))
                self.assertEqual(report['counts']['fallback_cases'],int(not model))
                self.assertEqual(len(report['unsupported']),int(not model))

if __name__=='__main__':
    unittest.main()
