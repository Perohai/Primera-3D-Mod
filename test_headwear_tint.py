# SPDX-License-Identifier: AGPL-3.0-only
"""Proof of exact material after the actual tint. Never boot a game/server."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

from PIL import Image
import compile_character_layers as c
from test_character_layers import fixture, tile


def rgba(art):
    return c._normal_cardinal_rgba(art)


def variants():
    # Same exact rear; only red differs on the unobserved front. The two
    # materials become identical under #00ffff, never under #01ffff.
    rear=tile(17)
    return [[tile(11),rear,tile(12),tile(13)], [tile(21),rear,tile(12),tile(13)]]


def trial(root, arts, foreign=None):
    source='icons/mob/clothing/head/sample.dmi'
    (root/'modular_bandastation').mkdir(exist_ok=True)
    fixture(root,source,[('sample_a',arts[0]),('sample_b',arts[1])])
    if foreign:
        path,state,frames=foreign
        fixture(root,path,[(state,frames)])
    table=c.collect(root)
    rows=[]
    cardinal=c.collect_cardinal_garment_views(root,table,tinted_heads=rows)
    return table,cardinal,rows


def catalogs(out, table, cardinal, rows):
    c.write_table(table,out)
    c.write_large_overlays(out,())
    c.write_vest_consensus(out,())
    c.write_glove_consensus(out,())
    c.write_cardinal_garment_views(out,cardinal)
    c.write_tinted_headwear(out,rows)


def native_blobs(path, groups):
    path.write_bytes(b''.join(rgba(art) for group in groups for art in group))


def run_cpp(temp, table, groups):
    compiler=os.environ.get('CXX') or shutil.which('c++') or shutil.which('cl')
    if not compiler: raise unittest.SkipTest('requires portable C++17 compiler')
    here=Path(__file__).resolve().parent
    for name in ('character_headwear_neutral.h','character_layers.h','character_preset_types.h'):
        shutil.copy(here/name,temp/name)
    if table.resolve()!=(temp/'character_layers.generated.h').resolve():
        shutil.copy(table,temp/'character_layers.generated.h')
    native_blobs(temp/'frames.bin',groups)
    binary=temp/('check-tint.exe' if os.name=='nt' else 'check-tint')
    src=str(here/'check_headwear_tint.cpp')
    msvc=Path(compiler).stem.lower() in ('cl','clang-cl')
    flags=(['/nologo','/std:c++17','/O1','/EHsc','/I'+str(temp),src,'/Fe'+str(binary)]
           if msvc else ['-std=c++17','-O1','-I',str(temp),src,'-o',str(binary)])
    subprocess.run([compiler,*flags],cwd=temp,check=True)
    return subprocess.run([str(binary),str(temp/'frames.bin')],check=True,capture_output=True,text=True).stdout


class ExactHeadwearTint(unittest.TestCase):
    def test_channel_specific_consensus(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);groups=variants()
            table,cardinal,rows=trial(root,groups)
            rear=c.pixel_key(groups[0][1].tobytes())
            self.assertEqual(len(rows),1)
            self.assertEqual(rows[0][0],rear)
            self.assertEqual(rows[0][2],rear)
            self.assertEqual(rows[0][5:],(1,0,0,0))
            self.assertNotIn((rear,1),[r[:2] for r in cardinal])
            # Optional proof is not emitted in an unauthenticated build.
            out=root/'proof.h';out.write_text('unchanged')
            c.write_tinted_headwear(out,());self.assertEqual(out.read_text(),'unchanged')
            self.assertFalse(c.verified_backpack_corpus(root))
            catalogs(root/'character_layers.generated.h',table,cardinal,rows)
            self.assertIn('exact-after-tint',run_cpp(root,root/'character_layers.generated.h',groups))

    def test_hidden_rgb_under_zero_alpha_is_irrelevant(self):
        g=variants();g[1][0].putpixel((0,0),(255,0,40,0))
        with tempfile.TemporaryDirectory() as t:
            self.assertEqual(trial(Path(t),g)[2][0][5:],(1,0,0,0))

    def test_different_coverage_partial_alpha_and_unknown_alias_veto(self):
        for value in ('shape','partial','foreign','eight','single','wrong-side'):
            with self.subTest(case=value),tempfile.TemporaryDirectory() as t:
                g=variants();foreign=None;rear=g[0][1]
                if value=='shape':g[1][0].putpixel((10,10),(5,5,5,255))
                if value=='partial':
                    for row in g:row[0].putpixel((10,10),(5,5,5,110))
                if value=='foreign':foreign=('icons/obj/not_a_worn_sheet.dmi','sample_a',g[0])
                if value=='eight':foreign=('icons/mob/clothing/head/other.dmi','other',g[0]+g[0])
                if value=='single':foreign=('icons/mob/clothing/head/other.dmi','other',[rear])
                if value=='wrong-side':foreign=('icons/mob/clothing/head/other.dmi','other',[rear,*map(tile,(81,82,83))])
                self.assertEqual(trial(Path(t),g,foreign)[2],[])

    def test_pinned_materials_bio_and_reindeer(self):
        # Optional real-art/real-catalog lane; ordinary tests stay asset-free.
        assets=os.environ.get('PRIMERA_TEST_HEADWEAR_ASSETS')
        cat=os.environ.get('PRIMERA_TEST_HEADWEAR_CATALOG')
        if not assets or not cat:self.skipTest('requires full pinned catalog and source checkout')
        assets=Path(assets);self.assertTrue(c.verified_backpack_corpus(assets))
        for name,rear,count in [('bio.dmi',0xa49d8bb8ea5c2711,5),
                              ('costume.dmi',0x7df27b757c0b5c01,2)]:
            with self.subTest(sheet=name):
                sheet=assets/'icons/mob/clothing/head'/name
                rows=[arts for _,dirs,arts in c._cardinal_art_groups(sheet) if dirs==4 and
                      c.pixel_key(arts[1].tobytes())==rear]
                self.assertEqual(len(rows),count)
                with tempfile.TemporaryDirectory() as t:
                    self.assertIn(f'aliases={count} sides=3',run_cpp(Path(t),Path(cat),rows))

    def test_pinned_first_role_conflict_profile_and_visor(self):
        import csv
        from collections import Counter
        from contextlib import ExitStack
        assets=os.environ.get('PRIMERA_TEST_HEADWEAR_ASSETS')
        registry=os.environ.get('PRIMERA_TEST_WARDROBE_REGISTRY')
        if not assets or not registry:self.skipTest('requires pinned source plus original wardrobe CSV archive')
        assets=Path(assets);registry=Path(registry)
        with ExitStack() as stack:
            def read_csv(name):
                return csv.DictReader(stack.enter_context((registry/name).open(encoding='utf-8-sig',newline='')))
            group=next(r for r in read_csv('fallback_groups.csv') if r['role']=='Headwear')
            rows=[r for r in read_csv('layers.csv') if r['role']=='Headwear']
        def candidates(path,key):
            return [(s,arts) for s,dirs,arts in c._cardinal_art_groups(assets/path)
                    if dirs==4 and c.pixel_key(arts[1].tobytes())==key]
        self.assertEqual((group['raw_hash'],group['direction'],group['case_count']),
                         ('7f1a98fa99461b58','n','32'))
        matching=[r for r in rows if r['raw_hash']==group['raw_hash'] and r['direction']=='n']
        self.assertEqual(len({r['case'] for r in matching}),32)
        self.assertTrue(all(r['status']=='fallback' and r['dev_gate']=='UnknownNoMatch'
                            and int(r['cross_role_alias_count'])==4 for r in matching))
        path=group['example_icon'];ns=candidates(path,int(group['raw_hash'],16))
        self.assertEqual(Counter(c.tag(c.family(path),state,path) for state,_ in ns),
                         Counter({('Headwear','None'):32,None:4}))
        self.assertEqual(len({rgba(images[1]) for _,images in ns}),1)
        self.assertGreater(len({rgba(images[0])[3::4] for _,images in ns}),1)
        # Known headwear but unsupported profile: the sprite extends down
        # to the shoulders and cannot be stretched across a head shell.
        profile=[r for r in rows if r['raw_hash']=='106a406acfcac056' and r['direction']=='s']
        self.assertEqual(len(profile),16)
        self.assertTrue(all(r['dev_gate']=='ShellProfile' for r in profile))
        sample=next(arts for state,arts in ns if state==profile[0]['state'])
        self.assertTrue(max(im.getchannel('A').getbbox()[3] for im in sample)>17)
        # Same rear, different opaque coverage: even black can't hide it.
        ri=candidates('icons/mob/clothing/head/helmet.dmi',0xfec57d5ba36b177e)
        self.assertEqual({s for s,_ in ri},{'riot','riotup'})
        coverage=[sum(a!=b for a,b in zip(ri[0][1][d].getchannel('A').tobytes(),
                                          ri[1][1][d].getchannel('A').tobytes())) for d in range(4)]
        self.assertEqual(coverage,[55,0,26,26])
        rr=[r for r in rows if r['icon']=='icons/mob/clothing/head/helmet.dmi'
            and r['state'] in ('riot','riotup')]
        self.assertEqual(Counter((r['status'],r['direction']) for r in rr),
                         Counter({('model','s'):2,('model','e'):2,('model','w'):2,('fallback','n'):2}))



if __name__=='__main__':unittest.main()
