# SPDX-License-Identifier: AGPL-3.0-only
"""Regression tests for on-mob source matching. Test sprites are synthetic, not game artwork."""
from pathlib import Path
import os
import re
import tempfile
import unittest

from PIL import Image, PngImagePlugin

from asset_utils import fingerprint
from compile_character_layers import (UNKNOWN_VIEW, collect, collect_large_overlays,
                                      family, frames, merge, write_table)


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
    def test_rear_headwear_exact_corpus_mandatory(self):
        # Synthetic one-sheet proof, deliberately replace all pinned constants
        # only inside this test. No source DMI or other game asset required.
        import hashlib
        from unittest.mock import patch
        import compile_character_layers as c
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); rel='icons/mob/clothing/head/test.dmi'
            rear=tile(17); first=[tile(11),rear,tile(12),tile(13)]
            second=[tile(21),rear,tile(22),tile(23)]
            p=fixture(root,rel,[('visor_a',first),('visor_b',second)])
            proof=tuple(tuple(fingerprint(im) for im in variants)
                        for variants in (first,second))
            data=p.read_bytes();blob=hashlib.sha1(f'blob {len(data)}\0'.encode()+data).hexdigest()
            pin=hashlib.sha256(rel.encode()+b'\0'+f'{blob}:{len(data)}'.encode()+b'\n').hexdigest()
            table=c.collect(root)
            with patch.multiple(c,REAR_HEADWEAR_CORPUS_SHA=pin,REAR_HEADWEAR_CORPUS_COUNT=1,
                                REAR_HEADWEAR_SOURCES=((rel,'visor_a','visor_b',proof),)):
                row=(proof[0][1],*proof[0],*proof[1])
                self.assertEqual(c.collect_rear_headwear(root,table),(row,))
                # Incompatible semantic source cannot use a positive corpus pin.
                wrong=dict(table);wrong[row[0]]=(('Detail','None'),2,(0,)*4)
                self.assertEqual(c.collect_rear_headwear(root,wrong),())
                # Same source, same count, even a single changed byte disables.
                p.write_bytes(data+b'X')
                self.assertEqual(c.collect_rear_headwear(root,table),())
                p.unlink()
                self.assertEqual(c.collect_rear_headwear(root,table),())
                p.write_bytes(data)
                extra=p.with_name('unreviewed.dmi')
                extra.write_bytes(data)
                self.assertEqual(c.collect_rear_headwear(root,table),())
                extra.unlink()
                self.assertEqual(c.collect_rear_headwear(root,table),(row,))

    def test_rear_outer_requires_exact_source_namespace(self):
        from unittest.mock import patch
        import compile_character_layers as c
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);rel='icons/mob/clothing/suits/jacket.dmi'
            rear=tile(17);a=[tile(11),rear,tile(12),tile(13)];b=[tile(21),rear,tile(22),tile(23)]
            fixture(root,rel,[('coat_a',a),('coat_b',b)])
            proof=tuple(tuple(fingerprint(im) for im in v) for v in (a,b))
            table=c.collect(root);row=(proof[0][1],*proof[0],*proof[1])
            self.assertEqual(c.collect_rear_outer(root,table),())
            with patch('compile_clothing_presets.exact_corpus',return_value=True), \
                 patch('compile_clothing_presets.fit_source_guard',return_value=True), \
                 patch('compile_clothing_presets.exact_tree',return_value=True) as metadata, \
                 patch.object(c,'REAR_OUTER_SOURCES',((rel,'coat_a','coat_b',proof),)):
                self.assertEqual(c.collect_rear_outer(root,table),(row,))
                wrong=dict(table);wrong[row[0]]=(('Headwear','None'),2,(0,)*4)
                self.assertEqual(c.collect_rear_outer(root,wrong),())
                wrong=dict(table);wrong[row[0]]=(('Outer','None'),3,(0,)*4)
                self.assertEqual(c.collect_rear_outer(root,wrong),())
                metadata.return_value=False
                self.assertEqual(c.collect_rear_outer(root,table),())
                output=root/'registry.h';output.write_text('legacy\n')
                c.write_rear_outer(output,())
                self.assertEqual(output.read_text(),'legacy\n')
                c.write_rear_outer(output,(row,))
                self.assertTrue(output.read_text().startswith('legacy\n'))
                self.assertIn('PRIMERA_REAR_OUTER_PROOF',output.read_text())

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

    def test_hair_never_promotes_face_or_ambiguous_turn(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p = [tile(100+x) for x in range(16)]
            blank = Image.new('RGBA', (32,32))
            fixture(root, 'icons/mob/human/human_face.dmi', [
                ('hair_known', [a,b,c,blank]),
                ('facial_watson', [d]),
                ('lips_lipstick', [e]),
                ('hair_shared_slot', [f,g,h,i]),
                ('facial_shared_slot', [f]),     # same key isn't proof of hair
                ('hair_alias_1', [j,k,l,m]),
                ('hair_alias_2', [j,k,n,o]),     # exact front but different back/profile
            ])
            fixture(root, 'icons/mob/human/human_eyes.dmi', [('eyes_l', [p])])
            table = collect(root)
            for art in (a,b,c):
                self.assertEqual(table[fingerprint(art)][0], ('Hair','None'))
            self.assertEqual(table[fingerprint(a)][2][-1], 0)
            self.assertEqual(table[fingerprint(d)][0], ('FacialHair','None'))
            self.assertEqual(table[fingerprint(e)][0], ('Lips','None'))
            self.assertEqual(table[fingerprint(p)][0], ('Eyes','None'))
            # Do not pop back into a 3D cap merely because the actor turns to
            # a formerly unambiguous side of an ambiguous haircut.
            for art in (f,g,h,i,j,k,l,m,n,o):
                self.assertEqual(table[fingerprint(art)][0], ('Detail','None'))
            self.assertIn(UNKNOWN_VIEW, table[fingerprint(j)][2])

    def test_hair_mask_and_held_are_not_hair(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            a,b,c,d = [tile(230+x) for x in range(4)]
            fixture(root, 'icons/mob/human/human_face.dmi', [('hair_a', [a,b,c,d])])
            fixture(root, 'icons/mob/human/hair_masks.dmi', [('hide_hoodie', [a])])
            fixture(root, 'icons/mob/inhands/item.dmi', [('held', [b])])
            table = collect(root)
            self.assertNotIn(fingerprint(a), table)
            self.assertNotIn(fingerprint(b), table)
            self.assertEqual(table[fingerprint(c)][0], ('Detail','None'))
            self.assertEqual(table[fingerprint(d)][0], ('Detail','None'))

    def test_visual_regression_denylist_is_narrow(self):
        from compile_character_layers import tag
        for state in ('hair_dreads', 'hair_braid', 'hair_braid_a1',
                      'hair_braid2_a1o', 'hair_shortbraid', 'hair_shortbraid_a1'):
            self.assertEqual(tag('face-sheet',state), ('Detail','None'))
        for state in ('hair_long_dreads','hair_braided','hair_braidfront','hair_hbraid',
                      'hair_braidtail','hair_ponytail','hair_long'):
            self.assertEqual(tag('face-sheet',state), ('Hair','None'))
        self.assertEqual(tag('hair-sheet','hair_rockstar'), ('Detail','None'))
        for state in ('hair_ponytail_strict','hair_longwavy','hair_froofy'):
            self.assertEqual(tag('hair-sheet',state), ('Hair','None'))

    def test_exact_worn_art_does_not_promote_inventory_or_floor(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            a,b,c,d,e,f,g,h = [tile(20+x) for x in range(8)]
            fixture(root, 'icons/mob/human/bandage.dmi', [('head1',[a])])
            fixture(root, 'icons/mob/effects/dam_mob.dmi', [('human_chest_01',[b])])
            fixture(root, 'icons/effects/blood.dmi', [('bloodyhands_left',[c]), ('floor1',[d])])
            fixture(root, 'modular_bandastation/aesthetics/radio/icons/mob/ears.dmi',
                    [('ussp_headset',[e])])
            fixture(root, 'icons/mob/clothing/modsuit/mod_clothing.dmi',
                    [('engineering-helmet-sealed',[f]), ('engineering-chestplate',[g])])
            fixture(root, 'modular_bandastation/weapon/icons/melee/inhands/lefthand.dmi',
                    [('held',[h])])
            table = collect(root)
            for art in (a,b,c,e):
                self.assertEqual(table[fingerprint(art)][0], ('Detail','None'))
            self.assertNotIn(fingerprint(d), table)
            self.assertEqual(table[fingerprint(f)][0], ('Headwear','None'))
            self.assertEqual(table[fingerprint(g)][0], ('Outer','None'))
            self.assertEqual(table[fingerprint(h)][0], ('Overlay','None'))

    def test_detached_default_bodypart_is_not_worn(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            a,b,c = map(tile, (87,88,89))
            fixture(root, 'icons/mob/human/bodyparts_greyscale.dmi', [
                ('human_chest_m', [a]), ('default_human_chest', [b]),
                ('human_l_arm', [c]), ('default_human_l_arm', [c])])
            table = collect(root)
            self.assertEqual(table[fingerprint(a)][0], ('Body','Chest'))
            self.assertNotIn(fingerprint(b), table)
            self.assertNotIn(fingerprint(c), table) # exact detached/worn alias is not proof

    def test_modeled_mod_control_exact_sources_and_alias_fallback(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            s,n,e,w,other,wrong_path = [tile(i) for i in range(90,96)]
            fixture(root, 'icons/mob/clothing/modsuit/mod_clothing.dmi', [
                ('security-control', [s,n,e,w]),
                ('engineering-control-sealed', [other])])
            fixture(root, 'modular_bandastation/objects/icons/mob/clothing/modsuit/mod_clothing.dmi', [
                ('praetorian-control', [s]), ('security-control', [wrong_path])])
            table, native_only = collect(root, with_native_only=True)
            self.assertEqual(native_only, [fingerprint(s)])
            output = root/'proof.h'
            write_table(table, output, native_only)
            self.assertIn(f'uint64_t nativeOnlyOverlay[] = {{0,\n0x{fingerprint(s):016x}ull,'.encode(), output.read_bytes())
            for im in (n,e,w):
                self.assertEqual(table[fingerprint(im)][0], ('Control','None'))
            for im in (s,other,wrong_path):
                self.assertEqual(table[fingerprint(im)][0], ('Overlay','None'))
            # Merge is traversal-order independent and preserves prior safe overlay.
            for a,b in ((('Control','None'),('Overlay','None')), (('Overlay','None'),('Control','None'))):
                merged = {}
                merge(merged, 12, a, 1, (12,13,14,15))
                merge(merged, 12, b, 1, (12,16,17,18))
                self.assertEqual(merged[12], (('Overlay','None'),1,(12,UNKNOWN_VIEW,UNKNOWN_VIEW,UNKNOWN_VIEW)))

    def test_modeled_control_needs_unambiguous_back_art(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            s,n,e,w,n2,e2,w2 = [tile(i) for i in range(99,106)]
            fixture(root, 'icons/mob/clothing/modsuit/mod_clothing.dmi', [
                ('security-control', [s,n,e,w]),
                ('security-control-sealed', [s,n2,e2,w2])])
            table, native_only = collect(root, with_native_only=True)
            self.assertEqual(native_only, [fingerprint(s)])
            self.assertEqual(table[fingerprint(s)][0], ('Overlay','None'))
            for im in (n,e,w,n2,e2,w2):
                self.assertEqual(table[fingerprint(im)][0], ('Control','None'))

    def test_guard_attachment_common_base_proof(self):
        from compile_character_layers import additive_guard_pair, apply_guard_helmet_consensus
        base=[tile(40+i) for i in range(4)]
        attached=[a.copy() for a in base]
        for side,x in ((0,10),(1,20)):
            for y in (4,5,6):attached[side].putpixel((x,y),(20,40,60,255))
        self.assertTrue(additive_guard_pair(base,attached))
        wrong=[a.copy() for a in attached]
        wrong[0].putpixel((3,5),(240,3,4,255)) # visible visor/material change
        self.assertFalse(additive_guard_pair(base,wrong))
        wrong=[a.copy() for a in attached]
        wrong[2].putpixel((7,5),(20,40,60,255)) # lateral disagreement
        self.assertFalse(additive_guard_pair(base,wrong))
        b=tuple(fingerprint(a) for a in base);f=tuple(fingerprint(a) for a in attached)
        key=b[2];roster={('helmet.dmi','helmet',4,4,b),('helmet.dmi','helmet-flight',4,4,f)}
        entry=(('Headwear','None'),4,(UNKNOWN_VIEW,UNKNOWN_VIEW,b[2],b[3]))
        table={key:entry};proof={key:(b,roster)}
        apply_guard_helmet_consensus(table,proof,{key:roster|{('other.dmi','unknown',4,4,b)}})
        self.assertEqual(table[key],entry) # third visible source vetoes override
        apply_guard_helmet_consensus(table,proof,{key:roster})
        self.assertEqual(table[key],(('Headwear','None'),4,b))
        table[key]=None
        apply_guard_helmet_consensus(table,proof,{key:roster})
        self.assertIsNone(table[key]) # conflict is never promoted

    def test_guard_global_proof_requires_full_source_roots(self):
        from compile_character_layers import guard_global_aliases, guard_helmet_consensus
        base=[tile(40+i) for i in range(4)]
        opened=[tile(44+i) for i in range(4)]
        def with_light(group):
            attached=[a.copy() for a in group]
            for side,x in ((0,10),(1,20)):
                for y in (4,5,6):attached[side].putpixel((x,y),(20,40,60,255))
            return attached
        tiles={'helmet':base,'helmet-flight':with_light(base),
               'helmet-novisor':opened,'helmet-novisor-flight':with_light(opened)}
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            fixture(root,'icons/mob/clothing/head/helmet.dmi',list(tiles.items()))
            proof=guard_helmet_consensus(root,tiles=tiles)
            self.assertEqual(len(proof),4)
            self.assertEqual(guard_global_aliases(root,tiles,proof),{})
            (root/'modular_bandastation').mkdir()
            self.assertEqual(guard_global_aliases(root,tiles,proof),proof)
            fixture(root,'modular_bandastation/test.dmi',[('third-source',[base[2]])])
            reduced=guard_global_aliases(root,tiles,proof)
            self.assertEqual(set(reduced),set(proof)-{fingerprint(base[2])})

    def test_known_native_cardinal_resolves_only_same_direction_alias(self):
        from compile_character_layers import collect_cardinal_garment_views, write_cardinal_garment_views
        yellow=[tile(n) for n in (60,60,61,62)]
        ce=[tile(n) for n in (63,60,64,65)]
        shared=fingerprint(yellow[0]); expected=tuple(fingerprint(a) for a in yellow)
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); (root/'modular_bandastation').mkdir()
            fixture(root,'icons/mob/clothing/hands.dmi',[('yellow',yellow),('ce_insuls',ce)])
            table=collect(root)
            self.assertIn(UNKNOWN_VIEW,table[shared][2])
            exact=collect_cardinal_garment_views(root,table)
            self.assertEqual(exact,((shared,0,*expected),))
            output=root/'test.generated.h';write_cardinal_garment_views(output,exact)
            source=output.read_text()
            self.assertIn('cardinalGarmentViews[][6]',source)
            self.assertIn(f'{{0x{shared:016x}ull,0,',source)
            self.assertNotIn('namespace',source) # included inside Catalog
            # A dirs8 candidate anywhere makes the received logical cardinal
            # uncertain, even if the ordinary classifier ignores that sheet.
            fixture(root,'modular_bandastation/diag.dmi',[('diagonal',[yellow[0]]+[tile(n) for n in range(75,82)])])
            self.assertEqual(collect_cardinal_garment_views(root,table),())
            (root/'modular_bandastation/diag.dmi').unlink()
            fixture(root,'modular_bandastation/unknown.dmi',[('not-worn',[yellow[0]])])
            self.assertEqual(collect_cardinal_garment_views(root,table),())
            (root/'modular_bandastation/unknown.dmi').unlink()
            # Same-cardinal other authored RGB/alpha must remain unresolved.
            third=[yellow[0],tile(84),tile(85),tile(86)]
            fixture(root,'icons/mob/clothing/hands.dmi',[('yellow',yellow),('ce_insuls',ce),('third',third)])
            self.assertEqual(collect_cardinal_garment_views(root,collect(root)),())

    def test_large_held_exact_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            a,b,c = [tile(x, size=64) for x in (30,31,32)]
            fixture(root,'icons/mob/inhands/64x64_lefthand.dmi',
                    [('held1',[a]),('held_shared',[b])],size=64)
            fixture(root,'icons/mob/large-worn-icons/64x64/head.dmi',
                    [('large_hat',[b]),('other_hat',[c])],size=64)
            self.assertEqual(collect_large_overlays(root), [fingerprint(a)])
            self.assertFalse(collect(root)) # oversized art cannot become any body/garment role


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
             dict(hair_a='Hair', hair_long='Hair', facial_watson='FacialHair', lips_lipstick='Lips',
                  hair_dreads='Detail', hair_braid='Detail', hair_braid2='Detail', hair_shortbraid='Detail')),
            ('modular_bandastation/customization/icons/sprite_accessories/hair.dmi',
             dict(hair_rockstar='Detail', hair_ponytail_strict='Hair', hair_longwavy='Hair',
                  very_long_alt='Detail', ponytail_long='Detail')),
            ('icons/mob/clothing/under/engineering.dmi', {'engine':'Uniform'}),
            ('icons/mob/clothing/suits/labcoat.dmi', {'labcoat':'Outer'}),
            ('icons/mob/clothing/feet.dmi', {'sneakers_back':'Shoes'}),
            ('icons/mob/clothing/hands.dmi', {'latex':'Gloves'}),
            ('icons/mob/clothing/head/hats.dmi', {'tophat':'Headwear'}),
            ('icons/mob/human/bandage.dmi', {'head1':'Detail'}),
            ('icons/mob/effects/dam_mob.dmi', {'human_chest_01':'Detail'}),
            ('icons/effects/blood.dmi', {'bloodyhands_left':'Detail'}),
            ('modular_bandastation/aesthetics/radio/icons/mob/ears.dmi', {'ussp_headset':'Detail'}),
            ('modular_bandastation/explorers/icons/uniforms_worn.dmi', {'corps_engineer':'Uniform'}),
            ('modular_bandastation/explorers/icons/shoes_worn.dmi', {'duty':'Shoes'}),
            ('modular_bandastation/explorers/icons/gloves_worn.dmi', {'bgloves':'Gloves'}),
            ('modular_bandastation/explorers/icons/head_worn.dmi', {'pilotnt':'Headwear'}),
            ('icons/mob/clothing/modsuit/mod_clothing.dmi',
             {'engineering-helmet-sealed':'Headwear','engineering-chestplate-sealed':'Outer'}),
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
        # Exact lateral stock guard helmet aliases differ only by unseen
        # additive flashlight pixels. Generated common-base views retain all
        # known visor material. The native N open/closed ambiguity is real.
        from compile_character_layers import guard_helmet_consensus, guard_helmet_tiles
        proof=guard_helmet_consensus(root)
        self.assertEqual(len(guard_helmet_tiles(root)),4)
        self.assertEqual(len(proof),4)
        group_block=generated.split('viewHashes[][4] = {',1)[1].split('};',1)[0]
        groups=[tuple(int(x,16) for x in re.findall(r'0x([0-9a-f]+)ull',line))
                for line in group_block.splitlines() if line.startswith('{')]
        by_key={int(k,16):int(g) for k,g in re.findall(
            r'\{0x([0-9a-f]+)ull,\{Role::\w+,Region::\w+,\d+,(\d+)\}', generated)}
        for key,(base,_) in proof.items():
            self.assertEqual(groups[by_key[key]],base)
        guard=dict(frames(root/'icons/mob/clothing/head/helmet.dmi'))
        self.assertEqual(guard['helmet'][1],guard['helmet-novisor'][1])
        self.assertIn(UNKNOWN_VIEW,groups[by_key[guard['helmet'][1]]])
        def directional_rows(name):
            block=generated.split(name+'[][6] = {',1)[1].split('};',1)[0]
            return { (int(k,16),int(d[:-3],16) if d.startswith('0x') else int(d)):tuple(int(x,16) for x in views)
                     for k,d,*views in re.findall(
                         r'\{0x([0-9a-f]+)ull,(0x[0-9a-f]+ull|\d+),0x([0-9a-f]+)ull,0x([0-9a-f]+)ull,0x([0-9a-f]+)ull,0x([0-9a-f]+)ull\}',block)}
        exact=directional_rows('cardinalGarmentViews')
        gloves=dict(frames(root/'icons/mob/clothing/hands.dmi'))
        yellow=tuple(gloves['yellow']);ce=tuple(gloves['ce_insuls'])
        self.assertEqual(yellow[0],yellow[1]); self.assertEqual(yellow[1],ce[1])
        self.assertEqual(exact[(yellow[0],0)],yellow)
        self.assertNotIn((yellow[1],1),exact)
        self.assertNotIn((guard['helmet'][1],1),exact)
        self.assertNotIn((0x1d443435701c1a04,2),exact)
        self.assertEqual(directional_rows('neutralGloveViews')[(yellow[1],1)],yellow)
        # Detached initial-state icons are not the worn humanoid body parts.
        for rel in ('icons/mob/human/bodyparts.dmi','icons/mob/human/bodyparts_greyscale.dmi'):
            for state, art in frames(root/rel):
                if state.startswith('default_human_'):
                    for h in set(art)-{0}:
                        self.assertNotEqual(table.get(h, ('Unknown',))[0], 'Body')
        # The front stock security control is pixel-identical to an unreviewed
        # regional praetorian control. Only its unambiguous other sides enter
        # the new volume; unknown source art cannot reveal a hidden backpack.
        controls = dict(frames(root/'icons/mob/clothing/modsuit/mod_clothing.dmi'))
        native_block = generated.split('uint64_t nativeOnlyOverlay[] = {0,',1)[1].split('};',1)[0]
        native_only = {int(x,16) for x in re.findall(r'0x([0-9a-f]+)ull',native_block)}
        for state in ('security-control','security-control-sealed'):
            art = controls[state]
            self.assertEqual(table[art[0]][0], 'Overlay')
            self.assertIn(art[0],native_only)
            for h in art[1:]:
                self.assertEqual(table[h][0], 'Control')
        # The lateral eye pixel is also a 'glasses' emote. Never treat that fact as proof
        # of a humanoid/garment; the renderer can project the received tiny mark only.
        eyes = dict(frames(root/'icons/mob/human/human_eyes.dmi'))
        for state, conflicting in [('eyes_l',2), ('eyes_r',3)]:
            art = eyes[state]
            self.assertEqual(table[art[0]][0], 'Eyes')
            self.assertEqual(art[1], 0)
            self.assertNotIn(art[conflicting], table)



class BackpackCorpusProofTests(unittest.TestCase):
    def test_exact_visual_corpus_digest(self):
        from compile_character_layers import backpack_corpus_digest, verified_backpack_corpus, write_backpack_corpus_proof
        import hashlib, tempfile
        from pathlib import Path
        with tempfile.TemporaryDirectory() as td:
            root=Path(td);(root/'icons').mkdir();(root/'modular_bandastation').mkdir()
            a=root/'icons/a.dmi';b=root/'modular_bandastation/b.dmi'
            a.write_bytes(b'abc');b.write_bytes(b'xyz')
            # Explicit null separator followed by decimal length, not octal escapes.
            h=hashlib.sha256()
            for q in (a,b):
                raw=q.read_bytes();h.update(q.relative_to(root).as_posix().encode()+b'\0'+hashlib.sha256(raw).hexdigest().encode()+b'\0'+str(len(raw)).encode()+b'\n')
            original=backpack_corpus_digest(root)
            self.assertEqual(original,(2,h.hexdigest()))
            self.assertFalse(verified_backpack_corpus(root))
            a.write_bytes(b'abd');self.assertNotEqual(backpack_corpus_digest(root),original)
            a.write_bytes(b'abc');(root/'icons/extra.dmi').write_bytes(b'x')
            self.assertNotEqual(backpack_corpus_digest(root),original)
            proof=root/'generated.h';proof.write_text('')
            write_backpack_corpus_proof(proof,False)
            self.assertIn('#define PRIMERA_BACKPACK_CORPUS_VERIFIED 0',proof.read_text())
            self.assertIn('#define PRIMERA_HEADSET_CORPUS_VERIFIED 0',proof.read_text())
            write_backpack_corpus_proof(proof,True)
            self.assertIn('#define PRIMERA_HEADSET_CORPUS_VERIFIED 1',proof.read_text())

if __name__ == '__main__':
    unittest.main()
