# SPDX-License-Identifier: AGPL-3.0-only
"""Exact known flattened vent source proof, no generated raw game art."""
import os,re,tempfile,unittest
from pathlib import Path
from PIL import Image,ImageChops,PngImagePlugin
from asset_utils import fingerprint
import vent_composite_hints as hints
ROOT=os.getenv('PRIMERA_ROOT')


class VentCompositeHints(unittest.TestCase):
    def test_global_raw_alias_and_partial_root_veto(self):
        art=Image.new('RGBA',(32,32));art.putpixel((14,14),(50,60,70,255))
        other=art.copy();other.putpixel((14,14),(90,91,92,255))
        keys={fingerprint(a):(a.tobytes(),a.getchannel('A').tobytes()) for a in (art,other)}
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);(root/'icons').mkdir()
            self.assertEqual(hints.unaliased(root,keys,minimum=0),(set(),0))
            (root/'modular_bandastation').mkdir()
            meta=PngImagePlugin.PngInfo();meta.add_text('Description','# BEGIN DMI\nversion = 4.0\n width = 32\n height = 32\nstate = "unrelated"\n dirs = 1\n frames = 1\n# END DMI')
            art.save(root/'modular_bandastation'/'unknown.dmi',format='PNG',pnginfo=meta)
            proven,scanned=hints.unaliased(root,keys,minimum=0)
            self.assertEqual(scanned,1);self.assertEqual(proven,{fingerprint(other)})
            self.assertEqual(hints.unaliased(root,keys,minimum=2),(set(),1))

    @unittest.skipUnless(ROOT,'set PRIMERA_ROOT to exact pinned source asset corpus')
    def test_exact_exterior_owner_table(self):
        header=Path(__file__).with_name('vent_plan_frames.h').read_text(encoding='utf8')
        self.assertEqual(header,hints.plan_header(Path(ROOT)))
        keys=[int(k,16) for k in re.findall(r'0x([0-9a-f]+)ull,',header)]
        self.assertEqual(len(keys),180)
        self.assertEqual(keys,sorted(set(keys)))

    @unittest.skipUnless(ROOT,'set PRIMERA_ROOT to exact pinned source asset corpus')
    def test_actual_known_composites_and_no_other_colors(self):
        root=Path(ROOT);proven=hints.collect(root)
        self.assertEqual(len(proven),528)
        vents=hints._source(root/hints.VENT);pipes=hints._source(root/hints.PIPE)
        def tint(image,color):
            rgb=ImageChops.multiply(image.convert('RGB'),Image.new('RGB',(32,32),color));rgb.putalpha(image.getchannel('A'));return rgb
        for state,cap in [('vent_out','vent_cap'),('scrub_on','scrub_cap')]:
            for d,native in enumerate((2,1,4,8)):
                body=vents[state][0][d];door=vents[cap][0][d];pipe=pipes[f'exposed_{native}_3'][0][0]
                overlay=tint(door,(238,238,238));under=tint(pipe,(238,238,238))
                actual=Image.alpha_composite(body,overlay)
                actual_pipe=Image.alpha_composite(Image.alpha_composite(under,body),overlay)
                self.assertIn(fingerprint(actual),proven);self.assertIn(fingerprint(actual_pipe),proven)
                self.assertNotIn(fingerprint(Image.alpha_composite(body,tint(door,(180,60,230)))),proven)
                self.assertNotIn(fingerprint(body),proven) # raw base uses genuine mesh, not fallback
        if os.getenv('PRIMERA_TEST_GEOMETRY_HEADER'):
            header=Path(os.environ['PRIMERA_TEST_GEOMETRY_HEADER']).read_text()
            block=header.split('geometryHints[] = {',1)[1].split('};',1)[0]
            table={int(k,16):(int(kind),int(axis)) for k,kind,axis in re.findall(r'\{0x([0-9a-f]+)ull,(\d+),(\d+)\}',block)}
            self.assertTrue(all(table.get(key)==(17,0) for key in proven))

if __name__=='__main__':unittest.main()
