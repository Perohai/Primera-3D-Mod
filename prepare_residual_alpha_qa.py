# SPDX-License-Identifier: AGPL-3.0-only
"""Independent pinned-DMI source receipts for transparent shirt residuals.

The compiler proves safe residual hypotheses using symbolic masks/slots. This
oracle instead composites the actual RGBA layers with Pillow, validates every
binary-alpha residue against the ordinary independently composed trousers,
and supplies concrete hidden fit/pigment witness frames. Mid-alpha controls
test non-promotion, not a claim that Pillow's fractional-alpha rounding is
identical to rust-g. No game, native library or server is invoked.
"""
import argparse
import hashlib
import json
from collections import defaultdict
from pathlib import Path
import struct

from PIL import Image, ImageChops
from asset_utils import fingerprint
from prepare_gags_qa import Sources, PIN, norm
from prepare_mannequin_qa import base, layer_order, WHITE
from prepare_recipe_matrix_qa import fit

ICON='icons/mob/clothing/under/shorts_pants_shirts.dmi'
MASKS=(None,'female_full','female_top','female_no_breasts','female_top_no_breasts',
       'female_turtleneck','female_rus_army')
A=('b3b3b3','406899','65b8e5')
B=('e93b7d',*A[1:])
C=('b3b3b4','65b8e5','b3b3b3')
PALETTES=(('a',A),('buckle-b',B),('cloth-c',C),('a-return',A))
SHA=lambda b:hashlib.sha256(b).hexdigest()

def rgba(s,alpha=255):
    return (*bytes.fromhex(s),alpha)

def material(src,family,state,palette,shirt_alpha):
    config=f'buttondown_{family}_worn'
    layers,n,_,_=src.recipe(ICON,config,state)
    if n!=4 or [x[1] for x in layers]!=[1,2,3,4]:
        raise ValueError('Unexpected pinned source slot order')
    colors=[rgba('e6cc91',shirt_alpha),*map(rgba,palette)]
    out=[]
    for d in range(4):
        dst=Image.new('RGBA',(32,32))
        for _,slot,raw,_ in layers:
            art=Image.frombytes('RGBA',(32,32),raw[d])
            if any(x not in (0,255) for x in raw[d][3::4]):
                raise ValueError('Unexpected source alpha; oracle scope changed')
            layer=ImageChops.multiply(art,Image.new('RGBA',(32,32),colors[slot-1]))
            dst=Image.alpha_composite(dst,layer)
        out.append(norm(dst.tobytes()))
    return tuple(out)

def prepare(assets,out,repo=None):
    src=Sources(assets,repo or assets)
    body={}
    for sex in 'mf':
        for d in range(4):
            parts=[]
            for rec in base(sex):
                im,_=src.tile(rec[0],rec[1],d)
                if im.getchannel('A').getbbox():
                    parts.append((layer_order(rec),norm(im.tobytes()),rec[2],False))
            body[sex,d]=parts
    cpu=bytearray();gpu=bytearray();cases={};equivalent_count=0
    def fp(raw):return f'{fingerprint(Image.frombytes("RGBA",(32,32),raw)):016x}'
    for family in ('slacks','shorts'):
        # Distinct concrete witnesses include every pinned fit mask, the
        # alternate buttondown state, and an independently changed buckle.
        # All residues are compared against the true ordinary-pants source.
        stages={}
        for pal in dict.fromkeys(p for _,p in PALETTES):
            plain,_=src.compose(ICON,'slacks_worn' if family=='slacks' else 'shorts',family,''.join('#'+c for c in pal))
            stages['pants',pal,None]=tuple(plain)
            for transition in ('','_d'):
                state=f'buttondown_{family}{transition}'
                residue=material(src,family,state,pal,0)
                for mask in MASKS:
                    expected=tuple(fit(src,plain,mask))
                    actual=tuple(fit(src,residue,mask))
                    if actual!=expected:
                        raise ValueError(f'{state}:{mask} residual differs from pinned trousers')
                    equivalent_count+=4
                    stages['off-adjusted' if transition else 'off',pal,mask]=actual
            semi=material(src,family,f'buttondown_{family}',pal,128)
            if any(not any(0<a<255 for a in raw[3::4]) for raw in semi):
                raise ValueError('Missing actual fractional-alpha exclusive shirt control')
            stages['partial',pal,None]=semi
        by_frame=defaultdict(list)
        for frames in stages.values():
            for d,raw in enumerate(frames):by_frame[d,raw].append(frames)
        for label,pal in PALETTES:
            for stage,mask,render in [('pants',None,True),('off',None,True),
                                      ('off-adjusted',None,True),('off','female_full',label=='a'),
                                      ('partial',None,label=='a')]:
                if not render:continue
                frames=stages[stage,pal,mask]
                for sex in 'mf':
                    for d in range(4):
                        layers=sorted([*body[sex,d],(30,frames[d],WHITE,True)],key=lambda r:r[0])
                        idx=next(i for i,r in enumerate(layers) if r[3])
                        fit_label=mask or 'native'
                        key=f'gags-uniform-resid5-{family}-{stage}-{fit_label.replace("_","-")}-{sex}-{label}-l{idx:02d}-{"snew"[d]}'
                        forbidden=0
                        for other in by_frame[d,frames[d]]:
                            forbidden|=sum((frames[i]!=other[i])<<i for i in range(4))
                        if stage=='partial':forbidden=15
                        if stage!='partial' and forbidden&(1<<d):
                            raise ValueError('Impossible current-side witness')
                        # Full output soundness is a source property, not
                        # an assumption that the source item's hidden identity
                        # or fit can be recovered from the receipt.
                        cases[key]={'family':family+'-residual','fit':sex,'mask':mask,
                                    'stage':stage+'-'+fit_label,'variant':label,
                                    'palette':('e6cc9100:' if stage.startswith('off') else
                                               'e6cc9180:' if stage=='partial' else '')+':'.join(pal),
                                    'direction':d,'forbidden_sides':forbidden,'source_alias_sides':forbidden,
                                    'expected_role':'Uniform','expected_cut':'Uniform' if stage=='partial' else 'Trousers',
                                    'hashes':[fp(f) for f in frames]}
                        tag=key.encode('ascii')
                        cpu.extend(struct.pack('<BBB',len(tag),d,forbidden)+tag+b''.join(frames))
                        gpu.extend(struct.pack('<HBBBB',len(tag),d,1,0,len(layers))+tag)
                        for _,raw,tint,_ in layers:
                            gpu.extend(struct.pack('<HHIQ',32,32,tint,int(fp(raw),16))+raw)
    count=len(cases)
    a=struct.pack('<4sH',b'GPM1',count)+cpu
    b=struct.pack('<4sI',b'MNQ1',count)+gpu
    out.mkdir(parents=True,exist_ok=False)
    (out/'matrix.gpm').write_bytes(a);(out/'mannequin-input.bin').write_bytes(b)
    meta={'schema':1,'pin':PIN,'count':count,'source_sha256':SHA(a),'mannequin_sha256':SHA(b),
          'equivalent_residual_frames':equivalent_count,'scope':__doc__,'cases':cases}
    (out/'matrix.json').write_text(json.dumps(meta,indent=2)+'\n',encoding='utf-8')
    print(f'{count} identified receipts; {equivalent_count} independent exact binary residual comparisons')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('assets',type=Path);p.add_argument('out',type=Path)
    p.add_argument('--pinned-repo',type=Path)
    a=p.parse_args();prepare(a.assets,a.out,a.pinned_repo)
