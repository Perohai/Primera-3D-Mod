# SPDX-License-Identifier: AGPL-3.0-only
"""Exact-alpha neutral vest proof. Optional --assets-root checks pinned DMI."""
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

    def test_missing_guard_disables_proof(self):
        with TemporaryDirectory() as tmp:
            root=Path(tmp)
            self.assertEqual(v.collect_vest_consensus(root,{}),())
            output=root/'table.h'
            output.write_text('// base\n')
            v.write_vest_consensus(output)
            self.assertIn('neutralVestViews[][5] = {{0,0,0,0,0},',output.read_text())

    @unittest.skipIf(ASSETS is None,'requires explicit --assets-root')
    def test_pinned_vest_alias(self):
        self.check_pinned()

    def check_pinned(self):
        # Use current actual character catalog. The exact underlying group
        # MUST still be ambiguous; consensus is separate color provenance.
        src=Path(__file__).with_name('character_layers.generated.h').read_text()
        groups=[(0,)*4]+[tuple(int(x,16) for x in re.findall(r'0x([0-9a-f]+)ull',line))
                for line in src.splitlines()
                if re.fullmatch(r'\{0x[0-9a-f]+ull,0x[0-9a-f]+ull,0x[0-9a-f]+ull,0x[0-9a-f]+ull\},',line)]
        table={int(h,16):((role,reg),int(mask),groups[int(group)])
               for h,role,reg,mask,group in re.findall(
                   r'\{0x([0-9a-f]+)ull,\{Role::(\w+),Region::(\w+),(\d+),(\d+)\}\}',src)}
        self.assertEqual(v.collect_vest_consensus(ASSETS,table),(
            (0x1d443435701c1a04,(0xf55f13173dea38b1,0x128a149a839cc3c3,
                                  0x1d443435701c1a04,0x3df091d93c8ac83c)),))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root',type=Path)
    args,rest=parser.parse_known_args()
    ASSETS=args.assets_root
    if ASSETS is not None:
        VestConsensusTests.test_pinned_vest_alias=VestConsensusTests.check_pinned
    unittest.main(argv=['test_vest_consensus.py',*rest])
