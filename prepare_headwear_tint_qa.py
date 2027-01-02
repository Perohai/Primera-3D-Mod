# SPDX-License-Identifier: AGPL-3.0-only
"""Build a tiny pinned MNQ1 source receipt set for live-tint headwear ambiguity.
No rendering, server or game. Keep the fixture local. Supply mannequin-input.bin
to the existing Windows check_first_person offline harness in full wardrobe mode.
The expected atlas hashes describe tint(source) (not replacement inventory art).
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import struct
from PIL import Image
from asset_utils import fingerprint
from prepare_gags_qa import PIN, Sources, norm
from prepare_mannequin_qa import WHITE, base, layer_order

# Byte order R,G,B,A (R low), as received by the actual renderer.
TABLE=[
    ('bio',('bio','bio_cmo'),(('black',0xff000000),('white',WHITE))),
    ('costume',('hardhat0_reindeer','hardhat1_reindeer'),
         (('cyan',0xffffff00),('cyan-r1',0xffffff01),('white',WHITE))),
    ('helmet',('riot','riotup'),(('black',0xff000000),('white',WHITE))),
]
def audit(fixture,render,output):
    from gags_material_matrix import parse_rows, write_json
    m=json.loads((fixture/'headwear-tints.json').read_text(encoding='utf-8'))
    if m['pin']!=PIN or hashlib.sha256((fixture/'mannequin-input.bin').read_bytes()).hexdigest()!=m['sha256']:
        raise ValueError('native input differs from the source manifest')
    # Projection-only is intentionally ineligible for framebuffer claims.
    mode=(render/'wardrobe-mode.txt').read_text(encoding='utf-8').strip()
    if not mode.startswith('full-D3D9:'):raise ValueError('full D3D9 readback required')
    with (render/'wardrobe.tsv').open(encoding='utf-8',newline='') as f:
        rows=parse_rows(csv.DictReader(f,delimiter='\t'),lambda r:r['case'],m['cases'])
    with (render/'metrics.tsv').open(encoding='utf-8',newline='') as f:
        views=parse_rows(csv.DictReader(f,delimiter='\t'),lambda r:(r['case'],int(r['elevation']),int(r['octant'])),
                         {(k,0,d) for k in m['cases'] for d in range(8)})
    out={};issues=[];bit=1<<7
    for k,r in rows.items():
        source=m['cases'][k];cams=[views[k,0,d] for d in range(8)]
        ok=bool(int(r['model']));expected=source['can_merge_source_colours']
        if any(int(v['model'])!=int(ok) or int(v['native'])!=1 for v in cams):issues.append([k,'camera receipt mismatch'])
        if ok:
            if not expected:issues.append([k,'unsafe admission of distinct projected sources'])
            if not int(r['row_valid']) or not int(r['faces']) or not int(r['geometry_hash'],16) or int(r['native_mismatch']):
                issues.append([k,'missing geometry/native texels'])
            if int(r['eye_other']) or int(r['backing_mismatch']):issues.append([k,'eye or backing leakage'])
            for i,side in enumerate('snew'):
                if int(r['atlas_'+side],16)!=int(source['tinted_hashes'][i],16):
                    issues.append([k,'source atlas mismatch '+side])
                if (int(r['approx_color_'+side])|int(r['borrowed_garment_'+side]))&bit:
                    issues.append([k,'approximated/borrowed headwear '+side])
            if any(not int(v['pick']) or not int(v['visible']) or int(v['actual_facing'])!=1 or int(v['regions'])!=126 for v in cams):
                issues.append([k,'loss of body, pixels, facing or Cid'])
        out[k]={'accepted':ok,'can_merge_colour':expected,'reason':int(r['reason']),'faces':int(r['faces'])}
    write_json(output,{'suite':'headwear-full-d3d9','input_sha256':m['sha256'],'cases':out,'defects':issues,
                       'accepted':sum(r['accepted'] for r in out.values()),
                       'unresolved_safe_colour_opportunities':[k for k,r in out.items() if r['can_merge_colour'] and not r['accepted']]})
    print(len(out),'IDs,',sum(r['accepted'] for r in out.values()),'models,',len(issues),'defects')
    if issues:raise ValueError('see report '+str(output))


def make(assets,repo,out):
    src=Sources(assets,repo or assets); manifest={};body={};payload=bytearray()
    for sex in 'mf':
        values=[]
        for row in sorted(base(sex),key=layer_order):
            im,_=src.tile(row[0],row[1],1)
            if im.getchannel('A').getbbox():values.append((im,row[2]))
        body[sex]=values
    for sheet,states,tints in TABLE:
        dmi=f'icons/mob/clothing/head/{sheet}.dmi'
        for state in states:
            images=[src.tile(dmi,state,side)[0] for side in range(4)]
            for lab,tint in tints:
                t=tint.to_bytes(4,'little');hashes=[]
                for im in images:
                    # Native tint rounds to nearest, not the floor used by GAGS.
                    raw=norm(bytes((c*t[i%4]+127)//255 for i,c in enumerate(im.tobytes())))
                    hashes.append(f'{fingerprint(Image.frombytes("RGBA",im.size,raw)):016x}')
                for sex,parts in body.items():
                    label=f'wardrobe-headwear-tint-{state}-{lab}-{sex}-l{len(parts):02d}-n'
                    name=label.encode('ascii')
                    rows=parts+[(images[1],tint)]
                    manifest[label]={'sheet':dmi,'state':state,'sex':sex,'tint':lab,'value':tint,
                                     'side':'n','tinted_hashes':hashes,
                                     'can_merge_source_colours':(sheet,lab) in (('bio','black'),('costume','cyan'))}
                    payload.extend(struct.pack('<HBBBB',len(name),1,1,0,len(rows))+name)
                    for im,colour in rows:
                        raw=norm(im.tobytes())
                        payload.extend(struct.pack('<HHIQ',32,32,colour,fingerprint(im))+raw)
    out.mkdir(parents=True,exist_ok=False)
    data=struct.pack('<4sI',b'MNQ1',len(manifest))+payload
    (out/'mannequin-input.bin').write_bytes(data)
    (out/'headwear-tints.json').write_text(json.dumps({'pin':PIN,'sha256':hashlib.sha256(data).hexdigest(),
            'cases':manifest},indent=2)+'\n',encoding='utf-8')
    print(len(manifest),'headwear source receipts; no D3D or BYOND run')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);cmd=p.add_subparsers(dest='cmd',required=True)
    prep=cmd.add_parser('prepare');prep.add_argument('assets',type=Path);prep.add_argument('output',type=Path)
    prep.add_argument('--pinned-repo',type=Path)
    view=cmd.add_parser('audit');view.add_argument('fixture',type=Path);view.add_argument('render',type=Path);view.add_argument('report',type=Path)
    a=p.parse_args()
    if a.cmd=='prepare':make(a.assets,a.pinned_repo,a.output)
    else:audit(a.fixture,a.render,a.report)
