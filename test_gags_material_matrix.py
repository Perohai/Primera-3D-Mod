# SPDX-License-Identifier: AGPL-3.0-only
import json
import tempfile
import unittest
from pathlib import Path
from gags_material_matrix import FAMILIES, compare, parse_rows, pilot_contract, variants


class MaterialQAContract(unittest.TestCase):
    def test_player_colour_and_back_slot_are_independent(self):
        family=FAMILIES['labcoat']
        v=dict(variants('labcoat',family[-1],family[-2]))
        self.assertEqual(v['grey'],v['grey-return'])
        self.assertEqual(v['back-a'],v['back-a-return'])
        self.assertEqual(v['back-a'][:3],v['back-b'][:3])
        self.assertNotEqual(v['back-a'][3],v['back-b'][3])
        for i,label in enumerate(('grey','near','blue')):
            self.assertEqual(v[label][0],('#b3b3b3','#b3b3b4','#65b8e5')[i])

    def test_absent_duplicate_or_unknown_receipts_never_become_fallbacks(self):
        for actual in (['a'],['a','a'],['a','x']):
            with self.assertRaises(ValueError):
                parse_rows(actual,lambda name:name,{'a','b'})

    def test_all_fallback_cannot_pass_new_pilot_gate(self):
        no={'accepted':0,'recipe':0,'material_sides':0}
        ctx={'family':'sneakers','fit':'f','variant':'near','direction':2}
        self.assertIsNotNone(pilot_contract(ctx,no))
        ctx['family']='labcoat'
        self.assertIsNotNone(pilot_contract(ctx,no))
        self.assertIsNone(pilot_contract(ctx,dict(no,recipe=1,material_sides=13)))

    @staticmethod
    def report(good):
        return dict(suite='cpu-matcher',source_sha256='example-raw',mannequin_sha256='example-body',counts={},defects=[],
                    cases={k:{'accepted':int(k in good)} for k in ('a','b')})

    def test_equal_totals_still_report_a_gain_and_a_loss(self):
        with tempfile.TemporaryDirectory() as td:
            d=Path(td);old=d/'old';new=d/'new';delta=d/'delta'
            old.write_text(json.dumps(self.report({'a'})));new.write_text(json.dumps(self.report({'b'})))
            compare(old,new,delta);r=json.loads(delta.read_text())
            self.assertEqual(r['gained'],['b']);self.assertEqual(r['lost'],['a'])
            data=self.report({'b'});data['source_sha256']='different';new.write_text(json.dumps(data))
            with self.assertRaisesRegex(ValueError,'different receipts'):
                compare(old,new,d/'not-written')
            self.assertFalse((d/'not-written').exists())


if __name__=='__main__':unittest.main()
