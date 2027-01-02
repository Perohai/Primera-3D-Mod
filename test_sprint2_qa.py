# SPDX-License-Identifier: AGPL-3.0-only
import csv
import tempfile
import unittest
from pathlib import Path
from audit_mask_sprint_delta import audit,is_known_messenger
from prepare_bartender_palette_qa import palette_rows


class Sprint2QA(unittest.TestCase):
    def test_buckle_changes_only_one_slot_and_reverts(self):
        p=dict(palette_rows(270102,3))
        self.assertEqual(p['buckle-a'],p['buckle-a-return'])
        self.assertEqual(p['service'],p['service-return'])
        self.assertEqual(p['buckle-a'][:7]+p['buckle-a'][14:],p['buckle-b'][:7]+p['buckle-b'][14:])
        self.assertNotEqual(p['buckle-a'][7:14],p['buckle-b'][7:14])
        self.assertEqual(len(p),13)

    def test_no_similar_id_substitutes_backpack_cohort(self):
        self.assertTrue(is_known_messenger('trial-cards-clown-bag_messenger-f-mask-s'))
        self.assertTrue(is_known_messenger('trial-sexyclown-rainbowclown-bag_clown_messenger-m-mask-s'))
        for s in ('trial-cards-clown-bag_backpack-f-mask-s','trial-cards-clown-bag_messenger-f-mask-n',
                  'trial-joker-clown-bag_messenger-f-mask-s'):
            self.assertFalse(is_known_messenger(s))

    @staticmethod
    def table(path,admissions,wrong_role=False):
        with path.open('w',newline='') as f:
            keys=['case','elevation','octant','model','native','reason','regions','roles','actual_facing','visible','pick']
            w=csv.DictWriter(f,fieldnames=keys,delimiter='\t')
            w.writeheader()
            for name,model in admissions.items():
                for d in range(8):
                    w.writerow(dict(case=name,elevation=0,octant=d,model=model,native=0,reason=0 if model else 21,
                        regions=126 if model else 0,roles=0 if wrong_role else (1<<14),actual_facing=0 if model else 255,
                        visible=100 if model else 0,pick=model))

    def test_equal_aggregate_never_masks_regression(self):
        with tempfile.TemporaryDirectory() as td:
            a,b=Path(td)/'a',Path(td)/'b'
            self.table(a,{'ablate-clown-base-m-s':1,'ablate-clown-bag-m-s':0})
            self.table(b,{'ablate-clown-base-m-s':0,'ablate-clown-bag-m-s':1},wrong_role=True)
            r=audit(a,b,'ablate')
            self.assertEqual(len(r['gains']),1)
            self.assertEqual(len(r['losses']),1)
            self.assertEqual(sum(x[-1]=='Backpack role lost' for x in r['defects']),8)


if __name__=='__main__':unittest.main()
