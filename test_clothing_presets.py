# SPDX-License-Identifier: AGPL-3.0-only
"""Portable source proof tests. Optional --assets-root checks the pinned corpus."""
import argparse
import hashlib
import re
from unittest.mock import patch
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import compile_clothing_presets as presets

ASSETS = None


def image(*entries):
    raw=bytearray(4096)
    for i,r,g,b,a in entries:
        raw[4*i:4*i+4]=bytes((r,g,b,a))
    return bytes(raw)


class PresetSourceTests(unittest.TestCase):
    def test_order_and_direction_are_symbolic_not_guessed(self):
        base=image((1,230,220,210,255),(9,100,90,80,255))
        east=image((2,230,220,210,255))
        fixed=image((1,7,8,9,255))
        states={'base':(4,1,[base,base,east,east]),
                'logo':(1,1,[fixed])}
        symbols,alpha,binary=presets.compose(states,(('base',1),('logo',0)))
        self.assertTrue(binary)
        self.assertEqual(symbols[0][1],(0,7,8,9)) # opaque native logo overrides base
        self.assertEqual(symbols[0][9],(1,100,90,80))
        self.assertEqual(symbols[2][2],(1,230,220,210))
        self.assertIsNone(symbols[2][9])
        self.assertEqual(sum(v==255 for v in alpha[0]),2)
        self.assertNotEqual(alpha[0],alpha[2])

    def test_partial_alpha_and_unknown_layout_never_positive(self):
        raw=image((10,150,150,150,128))
        _,alpha,binary=presets.compose({'half':(1,1,[raw])},(('half',1),))
        self.assertFalse(binary)
        self.assertEqual(alpha[0][10],255) # conservative negative silhouette
        with self.assertRaises(ValueError):
            presets.compose({'anim':(4,2,[raw]*8)},(('anim',1),))

    def test_hidden_color_slot_on_opaque_shirt_is_negative(self):
        base=image((1,230,220,210,255),(9,100,90,80,255))
        inside=image((1,80,70,60,255))
        outside=image((2,80,70,60,255))
        states={'base':(1,1,[base]),'inside':(1,1,[inside]),'outside':(1,1,[outside])}
        _,covered,_=presets.compose(states,(('base',1),('inside',2)))
        _,exclusive,_=presets.compose(states,(('base',1),('outside',2)))
        self.assertIn(covered[0],presets.hidden_slot_masks(states,(('base',1),('inside',2))))
        self.assertNotIn(exclusive[0],presets.hidden_slot_masks(states,(('base',1),('outside',2))))

    def test_missing_source_disables_proof_and_writes_empty_table(self):
        with TemporaryDirectory() as directory:
            root=Path(directory)
            groups,raw,alpha,stats=presets.collect(root)
            self.assertEqual((groups,raw,alpha),([],set(),set()))
            self.assertFalse(stats['source_guard'])
            out=root/'preset.h'
            presets.write_table(groups,raw,alpha,out)
            text=out.read_text()
            self.assertIn('Group groups[] = {{},',text)
            self.assertIn('Entry entries[] = {{0,0,0},',text)
            self.assertFalse(out.with_suffix('.h.tmp').exists())

    def test_exact_tree_requires_paths_count_bytes(self):
        with TemporaryDirectory() as directory:
            root=Path(directory);f=root/'a.dmi';f.write_bytes(b'x')
            h=hashlib.sha1(b'blob 1\0x').hexdigest()
            digest=hashlib.sha256(b'a.dmi\0'+f'{h}:1\n'.encode()).hexdigest()
            self.assertTrue(presets.exact_tree(root,[f],1,digest))
            f.write_bytes(b'y')
            self.assertFalse(presets.exact_tree(root,[f],1,digest))
            f.write_bytes(b'x')
            self.assertFalse(presets.exact_tree(root,[f,root/'extra.dmi'],1,digest))
            self.assertFalse(presets.exact_tree(root,[],1,digest))
            self.assertFalse(presets.exact_tree(root,[root/'missing.dmi'],1,digest))
            self.assertFalse(presets.exact_corpus(root))

    def test_no_uncertified_fixed_palettes(self):
        with TemporaryDirectory() as directory:
            root=Path(directory)
            self.assertEqual(presets.fixed_authored_palettes(root,[],set()),[])
            with patch.object(presets,'exact_corpus',return_value=False):
                self.assertEqual(presets.fixed_authored_palettes(root,[object()],set()),[])

    def test_compact_offsets_and_veto_lists(self):
        with TemporaryDirectory() as directory:
            root=Path(directory)
            alpha=bytes([255,0,255]+[0]*1021)
            one=(4,'Jacket',[(1,111,112,113),(0,1,2,3)],
                 (((0,0),(2,1)),)*4,(alpha,)*4,'synthetic:sample')
            out=root/'preset.h'
            presets.write_table([one],{7,11},{presets.fnv(alpha)},out)
            text=out.read_text()
            self.assertIn('{Cut::Jacket,4,1,2,{{1,2},{3,2},{5,2},{7,2}}},',text)
            self.assertIn('0x0000000000000007ull',text)
            self.assertIn('0x000000000000000bull',text)
            self.assertEqual(sum(f'{{0x{presets.fnv(alpha):016x}ull,1,{s}}}' in text for s in range(4)),4)

    def test_fit_mask_only_keeps_actual_source_pigment(self):
        raw=image((1,100,150,200,255),(9,50,60,70,255))
        mask=image((1,255,255,255,255),(2,255,255,255,255))
        self.assertEqual(presets.apply_fit_mask(raw,mask),image((1,100,150,200,255)))
        with self.assertRaises(ValueError):
            presets.apply_fit_mask(raw,image((1,0,0,0,255)))
        with TemporaryDirectory() as directory:
            self.assertFalse(presets.fit_source_guard(Path(directory)))

    def test_fixed_only_group_does_not_enter_generic_solver(self):
        with TemporaryDirectory() as directory:
            root=Path(directory)
            alpha=bytes([255,0,255]+[0]*1021)
            g=(3,'Skirt',[(1,200,200,200)],
                 (((0,0),(2,0)),)*4,(alpha,)*4,'synthetic:fixed-only')
            out=root/'preset.h'
            presets.write_table([g],{7,11},{presets.fnv(alpha)},out,fixed_only=(1,))
            text=out.read_text()
            self.assertIn('Cut::Skirt',text)
            self.assertIn('Entry entries[] = {{0,0,0},\n};',text)
            self.assertIn(f'0x{presets.fnv(alpha):016x}ull,',text)

    def test_exact_reviewed_negative_recipes_not_positive(self):
        refused=[r for r in presets.RECIPES if r[2].endswith('_d') or
                 'jumpskirt' in r[2] or r[1] in ('jacket_lawyer','football_armor')]
        self.assertTrue(refused)
        self.assertTrue(all(r[3]=='None' for r in refused))

    def test_body_reference_changed_disables_proof(self):
        with TemporaryDirectory() as directory:
            root=Path(directory)
            body=root/presets.BODY_REFERENCE
            body.parent.mkdir(parents=True)
            body.write_bytes(b'changed body art')
            # All body geometry reference checks must run before clothing sources.
            with patch.object(presets,'read_sheet',side_effect=AssertionError('unexpected DMI read')):
                with patch('builtins.print') as message:
                    groups,raw,alpha,stats=presets.collect(root)
                message.assert_called_once_with('Preset proof disabled: missing/changed pinned source',presets.BODY_REFERENCE)
            self.assertEqual((groups,raw,alpha),([],set(),set()))
            self.assertFalse(stats['source_guard'])

    def check_geometry_reference(self):
        path=ASSETS/presets.BODY_REFERENCE
        self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(),presets.BODY_REFERENCE_SHA)
        sheet=presets.read_sheet(path)
        regions=(('human_head_m','human_head_f'),('human_chest_m','human_chest_f'),
                 ('human_l_arm','human_l_hand'),('human_r_arm','human_r_hand'),
                 ('human_l_leg',),('human_r_leg',))
        expected=[]
        for states in regions:
            for side in range(4):
                frames=[]
                for state in states:
                    dirs,count,data=sheet[state]
                    self.assertEqual((dirs,count),(4,1),state)
                    self.assertTrue(all(a in (0,255) for a in data[side][3::4]),state)
                    frames.append(data[side])
                for y in range(32):
                    expected.append(sum(1<<x for x in range(32)
                                        if any(frame[4*(y*32+x)+3]==255 for frame in frames)))
        header=Path(__file__).with_name('character_preset_reference.h').read_text(encoding='utf-8')
        observed=[int(word,16) for word in re.findall(r'0x([0-9a-fA-F]{8})u',header)]
        self.assertEqual(len(observed),768)
        self.assertEqual(observed,expected)
        self.assertEqual(sum(word.bit_count() for word in observed),1226)

    @unittest.skipIf(ASSETS is None, 'requires explicit pinned --assets-root')
    def test_pinned_corpus(self):
        # See __main__: the optional test is enabled only with a pinned checkout.
        self.check_corpus()

    def check_corpus(self):
        self.check_geometry_reference()
        groups,raw,alpha,stats=presets.collect(ASSETS)
        self.assertTrue(stats['source_guard'])
        self.assertGreater(stats['scan_frames'],200000)
        self.assertGreater(stats['raw_veto'],300)
        self.assertEqual(stats['dynamic_veto_masks'],5)
        self.assertGreater(stats['opacity_veto_masks'],0)
        self.assertTrue(presets.DYNAMIC_VETO <= alpha)
        self.assertEqual(len(groups),33)
        self.assertTrue(any(g[1]=='Tee' for g in groups))
        self.assertTrue(any(g[1]=='Shirt' for g in groups))
        self.assertFalse(any(g[-1].startswith('jacket_lawyer:') for g in groups))
        fixed=presets.fixed_authored_palettes(ASSETS,groups,raw)
        if presets.exact_corpus(ASSETS):
            self.assertEqual(len(fixed),len(presets.EXACT_AUTHORED))
            self.assertEqual({h for _,keys,_ in fixed for h in keys},
                             {h for *_,keys in presets.EXACT_AUTHORED for h in keys})
            # A new static raw alias is an independent veto on that whole
            # authored turnaround. The other palette remains unchanged.
            one=fixed[0][1][0]
            self.assertEqual(len(presets.fixed_authored_palettes(ASSETS,groups,raw|{one})),len(fixed)-1)
        else:
            self.assertEqual(fixed,[]) # asset-only / changed metadata safe
        gg,ff,only=presets.authored_catalog(ASSETS,groups,raw)
        after,bounded_only,keep,receipts=presets.bounded_fit_catalog(ASSETS,gg,ff,only,raw)
        if presets.fit_source_guard(ASSETS) and len(ff)==len(presets.EXACT_AUTHORED):
            self.assertEqual(len(receipts),136)
            self.assertEqual(len(keep),4)
            self.assertEqual(len(after),len(gg)+2)
            self.assertEqual(len(bounded_only),len(only)+2)
            observed={keys[side] for _,_,side,_,keys,_ in receipts}
            self.assertEqual(len(observed),136)
            self.assertEqual(observed,{keys[d] for _,_,sides in presets.FIT_RECEIPTS for d,(keys,_) in enumerate(sides)})
            self.assertFalse(observed & raw)
            # Conflicting observed source key revokes the whole bounded
            # proof; previous independent fixed/raw/generic paths stand.
            bad=next(iter(observed))
            self.assertEqual(presets.bounded_fit_catalog(ASSETS,gg,ff,only,raw|{bad}),(gg,only,[],[]))
        else:
            self.assertEqual((after,bounded_only,keep,receipts),(gg,only,[],[]))
        clown,clown_only,clown_masks,clown_receipts=presets.bounded_clown_catalog(
            ASSETS,after,ff,bounded_only,keep,receipts,raw)
        if len(receipts)==136 and presets.exact_tree(ASSETS,[ASSETS/presets.CLOWN_FIT_SOURCE],1,presets.CLOWN_FIT_SOURCE_DIGEST):
            self.assertEqual(len(clown_receipts),164)
            self.assertEqual(len(clown_masks),6)
            self.assertEqual(len(clown),len(after)+7)
            self.assertEqual(clown_receipts[:136],receipts)
            self.assertEqual(clown_masks[:4],keep)
            self.assertEqual(len(clown_only),len(bounded_only)+7)
            observed={keys[d] for _,_,d,_,keys,_ in clown_receipts[136:]}
            self.assertEqual(len(observed),28)
            self.assertEqual(observed,{keys[d] for _,sides in presets.CLOWN_FIT_RECEIPTS for d,(keys,_) in enumerate(sides)})
            self.assertFalse(observed&raw)
            # A new ambiguous observed key disables only this source family.
            self.assertEqual(presets.bounded_clown_catalog(ASSETS,after,ff,bounded_only,keep,receipts,raw|{next(iter(observed))}),
                             (after,bounded_only,keep,receipts))
        else:
            self.assertEqual((clown,clown_only,clown_masks,clown_receipts),(after,bounded_only,keep,receipts))



if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root',type=Path)
    args,rest=parser.parse_known_args()
    ASSETS=args.assets_root
    if ASSETS is not None:
        PresetSourceTests.test_pinned_corpus = PresetSourceTests.check_corpus
    unittest.main(argv=['test_clothing_presets.py',*rest])
