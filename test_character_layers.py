# SPDX-License-Identifier: AGPL-3.0-only
"""Regression tests for on-mob source matching. Test sprites are synthetic, not game artwork."""
from pathlib import Path
import os
import re
import tempfile
import unittest

from PIL import Image, PngImagePlugin

from asset_utils import fingerprint
from compile_character_layers import UNKNOWN_VIEW, collect, family, frames, merge, write_table


def fixture(root, rel, states, size=32):
    # states is [(name, [direction/frame images])]. A single image is a directionless state.
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    sheet = Image.new('RGBA', (size * sum(len(arts) for _, arts in states), size))
    metadata = ['# BEGIN DMI', 'version = 4.0', f' width = {size}', f' height = {size}']
    i = 0
    for name, arts in states:
        metadata += [f'state = "{name}"', f' dirs = {len(arts)}', ' frames = 1']
        for art in arts:
            sheet.paste(art, (i*size, 0))
            i += 1
    metadata.append('# END DMI')
    info = PngImagePlugin.PngInfo()
    info.add_text('Description', '\n'.join(metadata))
    sheet.save(path, format='PNG', pnginfo=info)
    return path


def tile(red, hidden=0, size=32):
    im = Image.new('RGBA', (size, size), (hidden, hidden, hidden, 0))
    im.putpixel((3, 5), (red, 190, 20, 255))
    return im


class SourceHints(unittest.TestCase):
    def test_body_and_views(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            s, n, e = map(tile, (8, 9, 10))
            blank = Image.new('RGBA', (32, 32), (240, 1, 5, 0))
            fixture(root, 'icons/mob/human/bodyparts_greyscale.dmi', [
                ('human_chest_m', [s, n, e, blank]),
                ('slime_chest_f', [tile(14)])])
            table = collect(root)
            h = [fingerprint(im) for im in (s, n, e)]
            self.assertEqual(table[h[0]], (('Body', 'Chest'), 1, tuple(h + [0])))
            self.assertEqual(table[h[2]][1], 4)  # native E, not camera-relative
            self.assertNotIn(fingerprint(blank), table)
            self.assertNotIn(fingerprint(tile(14)), table)

    def test_age_gender_alias_and_slot_veto(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            # The same front head does not authorize choosing a gender-specific side.
            s, n, e, w, e2, w2 = [tile(i) for i in range(6)]
            fixture(root, 'icons/mob/human/bodyparts_greyscale.dmi',
                    [('human_head_m', [s, n, e, w]), ('human_head_f', [s, n, e2, w2])])
            # Conflicting semantic use is never resolved by filename/traversal order.
            fixture(root, 'icons/mob/clothing/suits/armor.dmi', [('armor', [tile(52, 27)])])
            fixture(root, 'icons/mob/clothing/head/hats.dmi', [('helmet', [tile(52, 3)])])
            fixture(root, 'icons/obj/clothing/misc.dmi', [('inv', [tile(87)])])
            table = collect(root)
            base = table[fingerprint(s)]
            self.assertEqual(base, (('Body','Head'), 1,
                                    (fingerprint(s), fingerprint(n), UNKNOWN_VIEW, UNKNOWN_VIEW)))
            self.assertNotIn(fingerprint(tile(52)), table)
            self.assertNotIn(fingerprint(tile(87)), table)
            self.assertEqual(family('icons/mob/inhands/tools_lefthand.dmi'), 'Overlay')

    def test_transparency_and_one_direction(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            src = tile(71)
            fixture(root, 'modular_bandastation/objects/icons/mob/clothing/gloves.dmi',
                    [('glove', [src])])
            unknown = fixture(root, 'icons/mob/clothing/under/large.dmi',
                              [('shirt', [tile(83, size=64)])], size=64)
            table = collect(root)
            h = fingerprint(src)
            self.assertEqual(table[h], (('Gloves','None'), 255, (h,h,h,h)))
            self.assertFalse(list(frames(unknown)))
            p, q = root/'table1.h', root/'table2.h'
            write_table(table,p); write_table(dict(reversed(list(table.items()))),q)
            self.assertEqual(p.read_bytes(), q.read_bytes())
            self.assertIn(f'0x{h:016x}ull'.encode(), p.read_bytes())

    def test_conflict_stays_vetoed(self):
        a, b = ('Uniform', 'None'), ('Shoes', 'None')
        for first, second in ((a,b),(b,a),(None,a),(a,None)):
            table = {}
            for label in [first, second, a]:
                merge(table, 12, label, 1, (12, 13, 14, 15))
            self.assertIsNone(table[12])


class PinnedSources(unittest.TestCase):
    """Optional: samples must survive ambiguity resolution against the *complete* live asset tree."""

    @unittest.skipUnless(os.environ.get('PRIMERA_ROOT') and
                         Path(__file__).with_name('character_layers.generated.h').is_file(),
                         'set PRIMERA_ROOT and generate the full catalogue for real-art coverage')
    def test_pinned_human_and_equipment(self):
        root = Path(os.environ['PRIMERA_ROOT'])
        generated = Path(__file__).with_name('character_layers.generated.h').read_text(encoding='ascii')
        table = {int(k,16): (r,b,int(m)) for k,r,b,m in re.findall(
            r'\{0x([0-9a-f]+)ull,\{Role::(\w+),Region::(\w+),(\d+),\d+\}', generated)}
        cases = (
            ('icons/mob/human/bodyparts_greyscale.dmi',
             dict(human_chest_m='Body', human_chest_f='Body', human_head_m='Body', human_head_f='Body',
                  human_l_arm='Body', human_r_arm='Body', human_l_leg='Body', human_r_leg='Body')),
            ('icons/mob/human/human_face.dmi',
             dict(hair_a='Detail', hair_long='Detail', facial_watson='Detail', lips_lipstick='Detail')),
            ('icons/mob/clothing/under/engineering.dmi', {'engine':'Uniform'}),
            ('icons/mob/clothing/suits/labcoat.dmi', {'labcoat':'Outer'}),
            ('icons/mob/clothing/feet.dmi', {'sneakers_back':'Shoes'}),
            ('icons/mob/clothing/hands.dmi', {'latex':'Gloves'}),
            ('icons/mob/clothing/head/hats.dmi', {'tophat':'Headwear'}),
        )
        for rel, states in cases:
            seen = set()
            for state, art in frames(root/rel):
                if state not in states:
                    continue
                with self.subTest(rel=rel,state=state):
                    self.assertEqual(len(art),4)
                    self.assertTrue(any(art))
                    for side, h in enumerate(art):
                        if h:  # no mesh or texture is invented for a blank DMI side
                            self.assertEqual(table[h][0], states[state])
                            self.assertTrue(table[h][2] & (1 << side))
                seen.add(state)
            self.assertEqual(seen, states.keys())
        # The lateral eye pixel is also a 'glasses' emote. Never treat that fact as proof
        # of a humanoid/garment; the renderer can project the received tiny mark only.
        eyes = dict(frames(root/'icons/mob/human/human_eyes.dmi'))
        for state, conflicting in [('eyes_l',2), ('eyes_r',3)]:
            art = eyes[state]
            self.assertEqual(table[art[0]][0], 'Detail')
            self.assertEqual(art[1], 0)
            self.assertNotIn(art[conflicting], table)


if __name__ == '__main__':
    unittest.main()
