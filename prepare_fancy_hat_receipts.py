# SPDX-License-Identifier: AGPL-3.0-only
"""Four exact archived fancy_hat receipt IDs and four source mutation negatives.
Build from pinned DMI and the same original isolated male base stack. No game.
The supplied registry is an ID/hash reference only, not the stage5 baseline.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import struct
from PIL import Image
from asset_utils import fingerprint
from prepare_gags_qa import Sources,norm,PIN
from prepare_mannequin_qa import base,layer_order,WHITE,DIRECTIONS,layer
from gags_material_matrix import parse_rows,write_json

ICON='icons/mob/clothing/head/costume.dmi'
STATE='fancy_hat'
def fp(raw):return fingerprint(Image.frombytes('RGBA',(32,32),raw))
def prepare(assets,registry,out,repo=None):
    src=Sources(assets,repo or assets)
    with registry.open(encoding='utf-8-sig',newline='') as f:
        rows=[r for r in csv.DictReader(f) if r['icon']==ICON and r['state']==STATE and r['phase']=='0']
    if len(rows)!=4 or {r['direction']for r in rows}!=set(DIRECTIONS):raise ValueError('expected four archived source IDs')
    ids={r['direction']:r for r in rows};frames=[];shas=set()
    for d,side in enumerate(DIRECTIONS):
        im,sha=src.tile(ICON,STATE,d);raw=norm(im.tobytes());frames.append(raw);shas.add(sha)
        if f'{fp(raw):016x}'!=ids[side]['raw_hash']:raise ValueError('archived native source hash changed')
    if len(shas)!=1:raise ValueError('DMI source drift')
    payload=bytearray();cases={}
    for d,side in enumerate(DIRECTIONS):
        details=[]
        for rec in sorted(base('m'),key=layer_order):
            im,_=src.tile(rec[0],rec[1],d)
            if im.getchannel('A').getbbox():details.append((norm(im.tobytes()),rec[2]))
        idx=len(details);wanted=f'-l{idx:02d}-{side}'
        name=ids[side]['case']
        if not name.endswith(wanted):raise ValueError('archived target slot mismatch')
        for negative in (False,True):
            raw=frames[d]
            if negative:
                b=bytearray(raw);i=next(i for i in range(0,4096,4) if b[i+3]==255)
                b[i]^=1;raw=bytes(b);n=f'wardrobe-headwear-fancy-hat-rgb-negative{wanted}'
            else:n=name
            layers=details+[(raw,WHITE)];key=n.encode('ascii')
            payload.extend(struct.pack('<HBBBB',len(key),d,1,0,len(layers))+key)
            for data,tint in layers:payload.extend(struct.pack('<HHIQ',32,32,tint,fp(data))+data)
            cases[n]={'original_id':name if not negative else None,'negative':negative,'native':d,'native_hash':f'{fp(raw):016x}',
                      'exact_atlas':[f'{fp(f):016x}'for f in frames] if not negative else []}
    mnq=struct.pack('<4sI',b'MNQ1',len(cases))+payload
    out.mkdir(parents=True,exist_ok=False);(out/'mannequin-input.bin').write_bytes(mnq)
    write_json(out/'fancy-hat.json',{'pin':PIN,'source':ICON,'state':STATE,'dmi_sha256':shas.pop(),'input_sha256':hashlib.sha256(mnq).hexdigest(),'cases':cases})
    print('4 exact archived +4 same-alpha RGB mutation controls; no rendering')

def audit(fixture,native,out):
    m=json.loads((fixture/'fancy-hat.json').read_text())
    if hashlib.sha256((fixture/'mannequin-input.bin').read_bytes()).hexdigest()!=m['input_sha256']:raise ValueError('input mismatch')
    if not (native/'wardrobe-mode.txt').read_text(encoding='utf-8-sig').startswith('full-D3D9:'):
        raise ValueError('full native atlas evidence required')
    with (native/'wardrobe.tsv').open(encoding='utf-8',newline='') as f:r=parse_rows(csv.DictReader(f,delimiter='\t'),lambda x:x['case'],m['cases'])
    with (native/'metrics.tsv').open(encoding='utf-8',newline='') as f:v=parse_rows(csv.DictReader(f,delimiter='\t'),lambda x:(x['case'],int(x['elevation']),int(x['octant'])),{(n,0,d)for n in m['cases']for d in range(8)})
    defects=[];cases={};bit=1<<7
    for name,info in m['cases'].items():
        row=r[name];ok=bool(int(row['model']));cases[name]={'accepted':ok,'negative':info['negative'],'faces':int(row['faces'])}
        if int(row['native'])!=info['native'] or int(row['raw_hash'],16)!=int(info['native_hash'],16):defects.append([name,'received ID/frame mismatch'])
        if info['negative'] and ok:
            defects.append([name,'unsupported RGB mutation admitted']);continue
        if not ok:continue
        if int(row['faces'])!=491 or not int(row['row_valid']) or int(row['native_mismatch']) or int(row['backing_mismatch']) or int(row['eye_other']):
            defects.append([name,'expected exact fanciful hat geometry/native backing/eye mismatch'])
        for i,side in enumerate(DIRECTIONS):
            if int(row['atlas_'+side],16)!=int(info['exact_atlas'][i],16) or (int(row['approx_color_'+side])|int(row['borrowed_garment_'+side]))&bit:
                defects.append([name,'wrong/guessed atlas '+side])
        for d in range(8):
            c=v[name,0,d]
            if not all((int(c['model']),int(c['pick']),int(c['visible']),int(c['roles'])&bit,int(c['regions'])==126,int(c['actual_facing'])==info['native'])):
                defects.append([name,d,'body/hat/Cid not retained'])
    write_json(out,{'cases':cases,'defects':defects,'native_exact_count':sum(x['accepted'] for x in cases.values())})
    print('fancy hat native:',sum(x['accepted']for x in cases.values()),'/',len(cases),'defects',len(defects))
    if defects:raise ValueError('see report')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);sub=p.add_subparsers(dest='cmd',required=True)
    a=sub.add_parser('prepare');a.add_argument('assets',type=Path);a.add_argument('registry',type=Path);a.add_argument('output',type=Path);a.add_argument('--pinned-repo',type=Path)
    a=sub.add_parser('audit');a.add_argument('fixture',type=Path);a.add_argument('native',type=Path);a.add_argument('output',type=Path)
    a=p.parse_args()
    if a.cmd=='prepare':prepare(a.assets,a.registry,a.output,a.pinned_repo)
    else:audit(a.fixture,a.native,a.output)
