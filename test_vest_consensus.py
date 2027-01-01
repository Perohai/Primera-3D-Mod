# SPDX-License-Identifier: AGPL-3.0-only
"""Exact-alpha neutral vest and glove proofs. --assets-root checks pinned DMI."""
import argparse
import re
from tempfile import TemporaryDirectory
from pathlib import Path
import unittest

import compile_vest_consensus as v

ASSETS=None


def frame(*pixels):
    raw=bytearray(4096)
    for i,r,g,b,a in pixels:
        raw[4*i:4*i+4]=bytes((r,g,b,a))
    return bytes(raw)


class VestConsensusTests(unittest.TestCase):
    def test_only_observed_neutral_replaces_uncertain_accent(self):
        a=frame((3,19,18,20,255),(7,37,36,38,255))
        b=frame((3,89,26,42,255),(7,37,36,38,255))
        seen=frame((30,19,18,20,255),(31,37,36,38,255))
        self.assertEqual(v.derive_neutral(a,b,seen),a)

    def test_no_guessed_alpha_or_colour(self):
        a=frame((3,19,18,20,255))
        b=frame((4,19,18,20,255))
        seen=frame((30,19,18,20,255))
        self.assertIsNone(v.derive_neutral(a,b,seen))
        b=frame((3,89,26,42,255))
        self.assertIsNone(v.derive_neutral(a,b,frame((2,10,10,10,255))))
        self.assertIsNone(v.derive_neutral(a,b,frame((2,19,18,20,255),(4,89,26,42,255))))

    def test_no_synthetic_frame_when_consensus_not_existing_art(self):
        a=frame((3,19,18,20,255),(6,89,26,42,255))
        b=frame((3,89,26,42,255),(6,37,36,38,255))
        seen=frame((30,19,18,20,255),(31,37,36,38,255))
        self.assertIsNone(v.derive_neutral(a,b,seen))

    def test_glove_selects_only_unique_whole_authored_pattern(self):
        a=frame((3,19,18,20,255),(6,37,36,38,255))
        b=frame((3,37,36,38,255),(6,89,26,42,255))
        seen=frame((30,19,18,20,255),(31,37,36,38,255))
        # At texel 3 both choices are observed; at texel 6 only one
        # complete authored pattern is supported by the current palette.
        self.assertIsNone(v.derive_neutral(a,b,seen))
        self.assertEqual(v.derive_neutral_glove(a,b,seen),a)
        both=seen[:4*32]+bytes((89,26,42,255))+seen[4*33:]
        self.assertIsNone(v.derive_neutral_glove(a,b,both))
        self.assertIsNone(v.derive_neutral_glove(a,frame((3,19,18,20,255)),seen))
        self.assertIsNone(v.derive_neutral_glove(a,b,frame((30,19,18,20,127))))
        self.assertEqual(v.derive_neutral_glove(a,a,seen),a)

    def test_missing_guard_disables_proof(self):
        with TemporaryDirectory() as tmp:
            root=Path(tmp)
            self.assertEqual(v.collect_vest_consensus(root,{}),())
            self.assertEqual(v.collect_glove_consensus(root,{}),())
            output=root/'table.h'
            output.write_text('// base\n')
            v.write_vest_consensus(output)
            self.assertIn('neutralVestViews[][5] = {{0,0,0,0,0},',output.read_text())
            v.write_glove_consensus(output)
            self.assertIn('neutralGloveViews[][6] = {{0,0,0,0,0,0},', output.read_text())

    @unittest.skipIf(ASSETS is None,'requires explicit --assets-root')
    def test_pinned_vest_alias(self):
        self.check_pinned()

    @unittest.skipIf(ASSETS is None,'requires explicit --assets-root')
    def test_pinned_glove_alias(self):
        self.check_pinned_glove()

    def current_table(self):
        # Use current actual character catalog. The exact underlying group
        # MUST still be ambiguous; consensus is separate color provenance.
        src=Path(__file__).with_name('character_layers.generated.h').read_text()
        groups=[(0,)*4]+[tuple(int(x,16) for x in re.findall(r'0x([0-9a-f]+)ull',line))
                for line in src.splitlines()
                if re.fullmatch(r'\{0x[0-9a-f]+ull,0x[0-9a-f]+ull,0x[0-9a-f]+ull,0x[0-9a-f]+ull\},',line)]
        table={int(h,16):((role,reg),int(mask),groups[int(group)])
               for h,role,reg,mask,group in re.findall(
                   r'\{0x([0-9a-f]+)ull,\{Role::(\w+),Region::(\w+),(\d+),(\d+)\}\}',src)}
        return table

    def check_pinned(self):
        self.assertEqual(v.collect_vest_consensus(ASSETS,self.current_table()),(
            (0x1d443435701c1a04,(0xf55f13173dea38b1,0x128a149a839cc3c3,
                                  0x1d443435701c1a04,0x3df091d93c8ac83c)),))


    def check_pinned_glove(self):
        table=self.current_table()
        self.assertEqual(v.collect_glove_consensus(ASSETS,table),(
            (0x7e7d3045ace43115,1,(0x7e7d3045ace43115,0x7e7d3045ace43115,
                                   0xe06223ce0fb9f20f,0xbe78518d8ff17f9f)),))
        # A wrong role/mask drops the entire proof instead of treating any
        # matching pixels as evidence for the target ordinary glove.
        table[v.GLOVE_RECEIVED]=(('Outer','None'),3,(v.UNKNOWN,v.GLOVE_RECEIVED,v.UNKNOWN,v.UNKNOWN))
        self.assertEqual(v.collect_glove_consensus(ASSETS,table),())


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root',type=Path)
    args,rest=parser.parse_known_args()
    ASSETS=args.assets_root
    if ASSETS is not None:
        VestConsensusTests.test_pinned_vest_alias=VestConsensusTests.check_pinned
        VestConsensusTests.test_pinned_glove_alias=VestConsensusTests.check_pinned_glove
    unittest.main(argv=['test_vest_consensus.py',*rest])
