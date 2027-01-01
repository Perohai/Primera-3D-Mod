# SPDX-License-Identifier: AGPL-3.0-only
"""Unit tests and optional local replay for the map and source-art audits."""
import json
import os
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

from inventory_world_objects import PIN, atom_parts, map_count, run
from verify_object_roster import verify, resources

ROOT = Path(__file__).resolve().parent
SAMPLE = '''"aa" = (/obj/item/folder{desc = "a,b"; a = list(1,2)},/turf/a,/area/b)
"ab" = (/obj/item/folder{icon = 'icons/a.dmi'; icon_state = "red"},/obj/item/pen,/turf/a,/area/b)
(1,1,1) = {"
aaab
abaa
"}
(1,1,2) = {"
ab
"}
'''


class ObjectInventoryTests(unittest.TestCase):
    def test_placements_overrides_and_multiple_z(self):
        objects, tiles, entries = map_count(SAMPLE)
        self.assertEqual((tiles, entries), (5, 2))
        self.assertEqual(objects, {('/obj/item/folder', '', None): 2,
                                   ('/obj/item/folder', 'icons/a.dmi', 'red'): 3,
                                   ('/obj/item/pen', '', None): 3})
        self.assertEqual(len(atom_parts(r'/obj/a{desc="x\",y"},/obj/b')), 2)

    def test_invalid_inputs_cannot_publish_partial_counts(self):
        for data in (SAMPLE.replace('aaab', 'aabb'), SAMPLE.replace('aaab', 'aaa'),
                     SAMPLE.replace('"ab"', '"aa"'), SAMPLE.rstrip()[:-1],
                     SAMPLE.replace('list(1,2)', 'list(1,2')):
            with self.assertRaises(ValueError):
                map_count(data)

    def test_separate_map_sets(self):
        def fake_blob(repo, pin, path):
            if path.endswith('.json'):
                return json.dumps({'map_path': 'm', 'map_file': Path(path).stem+'.dmm'})
            return SAMPLE
        with tempfile.TemporaryDirectory() as tmp, patch('inventory_world_objects.blob', fake_blob):
            folder = Path(tmp)/'out'
            run(Path(tmp), PIN, folder)
            data = json.loads((folder/'map-type-counts.json').read_text())
            folder_row, pen = data['rows']
            self.assertEqual((folder_row['placed_selectable_8'],folder_row['placed_10']), (40,50))
            self.assertEqual(folder_row['explicit_visual_override_10'], 30)
            self.assertEqual(pen['placed_selectable_8'], 24)
            with self.assertRaises(FileExistsError):
                run(Path(tmp), PIN, folder)
            with self.assertRaises(ValueError):
                run(Path(tmp), 'HEAD', Path(tmp)/'new')

    def test_incomplete_resource_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            for raw in (b'', struct.pack('<4sII',b'MDL1',1,2),struct.pack('<4sII',b'bad!',0,0)):
                (Path(tmp)/'structures.generated.bin').write_bytes(raw)
                with self.assertRaises(ValueError):
                    resources(Path(tmp))

    @unittest.skipUnless(os.getenv('PRIMERA_ROOT') and os.getenv('PRIMERA_MAP_SUMMARY'),
                         'set PRIMERA_ROOT and PRIMERA_MAP_SUMMARY after resource generation')
    def test_pinned_roster_and_art(self):
        assets=Path(os.environ['PRIMERA_ROOT'])
        summary=Path(os.environ['PRIMERA_MAP_SUMMARY'])
        roster=ROOT/'tests/world_object_roster.json'
        with tempfile.TemporaryDirectory() as tmp:
            result=Path(tmp)/'result.json'
            verify(ROOT,assets,roster,summary,result)
            report=json.loads(result.read_text(encoding='utf8'))
            self.assertEqual(report['pin'],PIN)
            self.assertEqual((report['families'],report['distinct_type_paths'],report['source_state_rows']),
                             (13,27,30))
            rows={r['state']:r for r in report['rows']}
            self.assertEqual(rows['pen']['map_occurrences_8'],516)
            self.assertEqual(rows['intercom']['covered_path_occurrences_8'],1869)
            self.assertEqual(rows['laptop']['verified_frames'],rows['laptop-off']['verified_frames'])
            bad=json.loads(roster.read_text(encoding='utf8'))
            bad['rows'][0]['source_sha256']='0'*64
            draft=Path(tmp)/'bad.json'
            draft.write_text(json.dumps(bad))
            with self.assertRaisesRegex(ValueError,'Source SHA mismatch'):
                verify(ROOT,assets,draft,summary,Path(tmp)/'reject.json')


if __name__=='__main__':
    unittest.main()
