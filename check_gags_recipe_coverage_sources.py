# SPDX-License-Identifier: AGPL-3.0-only
"""Enumerate simple pinned GAGS alternatives across a reviewed recipe matrix.

Usage:
 python check_gags_recipe_coverage_sources.py <pinned-assets> <matrix.json> --output source-proof.json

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
from compile_clothing_presets import fit_masks, RECIPES
from prepare_gags_qa import Sources
from gags_material_matrix import PIN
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
REG,PAYLOAD,registry_pin=g.load_sources(ROOT)
assert registry_pin==g.REGISTRY_PIN, 'full reviewed GAGS recipe inventory required'
MASKS={'native':(None,)*4,**{k:tuple(f[3::4] for f in v) for k,v in fit_masks(ROOT).items()}}
def fit(frame,mask):
 if mask is None:return frame
 return b''.join(frame[4*p:4*p+4] if a else b'\0\0\0\0' for p,a in enumerate(mask))

with args.matrix.open(encoding='utf-8') as f:
 manifest=json.load(f)
assert manifest['pin']==PIN and manifest['count']==len(manifest['cases'])
targets={}
for case,rec in manifest['cases'].items():
 key=rec['family'];source=manifest['recipe_sources'][key]
 frames=SRC.compose(source['icon'],source['json_name'],source['state'],rec['palette'])[0]
 frames=tuple(fit(f,k) for f,k in zip(frames,MASKS[rec['mask'] or 'native']))
 d=rec['direction']
 assert [hash32(a) for a in frames]==rec['hashes']
 targets[case]={'family':key,'direction':d,'frames':frames,'role':rec['expected_role'],
                'cut':rec['expected_cut']}
# Reviewed shape policy labels alternatives; no unknown cut is inferred by
# resemblance. Every other simple source matching observation stays in roster.
roles={3:'Uniform',4:'Outer',5:'Shoes',6:'Gloves'}
cuts={}
for sheet,j,state,cut,role,_ in RECIPES:
 key=('icons/mob/clothing/'+sheet,'code/datums/greyscale/json_configs/'+j+'.json',state)
 cuts[key]=(roles[role],cut)
for (config,state),(role,cut,_) in g.PILOT.items():
 sheet,j=REG[config];cuts[sheet,j,state]=(roles[role],cut)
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
      role,cut=cuts.get((sheet,j,state),('unreviewed','None'))
      matches[name].append({'key':k,'state':state,'fit':fitting,'side':'snew'[d],'source':sheet,'role':role,'cut':cut,'delta_at_min':delta,'variable_texels':possible,'lo_hash':[hash32(lo) for lo,hi in ranges],
                    'ranges':{str(key):[min(value),max(value)] for key,value in sol.items()}})
print('scanned',total,'regular',regular_count,'complex',complex_seen)
assert set(matches)==set(targets)
result={}
for key,item in targets.items():
 m=matches[key]
 compatible=all(rec['role']==item['role'] and rec['cut']==item['cut'] for rec in m)
 material=all(not any(rec['delta_at_min']) and not any(rec['variable_texels']) for rec in m)
 result[key]=dict(family=item['family'],side='snew'[item['direction']],candidates=m,
                  all_simple_match=compatible and material,all_simple_material=material,
                  all_simple_shape_policy=compatible)
summary=Counter((item['family'],item['all_simple_match']) for item in result.values())
print(summary)
assert len(result)==manifest['count']
pairs=set(REG.values())
inventory={'config_rows':len(REG),'config_types':len({k.split('@')[0] for k in REG}),
 'json_configs':len(PAYLOAD),'unique_sheet_json_pairs':len(pairs),
 'unique_pair_states':sum(len(PAYLOAD[j]) for _,j in pairs),
 'binary_simple_states':regular_count,'other_states':complex_seen,
 'worn_named_pairs':len({(a,j) for k,(a,j) in REG.items() if '/worn' in k}),
 'normal_mob_clothing_pairs':len({(a,j) for a,j in pairs if a.startswith('icons/mob/clothing/')}),
 'normal_mob_clothing_states':sum(len(PAYLOAD[j]) for a,j in pairs if a.startswith('icons/mob/clothing/'))}
report={'scope':'Known-cardinal fully opaque simple GAGS source alternatives; not runtime/body admission',
        'source_inventory':inventory,'matrix_sha256':manifest['source_sha256'],'cases':result}
with args.output.open('x',encoding='utf-8') as f:json.dump(report,f,indent=2)
