# SPDX-License-Identifier: AGPL-3.0-only
"""Enumerate binary, fully opaque GAGS candidates for fixed residual fixtures.

Usage:
 python check_gags_residual_sources.py <pinned-assets> <archived-matrix.json> --output source-proof.json

The shared pinned recipe parser supplies source stacks; this separate solver
enumerates the full 0..255 per-channel domain, compares actual received RGBA,
and evaluates min/max every unseen material expression. It intentionally does
NOT authorize a live 3D fit, prove inaccessible source transforms, discard
static or complex recipe competitors, or replace projected partial-alpha gates.
"""
import argparse
from collections import defaultdict, Counter
from pathlib import Path
from functools import lru_cache
import json
import gags_source_recipes as g
from compile_clothing_presets import fit_masks
from prepare_gags_qa import Sources
from gags_material_matrix import FAMILIES
from compile_character_layers import verified_backpack_corpus
from wardrobe_qa import hash32

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('assets',type=Path)
parser.add_argument('matrix',type=Path)
parser.add_argument('--output',type=Path,required=True)
args=parser.parse_args()
ROOT=args.assets.resolve()
assert verified_backpack_corpus(ROOT), 'full pinned DMI inventory required'
SRC=Sources(ROOT,ROOT)
REG,PAYLOAD,PIN=g.load_sources(ROOT)
assert PIN==g.REGISTRY_PIN, 'full reviewed GAGS recipe inventory required'
MASKS={'native':(None,)*4,**{k:tuple(f[3::4] for f in v) for k,v in fit_masks(ROOT).items()}}
def fit(frame,mask):
 if mask is None:return frame
 return b''.join(frame[4*p:4*p+4] if a else b'\0\0\0\0' for p,a in enumerate(mask))

targets={}
# group test receipts by exact observation bytes and source material; preserve fixture IDs
with args.matrix.open(encoding='utf-8') as f:
 manifest=json.load(f)
assert manifest['pin']=='756b2da5568a2cc42aa68a8c1c3b505f83e68a93'
for case,rec in manifest['cases'].items():
 key=rec['family']
 if key not in ('jeans','jumpsuit','labcoat'):continue
 sheet,config,state,*_=FAMILIES[key]
 frames=SRC.compose('icons/mob/clothing/'+sheet,config,state,rec['palette'])[0]
 frames=tuple(fit(f,k) for f,k in zip(frames,MASKS[rec['mask'] or 'native']))
 d=rec['direction']
 assert [hash32(a) for a in frames]==rec['hashes']
 targets[case]={'family':key,'direction':d,'frames':frames}
frames=tuple(SRC.compose('icons/mob/clothing/under/color.dmi','jumpsuit_worn','jumpskirt','#65b8e5')[0])
for d,side in enumerate('snew'):
 targets['color-custom-skirt-'+side]={'family':'skirt','direction':d,'frames':frames}
by_alpha=defaultdict(dict)
for name,item in targets.items():
 raw=item['frames'][item['direction']]
 by_alpha[raw[3::4]].setdefault(raw,[]).append(name)

def independent_rows(stack,d,keep):
 out={}
 for raw,slot in stack:
  b=raw[d]
  for i,a in enumerate(b[3::4]):
   if a and (keep is None or keep[i]):out[i]=(slot,b[4*i],b[4*i+1],b[4*i+2])
 return tuple(sorted(out.items()))

@lru_cache(maxsize=20000)
def inverse(base,target):
 return tuple(i for i in range(256) if base*i//255==target)

def solve(rows,raw):
 slots={}
 for i,(slot,*base) in rows:
  values=raw[4*i:4*i+3]
  if not slot:
   if tuple(values)!=tuple(base):return None
   continue
  for c in range(3):
   r=slots.get((slot,c))
   q=set(inverse(base[c],values[c]))
   q=q&r if r is not None else q
   if not q:return None
   slots[(slot,c)]=q
 return slots

def material_range(rows,sol):
 lower=bytearray(4096);upper=bytearray(4096)
 for i,(slot,*base) in rows:
  lower[4*i+3]=upper[4*i+3]=255
  for c in range(3):
   candidates=sol.get((slot,c),range(256)) if slot else (255,)
   lower[4*i+c]=base[c]*min(candidates)//255
   upper[4*i+c]=base[c]*max(candidates)//255
 return bytes(lower),bytes(upper)

read=lru_cache(maxsize=24)(lambda p:g.read_stack(ROOT,p))
seen=set(); matches=defaultdict(list); complex_seen=0;regular_count=0;total=0
for k,(sheet,j) in sorted(REG.items()):
 if (sheet,j) in seen:continue
 seen.add((sheet,j))
 art=read(sheet)
 for state,nodes in PAYLOAD[j].items():
  total+=1
  stack=g._regular_stack(art,nodes) if art else None
  if not stack:
   complex_seen+=1;continue
  regular_count+=1
  for fitting in (MASKS if g._is_under(sheet) else ('native',)):
   all_rows=tuple(independent_rows(stack,d,MASKS[fitting][d]) for d in range(4))
   for d,rows in enumerate(all_rows):
    alpha=bytearray(1024)
    for i,_ in rows:alpha[i]=255
    obs=by_alpha.get(bytes(alpha))
    if not obs:continue
    for raw,names in obs.items():
     sol=solve(rows,raw)
     if sol is None:continue
     ranges=[material_range(r,sol) for r in all_rows]
     for name in names:
      info=targets[name]
      if info['direction']!=d:continue # worn cardinal inherited, conservative cross-facing analysis separate
      delta=[sum(info['frames'][t][p:p+4]!=lo[p:p+4] for p in range(0,4096,4)) for t,(lo,hi) in enumerate(ranges)]
      possible=[sum(lo[p:p+4]!=hi[p:p+4] for p in range(0,4096,4)) for lo,hi in ranges]
      matches[name].append({'key':k,'state':state,'fit':fitting,'side':'snew'[d],'source':sheet,'delta_at_min':delta,'variable_texels':possible,'lo_hash':[hash32(lo) for lo,hi in ranges],
                    'ranges':{str(key):[min(value),max(value)] for key,value in sol.items()}})
print('scanned',total,'regular',regular_count,'complex',complex_seen)
assert set(matches)==set(targets)
result={}
for key,item in targets.items():
 m=matches[key]
 result[key]=dict(family=item['family'],side='snew'[item['direction']],candidates=m,all_simple_match=all(not any(rec['delta_at_min']) and not any(rec['variable_texels']) for rec in m))
summary=Counter((item['family'],item['side'],item['all_simple_match']) for item in result.values())
print(summary)
assert len(result)==156, 'use the original 192-ID matrix, not a changed test set'
assert Counter((r['family'],r['all_simple_match']) for r in result.values())==Counter({
    ('jeans',True):12,('jeans',False):36,('jumpsuit',True):16,
    ('jumpsuit',False):16,('labcoat',False):72,('skirt',True):4})
with args.output.open('x',encoding='utf-8') as f:json.dump(result,f,indent=2)
