# SPDX-License-Identifier: AGPL-3.0-only
"""Small no-assets unit contract; the real pinned pixel oracle is the CLI."""
import unittest
from prepare_fit_palette_qa import palette_rows, changed, FAMILIES


class FitPaletteFixture(unittest.TestCase):
    def test_hidden_slot_transitions_differ_in_only_the_named_channel(self):
        for fam,slots in [('jeans',(1,)),('labcoat',(2,4))]:
            rows=dict(palette_rows(fam,FAMILIES[fam][4],270103,2))
            for s in slots:
                a,b=rows[f'slot{s}-a'],rows[f'slot{s}-b']
                self.assertEqual(a,rows[f'slot{s}-a-return'])
                self.assertNotEqual(a[(s-1)*7:s*7],b[(s-1)*7:s*7])
                self.assertEqual(a[:(s-1)*7]+a[s*7:],b[:(s-1)*7]+b[s*7:])
        self.assertEqual(FAMILIES['skirt'][5],'female_top')
        self.assertEqual(FAMILIES['jumpsuit'][5],'female_full')
        self.assertIsNone(FAMILIES['jeans'][5])

    def test_four_cardinal_footprints_are_distinct_from_changed_components(self):
        a=bytes([0,0,0,0])*1024
        b=bytes([20,40,60,255])+a[4:]
        self.assertEqual(changed([a,a,a,a],[b,a,b,a]),[1,0,1,0])


if __name__=='__main__':unittest.main()
