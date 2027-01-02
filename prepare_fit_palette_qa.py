# SPDX-License-Identifier: AGPL-3.0-only
"""Independent pinned fit/color stage-3 receipts. CPU source oracle + MNQ1.

Canonical jumpsuit/skirt (real female masks), jeans and labcoat; include a
few distinct female mask and alternate recipe controls. Never infer hidden
material from the body or another actor. All fixtures use real DM/JSON/DMI
source, not a sample drawn from production generated tables.
"""
import argparse
from collections import Counter
import hashlib
from pathlib import Path
import random
import struct

from PIL import Image, ImageChops
from asset_utils import fingerprint
from gags_material_matrix import write_json,PIN
from prepare_gags_qa import Sources,norm
from prepare_mannequin_qa import base,layer_order,WHITE,DIRECTIONS

COL='icons/mob/clothing/'
MASKS={
    'female_full':COL+'under/masking_helpers.dmi',
    'female_top':COL+'under/masking_helpers.dmi',
    'female_no_breasts':COL+'under/masking_helpers.dmi',
    'female_top_no_breasts':COL+'under/masking_helpers.dmi',
    'female_turtleneck':'modular_bandastation/mobs/icons/clothing/masking_helpers.dmi',
    'female_rus_army':'modular_bandastation/mobs/icons/clothing/masking_helpers.dmi',
}
FAMILIES={
 'jumpsuit':('under/color.dmi','jumpsuit_worn','jumpsuit','Uniform',['#b3b3b3'],'female_full'),
 'skirt':('under/color.dmi','jumpsuit_worn','jumpskirt','Uniform',['#b3b3b3'],'female_top'),
 'jeans':('under/shorts_pants_shirts.dmi','jeans_worn','jeans','Uniform',['#787878','#723e0e','#4d7eac'],None),
 'labcoat':('suits/labcoat.dmi','labcoat','labcoat_job','Outer',['#eeeeee','#2c83ac','#aacf28','#8146d9'],None),
}
def fp(raw):return f'{fingerprint(Image.frombytes("RGBA",(32,32),raw)):016x}'
def palette_rows(key,default,seed,extra):
    dye=2 if key=='jeans' else 0
    def at(i,c,b=default):p=list(b);p[i]=c;return p
    a=list(default);a[dye]='#b3b3b3'
    vals=[('native',default),('grey',a),('near',at(dye,'#b3b3b4')),
          ('blue',at(dye,'#65b8e5')),('grey-return',a)]
    for i in range(len(default)):
        if i==dye:continue
        vals.append((f'slot{i+1}-a',at(i,'#e93b7d',a)))
        if (key=='jeans' and i==0) or (key=='labcoat' and i in (1,3)):
            vals.append((f'slot{i+1}-b',at(i,'#223b91',a)))
            vals.append((f'slot{i+1}-a-return',at(i,'#e93b7d',a)))
    rng=random.Random(seed)
    vals += [(f'rnd{i}',['#%06x'%rng.randrange(1<<24) for _ in default]) for i in range(extra)]
    return [(label,''.join(p)) for label,p in vals]

def fit(src,frames,mask):
    if mask is None:return frames
    out=[]
    for d,raw in enumerate(frames):
        im,_=src.tile(MASKS[mask],mask,d);b=norm(im.tobytes())
        if any(v not in (0,255) for v in b):raise ValueError('nonbinary fit source')
        exact=norm(bytes(x*y//255 for x,y in zip(raw,b)))
        check=norm(ImageChops.multiply(Image.frombytes('RGBA',(32,32),raw),Image.frombytes('RGBA',(32,32),b)).tobytes())
        if exact!=check:raise ValueError('fit implementations disagree')
        out.append(exact)
    return out

def changed(a,b):return [sum(f[i:i+4]!=g[i:i+4] for i in range(0,4096,4)) for f,g in zip(a,b)]

def make(assets,out,repo=None,extra=2,seed=270103):
    if not 0<=extra<=8:raise ValueError('extra count')
    src=Sources(assets,repo or assets);cpu=bytearray();gpu=bytearray();cases={};sources={};slots={};aliases={}
    body={}
    for sex in 'mf':
        for d in range(4):
            parts=[]
            for item in base(sex):
                im,_=src.tile(item[0],item[1],d)
                if im.getchannel('A').getbbox():parts.append((layer_order(item),norm(im.tobytes()),item[2],False))
            body[sex,d]=parts
    for family,(sheet,config,state,role,default,canonical_fit) in FAMILIES.items():
        matrix={};alt={}
        palettes=palette_rows(family,default,seed,extra)
        for label,pal in palettes:
            frames,source=src.compose(COL+sheet,config,state,pal);sources[family]=source
            # Controls/rivals are built from pinned actual female masking
            # helpers, not a body-derived guess. A handful of them appear as
            # separate received fixtures; the rest are alternate-candidate
            # witnesses only. No claim all masks belong to this item by DM.
            matrix[label,None]=frames
            mask_names=MASKS if role=='Uniform' else {}
            for mask in mask_names:matrix[label,mask]=fit(src,frames,mask)
            if family=='labcoat':
                fs,_=src.compose(COL+sheet,config,'labcoat_job_t',pal)
                alt[label,'labcoat_job_t']=fs
            if family=='jeans':
                fs,_=src.compose(COL+sheet,config,'jeans_d',pal)
                alt[label,'jeans_d']=fs
        expected={'jeans':{1:[1,0,1,1]},'labcoat':{2:[8,0,4,4],4:[0,24,0,0]}}.get(family,{})
        for slot,want in expected.items():
            f=changed(matrix[f'slot{slot}-a',None],matrix[f'slot{slot}-b',None])
            if f!=want:raise ValueError(f'{family} source hid a changed slot footprint {f}')
            slots[f'{family}-slot{slot}']=dict(zip(DIRECTIONS,f))
        picks=[(sex,label,canonical_fit if sex=='f' else None) for sex in 'mf' for label,_ in palettes]
        # Representative real source-fit alternatives, labelled diagnostically.
        # The old bounded authored palette is tested separately by canonical
        # grey; these contrasts exercise the strict custom-color route.
        if family in ('jumpsuit','skirt'):
            picks += [('f','blue',mask) for mask in MASKS if mask!=canonical_fit]
        for sex,label,mask in picks:
            canonical=(mask==(canonical_fit if sex=='f' else None))
            kind='canonical' if canonical else mask
            frames=matrix[label,mask];palette=dict(palettes)[label]
            for d,side in enumerate(DIRECTIONS):
                layers=sorted(body[sex,d]+[(30 if role=='Uniform' else 70,frames[d],WHITE,True)],key=lambda x:x[0])
                target=next(i for i,x in enumerate(layers) if x[3])
                key=f'gags-{role.lower()}-fit3-{family}-{sex}-{kind}-{label}-l{target:02d}-{side}'
                if key in cases:raise ValueError('duplicate ID')
                tag=key.encode('ascii')
                # Source aliases: equal visible frame, different unseen
                # complete RGBA. The existing bounded authored fit policy is
                # not allowed to claim exact hidden colors; its explicit
                # opacity envelope stays separately marked in the C++ driver.
                hidden=0;witness=[]
                candidates=list(matrix.items())+list(alt.items())
                for (lab,fit_or_state),other in candidates:
                    if other[d]!=frames[d]:continue
                    removed=sum((other[i]!=frames[i])<<i for i in range(4))
                    if not removed:continue
                    hidden|=removed;witness.append({'palette':lab,'fit_or_state':fit_or_state,'different_sides':removed})
                # True hidden channel ambiguity: all visible candidates could
                # vary a slot even when a particular sampled palette collides.
                if family=='labcoat':hidden|=2 if d!=1 else 13
                if family=='jeans' and d==1:hidden|=13
                # The old exact, named female-fit palette uses an explicitly
                # bounded unseen opacity envelope. Exclude those old palette
                # cases from FIT-specific forbidden assertions; every exact
                # output remains byte-checked. Hidden palette channel and
                # custom-fit cases are always strict.
                policy_known_bound=(family in ('jumpsuit','skirt') and label in ('native','grey','grey-return') and sex=='f' and canonical)
                checked=0 if policy_known_bound else hidden
                if hidden:aliases[key]=witness
                cases[key]={'family':family,'fit':sex,'mask':mask,'stage':kind,'variant':label,
                    'palette':palette,'direction':d,'forbidden_sides':checked,'source_alias_sides':hidden,
                    'bounded_authored_fit_control':policy_known_bound,'expected_role':role,'hashes':[fp(f) for f in frames]}
                cpu.extend(struct.pack('<BBB',len(tag),d,checked)+tag+b''.join(frames))
                gpu.extend(struct.pack('<HBBBB',len(tag),d,1,0,len(layers))+tag)
                for _,raw,tint,_ in layers:gpu.extend(struct.pack('<HHIQ',32,32,tint,int(fp(raw),16))+raw)
    count=len(cases);a=struct.pack('<4sH',b'GPM1',count)+cpu;b=struct.pack('<4sI',b'MNQ1',count)+gpu
    out.mkdir(parents=True,exist_ok=False)
    (out/'matrix.gpm').write_bytes(a);(out/'mannequin-input.bin').write_bytes(b)
    write_json(out/'matrix.json',{'schema':1,'pin':PIN,'count':count,'source_sha256':hashlib.sha256(a).hexdigest(),
               'mannequin_sha256':hashlib.sha256(b).hexdigest(),'sources':sources,'slot_changed_pixels':slots,
               'source_aliases':aliases,'seed':seed,'extra_palettes':extra,'cases':cases})
    print(count,'source receipts;',slots,'direct hidden slot changes;',sum(bool(c['source_alias_sides']) for c in cases.values()),'with source aliases')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('assets',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--pinned-repo',type=Path);p.add_argument('--extra-palettes',type=int,default=2);p.add_argument('--seed',type=int,default=270103)
    a=p.parse_args();make(a.assets,a.output,a.pinned_repo,a.extra_palettes,a.seed)
