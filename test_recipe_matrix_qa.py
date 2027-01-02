# SPDX-License-Identifier: AGPL-3.0-only
import unittest
from pathlib import Path
from prepare_recipe_matrix_qa import variant_rows,change_slot,changed_mask,load_plan


class GeneralRecipeQA(unittest.TestCase):
    def test_palette_return_and_literal_slot_transition(self):
        authored='#575757#3e3e3e#75634f'
        rows=dict(variant_rows(dict(native=authored,channels=3)))
        self.assertEqual(rows['native'],rows['native-return'])
        self.assertEqual(len(rows['near']),21)
        self.assertEqual(change_slot(authored,1,'#65b8e5'),'#575757#65b8e5#75634f')
        self.assertNotEqual(rows['blue'],rows['near'])

    def test_hidden_side_mask_represents_only_diff_views(self):
        self.assertEqual(changed_mask(['a','b','c','d'],['z','b','y','d']),5)

    def test_plan_preserves_distinct_18_states_and_deferred_controls(self):
        p=load_plan(Path(__file__).resolve().with_name('tests')/'recipe_matrix_stage4.json')
        self.assertEqual(len(p['recipes']),18)
        self.assertEqual(len({(r['config'],r['state'])for r in p['recipes']}),18)
        self.assertTrue({'trenchcoat','trenchcoat-t','jacket-oversized','fancy-coat','sneakers-chained'} <= {r['id']for r in p['recipes']})
        self.assertEqual({r['role'] for r in p['recipes']},{'Uniform','Outer','Shoes'})

if __name__=='__main__':unittest.main()
