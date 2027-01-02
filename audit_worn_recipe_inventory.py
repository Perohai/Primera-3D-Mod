# SPDX-License-Identifier: AGPL-3.0-only
"""Coverage denominator for pinned worn GAGS declarations, not clothing body counts.

Use registry parser only to resolve DM inheritance and physical JSON/sheet
bindings. Independently classify the raw declared state recipes and source
DMI shape/alpha. No GPU, inventory guessing, or implication that a simple
recipe, selected source policy, or guard has been admitted by the renderer.
"""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path
import re
import subprocess
from prepare_gags_qa import Sources,PIN

ASSIGN=re.compile(r'^\s*greyscale_config_worn\s*=\s*(.*?)\s*$',re.M)
LITERAL=re.compile(r'/datum/greyscale_config/([\w/]+)$')

def references(root):
    declared=set();dynamic=Counter()
    for path in root.rglob('*.dm'):
        if '.git' in path.parts:continue
        text=path.read_text(encoding='utf-8-sig')
        for expression in ASSIGN.findall(text):
            value=expression.split('//',1)[0].strip()
            if (m:=LITERAL.fullmatch(value)):declared.add(m[1])
            elif value and value!='null':dynamic[value]+=1
    return declared,dynamic

def classify(rows,src,icon,config,state):
    if not isinstance(rows,list) or not rows:return 'unsupported-json-state'
    slots=[]
    for layer in rows:
        if not isinstance(layer,dict) or layer.get('type')!='icon_state' or layer.get('blend_mode')!='overlay' or set(layer)-{'type','icon_state','blend_mode','color_ids'}:
            return 'unsupported-operator'
        ids=layer.get('color_ids',[])
        if not isinstance(ids,list) or len(ids)>1 or any(type(x)is not int or not 1<=x<=8 for x in ids):
            return 'unsupported-color-channel'
        slots.extend(ids)
    # Existing Sources uses actual pinned-DMI hash, emits source layers with
    # all 4 cardinal bytes, rejects animation/noncardinal or non-32px sources.
    try:layers,n,_,_=src.recipe(icon,config,state)
    except ValueError as e:
        reason=str(e).lower()
        if 'animated/noncardinal' in reason:return 'animated-or-noncardinal'
        if 'expected 32x32' in reason:return 'non-32px'
        if 'pinned' in reason:raise
        return 'unresolved-source-layer'
    if any(any(v not in (0,255) for v in raw[3::4]) for x in layers for raw in x[2]):
        return 'fractional-source-alpha'
    if any(not any(any(x[2][d][3::4]) for x in layers) for d in range(4)):
        return 'blank-cardinal'
    if not slots:return 'fixed-color-only'
    return 'simple-binary-cardinal'

def inventory(root,out,repo):
    from gags_source_recipes import load_sources,PILOT,RIVAL_STATES
    src=Sources(root,repo or root)
    # Enumeration assumes this exported working tree is exactly the pinned
    # source. Require clean tracked files and exact HEAD before reading all DM.
    if subprocess.check_output(['git','-C',str(src.repo),'rev-parse','HEAD'],text=True).strip()!=PIN:
        raise ValueError('denominator needs the exact pinned git checkout')
    status=subprocess.check_output(['git','-C',str(src.repo),'status','--porcelain','--untracked-files=no'],text=True)
    if status.strip():raise ValueError('denominator requires unchanged tracked source')
    if root.resolve()!=src.repo:raise ValueError('denominator uses the pinned tree itself, not an unverified export')
    declared,dynamic=references(root)
    registry,payload,digest=load_sources(root)[:3]
    # Include duplicate source declaration variants if resolver indexed them
    # separately. Count type-state rows, not unique pixel art or item instances.
    targets={k for k in registry if k.split('@variant')[0] in declared}
    unresolved=sorted(k for k in declared if k not in registry)
    rows=[]
    for config in sorted(targets):
        sheet,path=registry[config]
        prefix='code/datums/greyscale/json_configs/'
        states=payload[path]
        for state,value in sorted(states.items()):
            if path.startswith(prefix) and path.endswith('.json'):
                category=classify(value,src,sheet,path[len(prefix):-5],state)
            else:category='unsupported-json-location'
            key=(config,state)
            selected=key in PILOT;rival=key in RIVAL_STATES
            rows.append({'config':config,'state':state,'sheet':sheet,'json':path,'classification':category,
                         'source_policy':'positive-reviewed' if selected else 'rival-only' if rival else 'not-reviewed'})
    counts=Counter(r['classification'] for r in rows)
    policy=Counter(r['source_policy'] for r in rows)
    result={'pin':PIN,'registry_digest':digest,'direct_worn_ref_types':len(declared),'resolved_config_variants':len(targets),
            'unresolved_types':unresolved,'nonliteral_worn_assignments':dict(sorted(dynamic.items())),
            'declared_worn_state_rows':len(rows),'technical_classes':dict(counts),'source_policy_rows':dict(policy),
            'scope':'literal greyscale_config_worn assignments and their resolved config/state entries; not all item/body/art states or actual render results'}
    out.mkdir(parents=True,exist_ok=False)
    (out/'summary.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
    with (out/'worn-states.csv').open('w',newline='',encoding='utf-8') as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0]));w.writeheader();w.writerows(rows)
    print(json.dumps(result,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('assets',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--pinned-repo',type=Path);a=p.parse_args();inventory(a.assets,a.output,a.pinned_repo)
