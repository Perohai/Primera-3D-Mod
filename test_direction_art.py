# SPDX-License-Identifier: AGPL-3.0-only
"""Source direction-art proofs and backwards-compatible DMI1 records."""
from pathlib import Path
import struct
import tempfile
import unittest
import warnings

from PIL import Image, PngImagePlugin

from asset_utils import fingerprint
from compile_views import collect_views, compile_views, RECORD, SINGLE_ART


def tile(value, size=(2,2)):
    if isinstance(value, tuple):
        return Image.new('RGBA', size, value)
    if value is None:
        return Image.new('RGBA', size, (0,0,0,0))
    return Image.new('RGBA', size, (value,0,0,255))


def key(value, size=(2,2)):
    return (fingerprint(tile(value,size)),*size)


def dmi(path, states, size=(2,2)):
    # states are (name, phases), phase is list of declared directional values.
    # Pillow stores fixture metadata exactly as a DMI text chunk.
    values=[]
    text=f'# BEGIN DMI\nversion = 4.0\n\twidth = {size[0]}\n\theight = {size[1]}\n'
    for name, phases in states:
        dirs=len(phases[0])
        assert all(len(p)==dirs for p in phases)
        text+=f'state = "{name}"\n\tdirs = {dirs}\n\tframes = {len(phases)}\n'
        for phase in phases: values.extend(phase)
    text+='# END DMI\n'
    w,h=size
    im=Image.new('RGBA',(w*len(values),h))
    for i,v in enumerate(values): im.paste(tile(v,size),(i*w,0))
    meta=PngImagePlugin.PngInfo();meta.add_text('Description',text)
    path.parent.mkdir(parents=True,exist_ok=True)
    im.save(path,format='PNG',pnginfo=meta)


class DirectionArtTests(unittest.TestCase):
    def test_every_animation_phase_and_aliases(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            dmi(root/'icons/first.dmi',[
                ('static', [[1]]),
                ('animated_static', [[2],[3]]),
                ('static_cardinal', [[4]*4,[5]*4]),
                ('static_eight', [[6]*8]),
                ('partial', [[7,7,8,None]]),
                # The first phase is identical but the state is directional.
                ('mixed_animation', [[9]*4,[10,11,12,13]]),
                ('alias_of_directional', [[14]]),
                ('alias_of_unknown', [[15]]),
                ('same_bytes_other_size', [[16]]),
                ('blank_all', [[None]*8]),
                ('only_hidden_rgb_diff', [[(4,0,0,0),(8,0,0,0),None,None]]),
            ])
            dmi(root/'modular_bandastation/second.dmi',[
                ('different_directions', [[14,17,18,19]]),
                ('unsupported_dirs', [[15,20]]),
            ])
            # Same raw bytes & same FNV, different true dimensions: a
            # separate match for the runtime texture w/h key.
            dmi(root/'icons/dimensions.dmi',[
                ('directional_different_dimensions', [[16,21,22,23]]),
            ],size=(1,4))
            old_hints,old_data=collect_views(root)
            hints,data,single,stats=collect_views(root,with_art=True)
            self.assertEqual(hints,old_hints)
            self.assertEqual(data,old_data)
            self.assertEqual(single,{key(v) for v in (1,2,3,4,5,6,16)})
            self.assertEqual(stats['alias_veto'],2)
            for v in (7,8,9,10,11,12,13,14,15,17,18,19,20):
                self.assertNotIn(key(v),single)
            self.assertNotIn(key(16,(1,4)),single)
            self.assertTrue(hints[key(7)])
            self.assertNotIn(key(9),hints) # legacy view hints unchanged
            self.assertFalse(hints.keys() & single)
            output=root/'index.bin'
            stats2=compile_views(root,output)
            raw=output.read_bytes();magic,n=struct.unpack_from('<4sI',raw)
            self.assertEqual(magic,b'DMI1')
            self.assertEqual(n,len(hints)+len(single))
            values=list(RECORD.iter_unpack(raw[8:8+n*RECORD.size]))
            self.assertEqual(raw[8+n*RECORD.size:],old_data)
            self.assertEqual(stats2,stats)
            self.assertTrue(all((a[0],a[2],a[3])<(b[0],b[2],b[3]) for a,b in zip(values,values[1:])))
            found={(v[0],v[2],v[3]) for v in values if v[6]==SINGLE_ART and v[1]==v[4]==v[5]==0}
            self.assertEqual(found,single)
            for h,grp,w,hh,dirs,mask,flags in values:
                if (h,w,hh) in hints:
                    self.assertEqual((grp,dirs,mask),hints[h,w,hh])
                    self.assertEqual(flags,0)

    def test_normalized_transparency(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            path=root/'icons/transparent.dmi';path.parent.mkdir()
            # Raw transparent RGB differs but all visible bytes are the same.
            im=Image.new('RGBA',(8,2))
            for i in range(4):
                a=Image.new('RGBA',(2,2),(i*50,10,20,0))
                a.putpixel((0,0),(32,100,80,255))
                im.paste(a,(i*2,0))
            desc='# BEGIN DMI\nversion = 4.0\n\twidth = 2\n\theight = 2\nstate = "same"\n\tdirs = 4\n\tframes = 1\n# END DMI\n'
            png=PngImagePlugin.PngInfo();png.add_text('Description',desc)
            im.save(path,format='PNG',pnginfo=png)
            hints,data,singles,stats=collect_views(root,with_art=True)
            a=Image.new('RGBA',(2,2));a.putpixel((0,0),(32,100,80,255))
            self.assertEqual(singles,{(fingerprint(a),2,2)})
            self.assertFalse(hints)

    def test_only_single_and_legacy_layout(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            dmi(root/'icons/static.dmi',[('static',[[45],[46]])])
            output=root/'index.bin';compile_views(root,output)
            raw=output.read_bytes()
            self.assertEqual(raw[:8],struct.pack('<4sI',b'DMI1',2))
            self.assertEqual(len(raw),8+2*RECORD.size+4)
            for v in RECORD.iter_unpack(raw[8:-4]):
                self.assertEqual((v[1],v[4],v[5],v[6]),(0,0,0,SINGLE_ART))

    def test_malformed_sheet_fail_closed(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            dmi(root/'icons/good.dmi',[('one',[[55]]),('directional',[[56,57,58,None]])])
            Image.new('RGBA',(2,2),(55,0,0,255)).save(root/'icons/broken.dmi',format='PNG')
            with warnings.catch_warnings(record=True) as seen:
                hints,data,singles,stats=collect_views(root,with_art=True)
            self.assertTrue(seen)
            self.assertEqual(stats['incomplete_sheets'],1)
            self.assertFalse(singles)
            self.assertIn(key(56),hints)


if __name__ == '__main__':
    unittest.main()
