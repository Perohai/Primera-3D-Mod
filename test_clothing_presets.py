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
import gags_source_recipes as recipes

ASSETS = None


def image(*entries):
    raw=bytearray(4096)
    for i,r,g,b,a in entries:
        raw[4*i:4*i+4]=bytes((r,g,b,a))
    return bytes(raw)


class PresetSourceTests(unittest.TestCase):
    def test_source_stack_keeps_channel_id_order_and_fixed_detail(self):
        nodes=[{'type':'icon_state','icon_state':'back','blend_mode':'overlay','color_ids':[4]},
               {'type':'icon_state','icon_state':'trim','blend_mode':'overlay'},
               {'type':'icon_state','icon_state':'front','blend_mode':'overlay','color_ids':[1]}]
        self.assertEqual(recipes.simple_layers(nodes),(('back',4),('trim',0),('front',1)))
        for bad in ({'blend_mode':'or'},{'type':'reference'},{'color_ids':[1,2]},
                    {'color_ids':[True]},{'rotate':90}):
            self.assertIsNone(recipes.simple_layers([{**nodes[0],**bad}]))
        self.assertIsNone(recipes.simple_layers([[nodes[0]]])) # no fake flattening

    def test_unknown_blend_and_alpha_cannot_become_positive(self):
        a=image((8,255,231,79,127),(9,255,231,79,255))
        base={'x':(1,1,[a])}
        node={'type':'icon_state','icon_state':'x','blend_mode':'overlay','color_ids':[1]}
        self.assertIsNone(recipes._regular_stack(base,[node]))
        self.assertIsNone(recipes._regular_stack(base,[{**node,'blend_mode':'subtract'}]))
        # Identical source inputs must generate identical outputs even for
        # an unknown mixture. A target splitting the pair is impossible.
        raw=image((8,64,32,12,255),(9,64,32,12,255))
        split=bytearray(1024); split[8]=255
        both=bytearray(split); both[9]=255
        targets={recipes.mask_bits(bytes(a)):bytes(a) for a in (split,both)}
        guards=dict(recipes._equality_guard([raw],None,targets))
        self.assertNotIn(recipes.mask_bits(bytes(split)),guards)
        self.assertEqual(guards[recipes.mask_bits(bytes(both))],
                         ((8,(1,255,255,255)),(9,(1,255,255,255))))

    def test_transparent_or_partly_backed_slot_is_a_guard_not_a_colour(self):
        bottom=image((1,179,45,46,255),(2,65,52,100,255))
        patch=image((2,243,198,160,255))
        layers=(((bottom,)*4,1),((patch,)*4,2))
        observed=recipes.mask_bits(bottom[3::4])
        guards=set(recipes.projected_guards(layers,0,None,observed,True))
        # Slot 1 has an exclusive opaque pixel; slot 2 may be transparent,
        # partially blended or opaque. Uncertain RGB at p2 is never asserted.
        self.assertIn(((1,(1,179,45,46)),),guards)
        self.assertIn(((1,(1,179,45,46)),(2,(1,65,52,100))),guards)
        self.assertNotIn(((1,(1,179,45,46)),(2,(2,243,198,160))),guards)
        # No unknown alpha when each visible slot has exclusive support.
        separate=image((4,7,8,9,255))
        stack=(((bottom,)*4,1),((separate,)*4,2))
        self.assertFalse(list(recipes.projected_guards(stack,0,None,observed|recipes.mask_bits(separate[3::4]),True)))

    def test_material_palette_uses_floor_and_does_not_change_fixed_pixels(self):
        # Asymmetric source RGB (not a recolored grayscale luminance) and a
        # one-byte palette delta chosen so one channel changes exactly at floor.
        base=image((1,211,143,255,255),(5,79,101,151,255))
        detail=image((5,17,63,139,255))
        stack=(((base,)*4,1),((detail,)*4,0))
        group=recipes.group_from_rows(3,'Uniform',tuple(recipes.pixel_rows(stack,d,None) for d in range(4)),'test')
        def calc(rgb):
            c=int.from_bytes(bytes(rgb),'little')
            return presets.source_rgba(group,[c])
        grey,near,blue=map(calc,((179,179,179),(179,179,180),(101,184,229)))
        self.assertEqual(grey[0][4:8],bytes((148,100,179,255)))
        self.assertEqual(near[0][4:8],bytes((148,100,180,255)))
        self.assertEqual(blue[0][4:8],bytes((83,103,229,255)))
        for all_dirs in [grey,near,blue]:
            self.assertTrue(all(r[20:24]==bytes((17,63,139,255)) and r[3::4]==base[3::4] for r in all_dirs))
        self.assertEqual(calc((179,179,179)),grey)

    def test_exact_mixed_source_branch_keeps_other_negative_hypotheses(self):
        base=image((1,180,170,160,255),(2,130,140,150,255),(3,200,210,220,255))
        top=image((2,73,86,99,255),(3,12,34,56,255))
        fixed=image((3,17,29,41,255))
        stack=(((base,)*4,1),((top,)*4,2),((fixed,)*4,0))
        self.assertEqual(recipes.mixed_pixel_data(stack,0),((2,130,140,150,73,86,99),))
        calls=[]
        def exact_branch():calls.append(True);return True
        target=recipes.mask_bits(base[3::4])
        guards=list(recipes.projected_guards(stack,0,None,target,True,mixed=exact_branch))
        self.assertEqual(calls,[True])
        # Transparent top is still a separate exact alternative guard.
        self.assertIn(recipes.pixel_rows(stack,0,None,off=frozenset({2})),guards)
        # A source foreground without an opaque backing cannot be dealt
        # with by the special exact opaque-background comparison.
        uncovered=(((base,)*4,1),((image((5,1,2,3,255)),)*4,2),((fixed,)*4,0))
        self.assertIsNone(recipes.mixed_pixel_data(uncovered,0))
        self.assertFalse(recipes.mixed_source_guard(Path('missing-engine-proof')))

    def test_mixed_catalogue_branch_is_not_an_ordinary_positive(self):
        state=image((1,101,102,103,255))
        rows=(((1,(1,101,102,103)),),(),(),())
        group=recipes.group_from_rows(0,'None',rows,'ordinary constraints')
        with TemporaryDirectory() as directory:
            out=Path(directory)/'proof.h';h=presets.fnv(state[3::4])
            pixels=((2,100,110,120,130,140,150),)
            presets.write_table([group],set(),set(),out,fixed_only=(1,),
                               color_tables=([],[],set(),set(),[],[(h,1,0,1,2,pixels)]))
            text=out.read_text()
            self.assertIn('Entry colorEntries[] = {{0,0,0},\n};',text)
            self.assertIn('Entry colorGuards[] = {{0,0,0},\n};',text)
            self.assertIn('MixedPixel colorMixedPixels[] = {{},\n{2,100,110,120,130,140,150},',text)
            self.assertIn(f'{{0x{h:016x}ull,1,0,1,2,1,1}},',text)

    def test_residual_alpha_endpoints_must_be_observed_not_guessed(self):
        # Drop shirt slot 1 only when a source pixel outside the received
        # silhouette forces alpha=0. The trousers slot2 must be independently
        # opaque at a single contributing source-layer texel.
        shirt=image((1,10,20,30,255))
        trousers=image((2,100,110,120,255))
        invisible=image((4,30,40,50,255))
        stack=(((shirt,)*4,1),((trousers,)*4,2))
        target=recipes.mask_bits(trousers[3::4]);called=[]
        def witness(off):called.append(off);return True
        self.assertEqual(list(recipes.projected_guards(stack,0,None,target,False,witness)),[])
        self.assertEqual(called,[frozenset({1})])
        # Slot3 is invisible in current view but could show on another side;
        # callback must not be invoked merely because observed RGB fits.
        hidden=stack+(((bytes(4096),invisible,invisible,invisible),3),)
        called.clear()
        self.assertTrue(list(recipes.projected_guards(hidden,0,None,target,False,witness)))
        self.assertFalse(called)
        # A fully backed or overlapping retained slot is not forced opaque.
        # Even when both layers use the same slot, require exclusive LAYER.
        overlap=stack+(((trousers,)*4,2),)
        called.clear()
        self.assertTrue(list(recipes.projected_guards(overlap,0,None,target,False,witness)))
        self.assertFalse(called)
        self.assertEqual(recipes.normalize_layer_ids((('buckle',2),('belt',3),('slacks',4))),
                         recipes.normalize_layer_ids((('buckle',1),('belt',2),('slacks',3))))
        self.assertNotEqual(recipes.normalize_layer_ids((('buckle',1),('belt',1))),
                            recipes.normalize_layer_ids((('buckle',1),('belt',2))))

    def test_actual_item_binding_inherits_worn_config_without_guessing_state(self):
        with TemporaryDirectory() as directory:
            root=Path(directory);file=root/'item.dm'
            file.write_text('/obj/item/clothing/under/example\n'
                            '\tgreyscale_config_worn = /datum/greyscale_config/example/worn\n'
                            '\tpost_init_icon_state = "base"\n'
                            '/obj/item/clothing/under/example/child\n'
                            '\tpost_init_icon_state = "child"\n')
            fields=recipes.item_fields(root,('item.dm',))
            item='/obj/item/clothing/under/example/child'
            self.assertEqual(recipes.pilot_item_binding(root,fields,('example/worn','child'),item),
                             'literal_worn_item')
            for key in (('example/worn','base'),('other/worn','child')):
                with self.assertRaises(ValueError):recipes.pilot_item_binding(root,fields,key,item)

    def test_rivals_are_comparison_only_in_generated_table(self):
        raw=image((1,211,143,255,255))
        rows=tuple(recipes.pixel_rows((((raw,)*4,1),),d,None) for d in range(4))
        group=recipes.group_from_rows(3,'Uniform',rows,'comparison-only')
        with TemporaryDirectory() as directory:
            out=Path(directory)/'proof.h'
            h=presets.fnv(group[4][0])
            presets.write_table([group],set(),set(),out,fixed_only=(1,),
                                color_tables=([],[],set(),set(),[(h,1,0)]))
            text=out.read_text()
            self.assertIn('Entry entries[] = {{0,0,0},\n};',text)
            self.assertIn('Entry colorEntries[] = {{0,0,0},\n};',text)
            self.assertIn('Entry colorRivals[] = {{0,0,0},\n'+f'{{0x{h:016x}ull,1,0}},',text)

    def test_missing_inventory_has_no_positive_override(self):
        self.assertEqual(recipes.collect_color(Path('absent'),[],inventory_ok=False)[:5],([],[],[],set(),set()))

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
        registry,payload,digest=recipes.load_sources(ASSETS)
        self.assertEqual(digest,recipes.REGISTRY_PIN)
        self.assertGreater(len(registry),450)
        self.assertEqual(registry['sneakers/worn'][1],registry['sneakers'][1]) # inherited JSON, new DMI
        self.assertNotEqual(registry['sneakers/worn'][0],registry['sneakers'][0])
        for (key,state),expected in [(('jumpsuit/worn','jumpsuit'),(1,0)),
                                    (('jumpsuit/worn','jumpskirt'),(1,0)),
                                    (('sneakers/worn','sneakers'),(1,2)),
                                    (('jeans/worn','jeans'),(1,2,3)),
                                    (('labcoat/worn','labcoat_job'),(1,2,3,4)),
                                    (('buttondown_slacks/worn','buttondown_slacks'),(1,2,3,4))]:
            self.assertEqual(tuple(slot for _,slot in recipes.simple_layers(payload[registry[key][1]][state])),expected)
        self.assertEqual(recipes.item_fit(ASSETS,recipes.PILOT['jumpsuit/worn','jumpsuit'][2]),'female_full')
        self.assertEqual(recipes.item_fit(ASSETS,recipes.PILOT['jeans/worn','jeans'][2]),'native')
        skirt=recipes.PILOT['jumpsuit/worn','jumpskirt'][2]
        self.assertEqual(recipes.item_fit(ASSETS,skirt),'female_top')
        skirt_sheet,skirt_json=registry['jumpsuit/worn']
        self.assertEqual(recipes.simple_layers(payload[skirt_json]['jumpskirt']),
                         (('jumpskirt',1),('jumpskirt_accessories',0)))
        # The toggle uses the same native north but a distinct hidden front.
        # This is a real candidate alias; only common pixels may be reused.
        coat_sheet,coat_json=registry['labcoat/worn']
        coat_art=recipes.read_stack(ASSETS,coat_sheet)
        coat_frames=[]
        for name in ('labcoat_job','labcoat_job_t'):
            layers=recipes._regular_stack(coat_art,payload[coat_json][name])
            g=recipes.group_from_rows(4,'Labcoat',tuple(recipes.pixel_rows(layers,d,None) for d in range(4)),name)
            coat_frames.append(presets.source_rgba(g,[0xe5b865,0xac832c,0x28cfaa,0xd94681]))
        self.assertEqual(coat_frames[0][1],coat_frames[1][1])
        self.assertTrue(all(coat_frames[0][d]!=coat_frames[1][d] for d in (0,2,3)))
        service=recipes.PILOT['buttondown_slacks/worn','buttondown_slacks'][2]
        self.assertEqual(recipes.item_fit(ASSETS,service),'native')
        sheet,j=registry['buttondown_slacks/worn']
        layers=recipes._regular_stack(recipes.read_stack(ASSETS,sheet),payload[j]['buttondown_slacks'])
        self.assertTrue(layers)
        self.assertEqual([sum(r[3::4].count(255) for r in raw) for raw,slot in layers if slot==2],[3])
        self.assertEqual([r[3::4].count(255) for raw,slot in layers if slot==2 for r in raw],[1,0,1,1])
        # The default service palette comes from the actual item, not the job name.
        dm=(ASSETS/'code/modules/clothing/under/costume.dm').read_text(encoding='utf-8-sig')
        self.assertRegex(dm,r'/obj/item/clothing/under/costume/buttondown/slacks/service[^\n]*\n[^\n]*\n\s*greyscale_colors = "#EEEEEE#CBDBFC#17171B#222227"')
        group=recipes.group_from_rows(3,'Uniform',tuple(recipes.pixel_rows(layers,d,None) for d in range(4)),'service')
        def pack(color):return int.from_bytes(bytes.fromhex(color),'little')
        palette=list(map(pack,['EEEEEE','CBDBFC','17171B','222227']))
        a=presets.source_rgba(group,palette)
        palette[1]=pack('65B8E5')
        b=presets.source_rgba(group,palette)
        self.assertEqual([sum(x[i:i+4]!=y[i:i+4] for i in range(0,4096,4)) for x,y in zip(a,b)],[1,0,1,1])
        palette[1]=pack('CBDBFC')
        self.assertEqual(presets.source_rgba(group,palette),a)
        for state in ('jumpsuit','jumpskirt'):
            silhouettes=[]
            for k in ('jumpsuit/worn','jumpsuit/prison/worn'):
                sheet,j=registry[k]
                stack=recipes._regular_stack(recipes.read_stack(ASSETS,sheet),payload[j][state])
                rows=tuple(recipes.pixel_rows(stack,d,None) for d in range(4))
                silhouettes.append(tuple(tuple(p for p,_ in row) for row in rows))
            self.assertEqual(*silhouettes)
        for base,pants in [('buttondown_slacks','slacks'),('buttondown_shorts','shorts')]:
            sheet,j=registry[base+'/worn'];lower,lower_j=registry[pants+'/worn']
            self.assertEqual(sheet,lower)
            for state in (base,base+'_d'):
                source=recipes.simple_layers(payload[j][state])
                target=recipes.simple_layers(payload[lower_j][pants])
                self.assertEqual(recipes.normalize_layer_ids(tuple((a,b) for a,b in source if b!=1)),
                                 recipes.normalize_layer_ids(target))
        # Real chained shoe source has exactly one fixed bridge texel per
        # cardinal; its new profile is not the ordinary separate-foot cut.
        chain=('sneakers_orange/worn','sneakers_chained')
        self.assertEqual(recipes.PILOT[chain][1],'LinkedFootwear')
        sheet,j=registry[chain[0]]
        art=recipes.read_stack(ASSETS,sheet)
        normal=recipes._regular_stack(art,payload[j]['sneakers'])
        chained=recipes._regular_stack(art,payload[j][chain[1]])
        self.assertEqual(chained[:-1],normal)
        for d,x in enumerate((15,15,12,19)):
            a=dict(recipes.pixel_rows(normal,d,None))
            b=dict(recipes.pixel_rows(chained,d,None))
            self.assertEqual(set(b)-set(a),{31*32+x})
            self.assertEqual(b[31*32+x],(0,24,25,30))
            # The authored chain layer also decorates existing shoe pixels.
            # Preserve its exact fixed pigment and ordered overwrite, not
            # merely the four new bridge texels.
            overlay=dict(recipes.pixel_rows((chained[-1],),d,None))
            self.assertTrue(all(e[0]==0 for e in overlay.values()))
            self.assertEqual(b,{**a,**overlay})
        for key in recipes.MIXED_SOURCE_KEYS:
            k,state=key
            sheet,j=registry[k]
            stack=recipes._regular_stack(recipes.read_stack(ASSETS,sheet),payload[j][state])
            self.assertEqual(tuple(slot for _,slot in stack),(1,2,0))
            self.assertIsNone(recipes.mixed_pixel_data(stack,1)) # hidden decal on N
            self.assertTrue(any(recipes.mixed_pixel_data(stack,d) for d in (0,2,3)))
        # The reviewed drape attaches only to the two actual toggle
        # trenchcoat states, not to other coats with a similar silhouette.
        trench_sheet,trench_json=registry['trenchcoat/worn']
        trench_art=recipes.read_stack(ASSETS,trench_sheet)
        trench=[]
        for state,total in [('trenchcoat',619),('trenchcoat_t',695)]:
            self.assertEqual(recipes.PILOT['trenchcoat/worn',state][1],'DrapedCoat')
            layers=recipes._regular_stack(trench_art,payload[trench_json][state])
            rows=tuple(recipes.pixel_rows(layers,d,None) for d in range(4))
            self.assertEqual(sum(map(len,rows)),total)
            group=recipes.group_from_rows(4,'DrapedCoat',rows,state)
            trench.append(presets.source_rgba(group,[0xe5b865]))
        self.assertEqual(trench[0][1],trench[1][1]) # true hidden toggle ambiguity
        self.assertTrue(all(trench[0][d]!=trench[1][d] for d in (0,2,3)))
        fields=recipes.item_fields(ASSETS,recipes.ENGINE_FILES)
        for key,(_,cut,item) in {**recipes.PILOT,**recipes.DEFERRED_ITEMS}.items():
            self.assertIn(recipes.pilot_item_binding(ASSETS,fields,key,item),
                          ('literal_worn_item','pinned_toggle','pinned_chained_state'))
            self.assertNotEqual(cut,'None')
        self.assertFalse(set(recipes.PILOT)&set(recipes.DEFERRED_GEOMETRY))
        if presets.exact_corpus(ASSETS):
            backlog=recipes.coverage_report(ASSETS,inventory_ok=True)
            self.assertEqual(backlog['unique_state_recipes'],754)
            self.assertEqual(backlog['scope_counts']['native-human-clothing-sheet'],148)
            self.assertEqual(backlog['scope_counts']['native-human-body-garment-role'],94)
            self.assertEqual(backlog['scope_counts']['native-human-body-garment-role/binary-opaque-overlay'],91)
            self.assertEqual(backlog['status_counts']['deferred-geometry'],len(recipes.DEFERRED_GEOMETRY))
            self.assertEqual(backlog['status_counts']['source-proved-candidate'],len(recipes.PILOT))
            self.assertEqual(sum(backlog['status_counts'].values()),backlog['unique_state_recipes'])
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
