# SPDX-License-Identifier: AGPL-3.0-only
"""20 exact archived kitty phase receipts and 40 real live-tint controls."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import struct
from PIL import Image
from asset_utils import fingerprint
from prepare_gags_qa import Sources,norm,PIN
from prepare_mannequin_qa import base,layer_order,WHITE,DIRECTIONS,BODY,SKIN
from wardrobe_qa import pinned_frame
from gags_material_matrix import parse_rows,write_json

ICON='icons/mob/clothing/head/costume.dmi';STATE='kitty'
TINTS={'white':WHITE,'hair-grey':0xff999999,'hair-blue':0xffe5b865}
def fp(raw):return fingerprint(Image.frombytes('RGBA',(32,32),raw))
def tinted(raw,tint):
    rgba=tint.to_bytes(4,'little')
    return norm(bytes((v*rgba[i%4]+127)//255 for i,v in enumerate(raw)))
def prepare(assets,registry,out,repo=None):
    src=Sources(assets,repo or assets)
    with registry.open(encoding='utf-8-sig',newline='') as f:
        rows=[r for r in csv.DictReader(f) if r['icon']==ICON and r['state']==STATE]
    if len(rows)!=20 or {(int(r['phase']),r['direction'])for r in rows}!={(p,d)for p in range(5)for d in DIRECTIONS}:
        raise ValueError('expected exactly 5 phases x4 original receipts')
    by={(int(r['phase']),r['direction']):r for r in rows};art={};sha=set()
    for p in range(5):
        for d,side in enumerate(DIRECTIONS):
            im,raw,digest,dirs,count=pinned_frame(src,ICON,STATE,p,d);sha.add(digest)
            if im.size!=(32,32) or dirs!=4 or count!=5 or f'{fp(raw):016x}'!=by[p,side]['raw_hash']:
                raise ValueError('archived animation receipt differs from source')
            art[p,d]=raw
    if len(sha)!=1:raise ValueError('DMI changed')
    if len({art[p,0]for p in (0,1,3,4)})!=1 or art[2,0]==art[0,0]:raise ValueError('ambiguous front missing')
    bodies={}
    for d in range(4):
        parts=[]
        for item in sorted(base('m'),key=layer_order):
            im,raw,_,_,_=pinned_frame(src,item[0],item[1],0,d)
            if im.getchannel('A').getbbox():parts.append((raw,item[2]))
        bodies[d]=parts
    # Exact native body alternatives: observed S/N head art equals either
    # male or female source, but the actual synthetic skin tint preserves
    # hidden E/W alpha and RGB differences. No inference from the torso.
    heads=[[tinted(norm(src.tile(BODY,'human_head_'+sex,d)[0].tobytes()),SKIN)
            for d in range(4)]for sex in 'mf']
    counterfactual={}
    for d,side in enumerate(DIRECTIONS):
        a,b=heads[0][d],heads[1][d]
        counterfactual[side]=[{'x':i%32,'y':i//32,'male_rgba':list(a[4*i:4*i+4]),
                              'female_rgba':list(b[4*i:4*i+4])}
                              for i in range(1024)if a[4*i:4*i+4]!=b[4*i:4*i+4]]
    if counterfactual['s'] or counterfactual['n'] or len(counterfactual['e'])!=2 or len(counterfactual['w'])!=2:
        raise ValueError('pinned body-hidden proof changed')
    cases={};payload=bytearray()
    for p in range(5):
        for d,side in enumerate(DIRECTIONS):
            name=by[p,side]['case'];idx=len(bodies[d]);tail=f'-l{idx:02d}-{side}'
            if not name.endswith(tail):raise ValueError('archived target index')
            for tag,tint in TINTS.items():
                key=name if tag=='white' else f'wardrobe-headwear-kitty-{tag}-p{p}{tail}'
                layers=bodies[d]+[(art[p,d],tint)]
                cases[key]={'original_id':name,'phase':p,'native':d,'tint':tag,'value':tint,
                            'negative':d in (0,1),'source_phase_ambiguous':d==0 and p!=2,
                            'body_hidden_control':d==1 or (d==0 and p==2),'raw_hash':f'{fp(art[p,d]):016x}',
                            'atlas_hashes':[f'{fp(tinted(art[p,k],tint)):016x}'for k in range(4)]}
                label=key.encode('ascii');payload.extend(struct.pack('<HBBBB',len(label),d,1,0,len(layers))+label)
                for raw,col in layers:payload.extend(struct.pack('<HHIQ',32,32,col,fp(raw))+raw)
    if len(cases)!=60 or sum(r['source_phase_ambiguous']for r in cases.values())!=12 or sum(r['body_hidden_control']for r in cases.values())!=18:raise ValueError('kitty cohort drift')
    data=struct.pack('<4sI',b'MNQ1',len(cases))+payload
    out.mkdir(parents=True,exist_ok=False);(out/'mannequin-input.bin').write_bytes(data)
    write_json(out/'kitty.json',{'pin':PIN,'icon':ICON,'state':STATE,'dmi_sha256':sha.pop(),'input_sha256':hashlib.sha256(data).hexdigest(),'body_counterfactual':counterfactual,'cases':cases})
    print('60 receipts: 20 white archived +40 live tint; 30 E/W positive,18 body-hidden,12 phase-ambiguous')
def audit(fixture,native,output,require_positive=False):
    m=json.loads((fixture/'kitty.json').read_text())
    if hashlib.sha256((fixture/'mannequin-input.bin').read_bytes()).hexdigest()!=m['input_sha256']:raise ValueError('wrong input')
    if not (native/'wardrobe-mode.txt').read_text(encoding='utf-8-sig').startswith('full-D3D9:'):raise ValueError('full D3D9 required')
    with (native/'wardrobe.tsv').open(encoding='utf-8',newline='') as f:r=parse_rows(csv.DictReader(f,delimiter='\t'),lambda x:x['case'],m['cases'])
    with (native/'metrics.tsv').open(encoding='utf-8',newline='') as f:v=parse_rows(csv.DictReader(f,delimiter='\t'),lambda x:(x['case'],int(x['elevation']),int(x['octant'])),{(n,0,d)for n in m['cases']for d in range(8)})
    results={};defects=[];shapes={};bit=1<<7
    for n,info in m['cases'].items():
        row=r[n];ok=bool(int(row['model']));results[n]={'accepted':ok,'negative':info['negative'],'phase':info['phase'],'tint':info['tint'],'faces':int(row['faces'])}
        if int(row['native'])!=info['native'] or int(row['raw_hash'],16)!=int(info['raw_hash'],16):defects.append([n,'source identity mismatch'])
        if ok and info['negative']:defects.append([n,'ambiguous source phase or hidden body admitted'])
        if require_positive and not info['negative'] and not ok:defects.append([n,'qualified E/W body/phase missing'])
        if not ok:continue
        expected_faces=(137,136,141,135,139)[info['phase']]
        if int(row['faces'])!=expected_faces or not int(row['geometry_hash'],16) or not int(row['row_valid']) or int(row['native_mismatch']) or int(row['backing_mismatch']) or int(row['eye_other']):defects.append([n,'profile/native/backing/eyes'])
        for i,d in enumerate(DIRECTIONS):
            if int(row['atlas_'+d],16)!=int(info['atlas_hashes'][i],16) or (int(row['approx_color_'+d])|int(row['borrowed_garment_'+d]))&bit: defects.append([n,'wrong/guessed atlas '+d])
        for d in range(8):
            x=v[n,0,d]
            if not all((int(x['model']),int(x['pick']),int(x['visible']),int(x['roles'])&bit,int(x['regions'])==126,int(x['actual_facing'])==info['native'])):defects.append([n,d,'whole body/hat/Cid mismatch'])
        key=(info['phase'],info['native']);geom=(row['geometry_hash'],row['faces'])
        if shapes.setdefault(key,geom)!=geom:defects.append([n,'geometry changed with tint only'])
    write_json(output,{'cases':results,'defects':defects,'accepted':sum(x['accepted']for x in results.values())})
    print('kitty',sum(x['accepted']for x in results.values()),'/',len(results),'defects',len(defects))
    if defects:raise ValueError('see report')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);sub=p.add_subparsers(dest='cmd',required=True)
    a=sub.add_parser('prepare');a.add_argument('assets',type=Path);a.add_argument('registry',type=Path);a.add_argument('output',type=Path);a.add_argument('--pinned-repo',type=Path)
    a=sub.add_parser('audit');a.add_argument('fixture',type=Path);a.add_argument('native',type=Path);a.add_argument('output',type=Path);a.add_argument('--require-positive',action='store_true')
    a=p.parse_args()
    if a.cmd=='prepare':prepare(a.assets,a.registry,a.output,a.pinned_repo)
    else:audit(a.fixture,a.native,a.output,a.require_positive)
