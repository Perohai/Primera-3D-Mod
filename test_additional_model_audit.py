# SPDX-License-Identifier: AGPL-3.0-only
"""Independent real-DMI integration audit for all additional model families."""
from collections import Counter,defaultdict
import json
from pathlib import Path
import unittest

import additional_models as additional
from asset_utils import default_assets_root,fingerprint
from compile_structures import read_sheet
from structure_meshes import Mesh,FACE


def area2(a,b,c):
    x,y,z=(b[i]-a[i] for i in range(3))
    i,j,k=(c[n]-a[n] for n in range(3))
    return (y*k-z*j)**2+(z*i-x*k)**2+(x*j-y*i)**2


class AdditionalAudit(unittest.TestCase):
    def test_catalog(self):
        root=default_assets_root(__file__)
        if not (root/'icons/obj').is_dir():
            self.skipTest('Set PRIMERA_ROOT to pinned Primera')
        structures=json.loads((Path(__file__).parent/'models/primera.json').read_text(encoding='utf8'))['structures']
        candidates=structures|additional.items()
        definitions=defaultdict(set);paths=Counter()
        for path,row in candidates.items():
            icon,state,*_=row
            style=additional.recipe(path,icon,state)
            if style:
                definitions[icon].add((style,state))
                paths[style]+=1
                if path.startswith('/obj/item/'):
                    self.assertEqual(additional.kind(style,54),68,path)
                else:
                    self.assertNotEqual(additional.kind(style,54),68,path)
        self.assertEqual(set(paths),set(additional.owners()))
        stats=defaultdict(Counter);keyStyles=defaultdict(set)
        for icon,entries in definitions.items():
            self.assertTrue((root/icon).is_file(),icon)
            image,states=read_sheet(root/icon)
            for style,state in entries:
                self.assertIn(state,states,(icon,state,style))
                for actual,_ in [(state,False),*additional.variants(style,state,states)]:
                    for direction,rect in states[actual]:
                        tile=image.crop(rect)
                        if tile.getchannel('A').getextrema()[1]<=8:continue
                        key=(fingerprint(tile),*tile.size)
                        keyStyles[key].add(style)
                        row=stats[additional.owners()[style].__name__]
                        row['frames']+=1
                        mesh=Mesh(tile);additional.build(mesh,style,actual,direction)
                        faces=len(mesh.faces)
                        row['faces']+=faces
                        row['maxQuads']=max(row['maxQuads'],faces)
                        self.assertGreater(faces,0,(icon,actual,style))
                        self.assertLessEqual(faces,600 if style=='wooden_barricade' else 500,(icon,actual,style,faces))
                        for data in mesh.faces:
                            face=FACE.unpack(data)
                            vertices=[tuple(value/64 for value in face[j:j+3]) for j in range(0,12,3)]
                            self.assertGreater(max(area2(*[vertices[i] for i in ids]) for ids in ((0,1,2),(0,2,3))),1e-10,
                                               (icon,actual,style,"degenerate quad"))
                            self.assertTrue(all(abs(x)<=64 and abs(y)<=64 and -2<=z<=64 for x,y,z in vertices),
                                            (icon,actual,style,vertices))
                            self.assertGreater(face[-1],0,(icon,actual,style,"invisible face"))
        for style,count in paths.items():stats[additional.owners()[style].__name__]['types']+=count
        for module,counts in sorted(stats.items()):
            counts['styles']=sum(1 for s in paths if additional.owners()[s].__name__==module)
            print(module,dict(counts))
        shared={k:v for k,v in keyStyles.items() if len(v)>1}
        print(f"Distinct candidate hashes: {len(keyStyles)}; ambiguous across new styles: {len(shared)} "
              "(compiler must drop rather than choose arbitrarily)")
        # Final generated MDL1 resource is checked separately; source counts
        # aren't necessarily the number of successful runtime bindings.


if __name__=='__main__':
    unittest.main()
