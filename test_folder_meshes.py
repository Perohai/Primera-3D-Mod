# SPDX-License-Identifier: AGPL-3.0-only
"""Independent registration, exact-art and topology checks for empty folders."""
from collections import Counter
from pathlib import Path
import re
import unittest
from PIL import Image
import additional_models as registry
from asset_utils import default_assets_root, fingerprint
from compile_structures import read_sheet, remove_portable_conflicts
from folder_meshes import FRAMES, TYPES, STYLE, ICON, build, recipe
from structure_glb import glb
from structure_meshes import FACE, Mesh

class FolderContract(unittest.TestCase):
    def test_only_five_registered_standalone_states(self):
        self.assertEqual(len(TYPES), 5)
        for path, state in TYPES.items():
            self.assertEqual(registry.items()[path], (ICON, state, '', 0, 0))
            self.assertEqual(registry.recipe(path, ICON, state), STYLE)
            self.assertEqual(registry.kind(STYLE, 54), 68)
            self.assertEqual(list(registry.variants(STYLE, state, set(FRAMES)|{'folder_paper'})), [])
            for wrong in ('folder_paper', 'folder_sred', 'folder_sblue', 'folder_syndie', 'folder_open'):
                self.assertIsNone(recipe(path, ICON, wrong))
            self.assertIsNone(recipe('/obj/item/pen', ICON, state))
            self.assertIsNone(recipe(path, 'icons/mob/inhands/misc.dmi', state))
        source = Path(__file__).with_name('folder_frames.h').read_text(encoding='utf8')
        self.assertEqual({int(n,16) for n in re.findall(r'case 0x([0-9a-f]+)ull:', source)}, set(FRAMES.values()))
        image=Image.new('RGBA',(32,32),(120,0,0,255))
        with self.assertRaisesRegex(ValueError, 'Unreviewed folder'):
            build(Mesh(image), STYLE, 'folder', 0)
        # A collision with an existing model must not claim a folder instead.
        candidates={(x,32,32): STYLE for x in FRAMES.values()}
        occupied={(FRAMES['folder'],32,32)}
        remove_portable_conflicts(candidates, set(), occupied)
        self.assertEqual(len(candidates),4)
        self.assertFalse(candidates.keys() & occupied)

    def test_closed_mesh_exact_top_mask_native_uv_and_paper_fallback(self):
        path=default_assets_root(__file__)/ICON
        if not path.is_file():
            self.skipTest('Set PRIMERA_ROOT to pinned Primera')
        sheet, states=read_sheet(path)
        paper=sheet.crop(states['folder_paper'][0][1])
        for state, h in FRAMES.items():
            with self.subTest(state=state):
                self.assertEqual(len(states[state]),1)
                d, rect=states[state][0]
                tile=sheet.crop(rect)
                self.assertEqual((d, tile.size, fingerprint(tile)), (0,(32,32),h))
                combined=Image.alpha_composite(tile,paper)
                self.assertNotIn(fingerprint(combined), FRAMES.values())
                for different in (paper, combined):
                    with self.assertRaisesRegex(ValueError,'Unreviewed folder'):
                        build(Mesh(different), STYLE,state,0)
                model=Mesh(tile)
                self.assertEqual(build(model,STYLE,state,d),0)
                self.assertGreater(len(glb(model,state)),128)
                edges=Counter()
                vertices=set()
                sampled=Counter()
                for data in model.faces:
                    f=FACE.unpack(data)
                    points=[tuple(f[i:i+3]) for i in range(0,12,3)]
                    vertices.update(points)
                    self.assertEqual(len(set(points)),4)
                    for p,q in zip(points, points[1:]+points[:1]):
                        edges[p,q]+=1
                    if all(p[2]>0 for p in points):
                        u,v,s,t=(round(a*32/65535) for a in f[12:16])
                        # Source art projects 1:1 onto the entire cover, even
                        # over the crease. Neither corner is an invisible quad.
                        x0,y0,x1,y1=tile.getbbox()
                        for p,(x,y) in zip(points, [(u,v),(s,v),(s,t),(u,t)]):
                            self.assertEqual(p[:2],(round(64*.59*(x-(x0+x1)*.5)),
                                                    round(64*.59*(y-(y0+y1)*.5))))
                        sampled.update((x,y) for x in range(u,s) for y in range(v,t))
                    else:
                        u,v,s,t=f[12:16]
                        self.assertEqual((u,v),(s,t))
                        self.assertGreater(tile.getpixel((int(u*32/65535),int(v*32/65535)))[3],8)
                self.assertTrue(all(n==1 and edges[q,p]==1 for (p,q),n in edges.items()))
                self.assertLessEqual(len(model.faces),40)
                self.assertEqual(min(p[2] for p in vertices),0)
                self.assertLess(max(p[2] for p in vertices)/64,1)
                self.assertEqual(sampled,Counter((x,y) for x in range(32) for y in range(32)
                                                if tile.getpixel((x,y))[3]>8))

if __name__=='__main__':
    unittest.main()
