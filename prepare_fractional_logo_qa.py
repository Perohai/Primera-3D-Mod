# SPDX-License-Identifier: AGPL-3.0-only
"""Pinned source receipts for exact opaque / fractional logo comparisons.

The forward oracle is independent of the production inverse solver. RGB
OVERLAY follows IconForge 1.0.3 core/blending.rs in rust-g 7.0.0, signed
truncation toward zero. Source art is binary alpha, with at most the second
of three layers fractional. Only one alpha operand may be fractional at
each compositing step, so output alpha is exact without a floating-point
approximation. No Pillow source-over, game or native library is invoked.
"""
import argparse
import hashlib
import json
import struct
from collections import defaultdict
from pathlib import Path

from PIL import Image
from asset_utils import fingerprint
from prepare_gags_qa import Sources, PIN, norm
from prepare_mannequin_qa import base, layer_order, WHITE
from prepare_recipe_matrix_qa import load_plan, gather

CRATE_SHA='06d414053550f1f0612f9c7504ff2487ba9a3d8528562143d4b69aff6300b67a'
BLENDING_SHA='6f71ba1f437c76eaae91ac2a496cfdd276061c884b99a0dd6550bfbef110d222'
SHA=lambda v:hashlib.sha256(v).hexdigest()
A=('#65b8e5','#e93b7d')
B=('#65b8e5','#223b91')
C=('#b3b3b4','#b3b3b3')
ROWS=(('opaque-a',A,255),('opaque-b',B,255),('opaque-a-return',A,255),
      ('partial127',A,127),('partial128',A,128),('partial254',A,254))

def trunc255(n):
    return -(abs(n)//255) if n<0 else n//255

def overlay(background,front):
    a,b=background[3],front[3]
    if a not in (0,255) and b not in (0,255):
        raise ValueError('Two fractional alpha operands outside exact source scope')
    alpha=255 if a==255 or b==255 else max(a,b)
    rgb=front[:3] if a==0 else tuple(background[c]+trunc255((front[c]-background[c])*b) for c in range(3))
    return (*rgb,alpha)

def compose(src,spec,palette,alpha):
    layers,n,_,_=src.recipe(spec['icon'],spec['json_name'],spec['state'])
    if n!=2 or [layer[1] for layer in layers]!=[1,2,None]:
        raise ValueError('Unexpected pinned graphic layer structure')
    cols=[(*bytes.fromhex(s[1:]),255 if i==0 else alpha) for i,s in enumerate(palette)]
    frames=[]
    for d in range(4):
        out=bytearray(4096)
        for p in range(1024):
            pixel=(0,0,0,0)
            for _,slot,raw,_ in layers:
                art=raw[d][p*4:p*4+4]
                if art[3] not in (0,255):
                    raise ValueError('Fractional source alpha outside audited recipe')
                if slot is not None:
                    col=cols[slot-1]
                    art=(*[art[c]*col[c]//255 for c in range(3)],col[3] if art[3] else 0)
                pixel=overlay(pixel,art)
            out[p*4:p*4+4]=bytes(pixel)
        frames.append(norm(out))
    if alpha==255 and list(frames)!=src.compose(spec['icon'],spec['json_name'],spec['state'],''.join(palette))[0]:
        raise ValueError('Independent opaque oracles disagree')
    return tuple(frames)

def prepare(assets,out,repo=None):
    src=Sources(assets,repo or assets)
    here=Path(__file__).resolve().parent
    plan=load_plan(here/'tests/recipe_matrix_stage5.json')
    specs=[gather(src,r,plan['common_dm_files']) for r in plan['recipes'] if 'graphic/worn' in r['config']]
    if len(specs)!=6:raise ValueError('Expected six reviewed graphic sources')
    frames_by_key={};by_frame=defaultdict(list)
    # Concrete alternative alpha, palette, source, and hidden-logo
    # hypotheses. Complete matcher has the larger pinned source corpus too.
    for spec in specs:
        for pal in (A,B,C):
            for a in (0,1,127,128,254,255):
                fs=compose(src,spec,pal,a)
                frames_by_key[spec['id'],pal,a]=fs
                for d,raw in enumerate(fs):by_frame[d,raw].append(fs)
    bodies={}
    for sex in 'mf':
        for d in range(4):
            layers=[]
            for rec in base(sex):
                im,_=src.tile(rec[0],rec[1],d)
                if im.getchannel('A').getbbox():
                    layers.append((layer_order(rec),norm(im.tobytes()),rec[2],False))
            bodies[sex,d]=layers
    def fp(raw):return f'{fingerprint(Image.frombytes("RGBA",(32,32),raw)):016x}'
    cpu=bytearray();gpu=bytearray();cases={};binary_partial=0
    for spec in specs:
        for label,pal,a in ROWS:
            fs=frames_by_key[spec['id'],pal,a]
            for sex in 'mf':
                for d in range(4):
                    layers=sorted([*bodies[sex,d],(70,fs[d],WHITE,True)],key=lambda x:x[0])
                    idx=next(i for i,x in enumerate(layers) if x[3])
                    key=f'gags-outer-mixed6-{spec["id"]}-{sex}-{label}-l{idx:02d}-{"snew"[d]}'
                    forbidden=0
                    for other in by_frame[d,fs[d]]:
                        forbidden|=sum((fs[i]!=other[i])<<i for i in range(4))
                    is_binary=all(b in (0,255) for b in fs[d][3::4])
                    if a!=255 and is_binary:binary_partial+=1
                    cases[key]={'family':spec['id'],'fit':sex,'mask':None,'stage':'fractional-control' if a!=255 else 'opaque',
                                'variant':label,'palette':''.join(pal)+f':logo-alpha-{a}',
                                'direction':d,'forbidden_sides':forbidden,'source_alias_sides':forbidden,
                                'expected_role':'Outer','expected_cut':'Tee','logo_alpha':a,
                                'negative_full_control':a!=255,'binary_received_alpha':is_binary,
                                'hashes':[fp(raw) for raw in fs]}
                    tag=key.encode('ascii')
                    cpu.extend(struct.pack('<BBB',len(tag),d,forbidden)+tag+b''.join(fs))
                    gpu.extend(struct.pack('<HBBBB',len(tag),d,1,0,len(layers))+tag)
                    for _,raw,tint,_ in layers:
                        gpu.extend(struct.pack('<HHIQ',32,32,tint,int(fp(raw),16))+raw)
    count=len(cases)
    a=struct.pack('<4sH',b'GPM1',count)+cpu;b=struct.pack('<4sI',b'MNQ1',count)+gpu
    out.mkdir(parents=True,exist_ok=False)
    (out/'matrix.gpm').write_bytes(a);(out/'mannequin-input.bin').write_bytes(b)
    m={'schema':1,'pin':PIN,'count':count,'source_sha256':SHA(a),'mannequin_sha256':SHA(b),
       'iconforge_crate_sha256':CRATE_SHA,'blending_rs_sha256':BLENDING_SHA,'binary_partial_receipts':binary_partial,
       'scope':__doc__,'cases':cases}
    (out/'matrix.json').write_text(json.dumps(m,indent=2)+'\n',encoding='utf-8')
    print(f'{count} source IDs; {binary_partial} partial-pigment receipts with binary native alpha')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('assets',type=Path);p.add_argument('out',type=Path)
    p.add_argument('--pinned-repo',type=Path);a=p.parse_args();prepare(a.assets,a.out,a.pinned_repo)
