# SPDX-License-Identifier: AGPL-3.0-only
"""Independent stage-2 source receipts for service buttondown_slacks.

Actual DM outfit core: uniform, vest and laceups. Use the original 16-ID
wardrobe smoke separately. This fixture has GAGS-specific evidence and fresh
palettes. Distinguishes source identity, partial per-side material proof,
whole body admission, and independent gear roles. Not a spawn/game run.
"""
import argparse
import hashlib
import json
from pathlib import Path
import random
import struct
from PIL import Image
from asset_utils import fingerprint
from prepare_gags_qa import Sources,norm,palette
from prepare_bartender_smoke import verify,PALETTE
from prepare_mannequin_qa import base,layer_order,WHITE,DIRECTIONS
from gags_material_matrix import write_json,PIN

ICON='icons/mob/clothing/under/shorts_pants_shirts.dmi'
CONFIG='buttondown_slacks_worn'
STATE='buttondown_slacks'
def fp(raw):return f'{fingerprint(Image.frombytes("RGBA",(32,32),raw)):016x}'
def palette_rows(seed,extra):
    native=['#'+bytes(p).hex() for p in palette(PALETTE)]
    def with_slot(i,c):
        p=list(native);p[i]=c;return ''.join(p)
    out=[('service',''.join(native)),
         ('grey',with_slot(0,'#b3b3b3')),('near',with_slot(0,'#b3b3b4')),
         ('blue',with_slot(0,'#65b8e5')),('service-return',''.join(native)),
         ('buckle-a',with_slot(1,'#e93b7d')),('buckle-b',with_slot(1,'#223b91')),
         ('buckle-a-return',with_slot(1,'#e93b7d')),
         ('belt',with_slot(2,'#a2da3b')),('slacks',with_slot(3,'#25b7d4'))]
    rng=random.Random(seed)
    out += [('rnd'+str(i),''.join('#%06x'%rng.randrange(1<<24) for _ in range(4))) for i in range(extra)]
    return out

def observations(src,palettes):
    matrix={};info=None
    for key,pal in palettes:matrix[key],info=src.compose(ICON,CONFIG,STATE,pal)
    a,b=matrix['buckle-a'],matrix['buckle-b']
    footprint=[sum(f[i:i+4]!=g[i:i+4] for i in range(0,4096,4)) for f,g in zip(a,b)]
    if footprint!=[1,0,1,1]:
        raise ValueError(f'pinned independently visible buckle footprint changed: {footprint}')
    if matrix['buckle-a']!=matrix['buckle-a-return'] or matrix['service']!=matrix['service-return']:
        raise ValueError('palette A/B/A drift')
    # Hidden channels are excluded for every case sharing native bytes, not
    # just the two chosen examples. North never proves the buckle elsewhere.
    hidden={}
    for label,fs in matrix.items():
        for d in range(4):
            others=[v for v in matrix.values() if v[d]==fs[d]]
            hidden[label,d]=sum(any(v[i]!=fs[i] for v in others)<<i for i in range(4))
            if d==1:hidden[label,d]|=13
    return matrix,hidden,footprint,info

def make(assets,out,repo=None,extra=3,seed=270102):
    if not 0<=extra<=16:raise ValueError('additional palette count')
    src=Sources(assets,repo or assets);dm=verify(src)
    palettes=palette_rows(seed,extra);m,h,foot,info=observations(src,palettes);gpu=bytearray();cpu=bytearray();cases={}
    source_gear=[(60,'icons/mob/clothing/feet.dmi','laceups','Shoes'),(70,'icons/mob/clothing/suits/armor.dmi','armoralt','Outer')]
    for sex in 'mf':
        for label,cols in palettes:
            frames=m[label]
            # Both bodies wear the same NO_FEMALE_UNIFORM receipt. The core
            # captures both genuine extra garments for service and two dyes.
            stages=['uniform','core'] if label in ('service','service-return','blue','buckle-a','buckle-b','buckle-a-return') else ['uniform']
            for st in stages:
                for d,side in enumerate(DIRECTIONS):
                    parts=[]
                    for rec in base(sex):
                        im,_=src.tile(rec[0],rec[1],d)
                        if im.getchannel('A').getbbox():parts.append((layer_order(rec),norm(im.tobytes()),rec[2],False))
                    parts.append((30,frames[d],WHITE,True));gear={}
                    if st=='core':
                        for order,icon,state,role in source_gear:
                            im,_=src.tile(icon,state,d);raw=norm(im.tobytes())
                            if not any(raw[3::4]):raise ValueError('unexpected blank core gear')
                            parts.append((order,raw,WHITE,False));gear[role]=fp(raw)
                    parts.sort(key=lambda x:x[0]);idx=next(i for i,x in enumerate(parts) if x[3])
                    key=f'gags-uniform-mat-bartender-{sex}-{st}-{label}-l{idx:02d}-{side}';tag=key.encode('ascii')
                    if key in cases:raise ValueError('duplicate ID')
                    cases[key]={'family':'bartender','fit':sex,'mask':None,'stage':st,
                                'variant':label,'palette':cols,'direction':d,'forbidden_sides':h[label,d],
                                'expected_role':'Uniform','hashes':[fp(f) for f in frames],'gear':gear}
                    cpu.extend(struct.pack('<BBB',len(tag),d,h[label,d])+tag+b''.join(frames))
                    gpu.extend(struct.pack('<HBBBB',len(tag),d,1,0,len(parts))+tag)
                    for _,raw,tint,_ in parts:gpu.extend(struct.pack('<HHIQ',32,32,tint,int(fp(raw),16))+raw)
    count=len(cases);a=struct.pack('<4sH',b'GPM1',count)+cpu;b=struct.pack('<4sI',b'MNQ1',count)+gpu
    out.mkdir(parents=True,exist_ok=False);(out/'matrix.gpm').write_bytes(a);(out/'mannequin-input.bin').write_bytes(b)
    write_json(out/'matrix.json',{'schema':1,'pin':PIN,'count':count,
               'source_sha256':hashlib.sha256(a).hexdigest(),'mannequin_sha256':hashlib.sha256(b).hexdigest(),
               'dm_sources':dm,'recipe':info,'buckle_changed_pixels':dict(zip(DIRECTIONS,foot)),
               'seed':seed,'extra_palettes':extra,'cases':cases})
    print(count,'IDs, actual N buckle ambiguity:',foot)


def audit_gear(fixture,render,report):
    import csv
    from gags_material_matrix import parse_rows
    from mannequin_qa import ROLE_BITS
    m=json.loads((fixture/'matrix.json').read_text(encoding='utf-8'))
    with (render/'metrics.tsv').open(encoding='utf-8',newline='') as f:
        rows=parse_rows(csv.DictReader(f,delimiter='\t'),lambda r:(r['case'],int(r['elevation']),int(r['octant'])),
                        {(n,0,a) for n in m['cases'] for a in range(8)})
    counts={};defects=[]
    for k,source in m['cases'].items():
        wanted=sum(1<<ROLE_BITS[r] for r in ['Uniform',*source['gear']])
        ok=bool(int(rows[k,0,0]['model']))
        for a in range(8):
            row=rows[k,0,a]
            if int(row['model'])!=ok:raise ValueError(f'camera admission drift {k}')
            if ok and (wanted & int(row['roles']))!=wanted: defects.append([k,a,'missing required garment role'])
        c=counts.setdefault(source['stage'],{'accepted':0,'total':0});c['total']+=1;c['accepted']+=ok
    write_json(report,{'counts':counts,'defects':defects,'notes':'Role-bit evidence, not proof of each gear atlas.'})
    print('gear roles:',counts,len(defects),'defects')
    if defects:raise ValueError('missing gear roles')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);cs=p.add_subparsers(dest='cmd',required=True)
    a=cs.add_parser('prepare');a.add_argument('assets',type=Path);a.add_argument('output',type=Path)
    a.add_argument('--pinned-repo',type=Path);a.add_argument('--extra-palettes',type=int,default=3);a.add_argument('--seed',type=int,default=270102)
    a=cs.add_parser('roles');a.add_argument('fixture',type=Path);a.add_argument('render',type=Path);a.add_argument('report',type=Path)
    p=p.parse_args()
    if p.cmd=='prepare':make(p.assets,p.output,p.pinned_repo,p.extra_palettes,p.seed)
    else:audit_gear(p.fixture,p.render,p.report)
