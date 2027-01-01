# SPDX-License-Identifier: AGPL-3.0-only
"""Exact source-lock and geometry contour audit for the reviewed coffeehouse cut."""
import hashlib
import os
import re
import unittest
from pathlib import Path

from asset_utils import fingerprint
from hair_eye_cover import STOCK, PIN, _selected, _normalized, exclusive
from test_hair_eye_cover import semantic_table

ROOT = os.getenv('PRIMERA_ROOT')
HEADER = Path('character_hair.h')
STATE = 'hair_coffeehouse'
KEYS = (0xa15f9dded42fdfe5, 0x75e57aac936fc05d,
        0xa431ca937a37446a, 0xb168adcd4f655552)


@unittest.skipUnless(ROOT and Path('character_layers.generated.h').is_file(),
                     'set PRIMERA_ROOT and exact character metadata')
class CoffeehouseSource(unittest.TestCase):
    def test_exact_complete_shape_and_exclusivity(self):
        root = Path(ROOT)
        path = root/STOCK
        self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(), PIN[STOCK])
        frames = _selected(path,{STATE})[STATE]
        self.assertEqual(tuple(fingerprint(f) for f in frames), KEYS)
        header = HEADER.read_text(encoding='ascii')
        keys = header.split('coffeehouseFrames{{',1)[1].split('}}',1)[0]
        self.assertEqual(tuple(int(k,16) for k in re.findall(r'0x([0-9a-f]+)ull',keys)),KEYS)
        table = semantic_table(Path('character_layers.generated.h'))
        for side,key in enumerate(KEYS):
            self.assertEqual(table[key],(('Hair','None'),1<<side,KEYS))
        # Independent full raw DMI alias proof, normalized exact RGBA. All
        # four raw keys match this sole source/state/phase/native cardinal.
        proof = {key:((key,),frame.getchannel('A').tobytes(),_normalized(frame),
                      {(STOCK,STATE,0,side,4,1)})
                 for side,(key,frame) in enumerate(zip(KEYS,frames))}
        observed,scanned = exclusive(root,proof)
        self.assertEqual(set(observed),set(KEYS))
        self.assertGreaterEqual(scanned,207813)

        # Derive actual half-open row intervals and signed contour directly
        # from native alpha; production constants must equal that source.
        real_bounds = []
        for y in range(32):
            by_side = []
            for frame in frames:
                visible = [x for x in range(32) if frame.getpixel((x,y))[3]]
                by_side.append((min(visible),max(visible)+1) if visible else (0,0))
            if y not in range(1,10):
                self.assertFalse(any(r>l for l,r in by_side))
            else:
                real_bounds.extend(by_side)
        bounds = header.split('coffeehouseBounds[9][4][2] = {',1)[1].split('};',1)[0]
        self.assertEqual([(int(l),int(r)) for l,r in re.findall(r'\{(\d+),(\d+)\}',bounds)],
                         real_bounds)
        real_rings = []
        for y in range(1,10):
            south,north,east,west = real_bounds[(y-1)*4:y*4]
            width = max(max(15.5-l,r-15.5) for l,r in (south,north) if r>l)
            rear = max(16.5-east[0],west[1]-15.5)
            front = max(east[1]-16.5,15.5-west[0])
            real_rings.append((y+.5,width,rear,front))
        rings = header.split('coffeehouseRings[] = {',1)[1].split('};',1)[0]
        actual = [tuple(float(v.strip().rstrip('f')) for v in row.split(','))
                  for row in re.findall(r'\{([^{}]+)\}',rings)]
        self.assertEqual(actual,real_rings)
        print(f'Coffeehouse: 4 globally exclusive raw views, {scanned} native frames; 36 actual row bounds and 9 contour rings exact.')


if __name__ == '__main__':
    unittest.main()
