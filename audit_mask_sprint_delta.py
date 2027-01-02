# SPDX-License-Identifier: AGPL-3.0-only
"""Compare stage-2 native mannequin results against actual stage-1 raw results.
Never use the older archive statuses as the stage-1 admissions. The archive
may be supplied ONLY to verify that the ID inventory is the unchanged suite.
Reports gains/losses by ID, unchanged model receipt/view data, independent
Backpack and body/picking gates, and safe unresolved cases. Renderer-generated
metrics do not by themselves prove every atlas pixel or depth ray.
"""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path

from mannequin_qa import ROLE_BITS
from gags_material_matrix import write_json


def rows(path):
    table={}
    with path.open(encoding='utf-8-sig',newline='') as f:
        for r in csv.DictReader(f,delimiter='\t'):
            name=r.pop('case');row={k:int(v) for k,v in r.items()}
            key=(name,row['elevation'],row['octant'])
            if key in table:raise ValueError(f'duplicate camera receipt {key}')
            table[key]=row
    if not table:raise ValueError('no rows')
    cases={k[0] for k in table}
    if {(n,0,d) for n in cases for d in range(8)}!=set(table):
        raise ValueError('native receipt set must contain exactly 8 views per ID')
    return table,cases


def is_known_messenger(n):
    # Stage-1 mask suite had only these 56 unresolved IDs; don't turn them
    # into a production special case. They are solely the QA cohort.
    return n.endswith('-mask-s') and ('-bag_messenger-' in n or '-bag_clown_messenger-' in n) and (
            n.startswith('trial-cards-') or n.startswith('trial-sexyclown-'))


def audit(before,after,suite,reference=None):
    old,ids=rows(before);new,actual=rows(after)
    if ids!=actual:raise ValueError('IDs differ; no A/B comparison possible')
    if reference:
        with reference.open(encoding='utf-8-sig',newline='') as f:
            expected=[r['case'] for r in csv.DictReader(f) if r['suite']==suite]
        if len(expected)!=len(set(expected)) or set(expected)!=ids:raise ValueError('original ID inventory mismatch')
    counts=Counter();reasons=Counter();issues=[];changes={};view_changes={}
    for n in sorted(ids):
        a=[old[n,0,i] for i in range(8)];b=[new[n,0,i] for i in range(8)]
        if any(len({x[field] for x in c})!=1 for c in (a,b) for field in ('model','native','reason')):
            raise ValueError(f'unstable native receipt {n}')
        av,bv=a[0]['model'],b[0]['model']
        state='gained' if bv and not av else 'lost' if av and not bv else 'model' if bv else 'fallback'
        counts[state]+=1
        changed=sorted({key for x,y in zip(a,b) for key in set(x)|set(y) if x.get(key)!=y.get(key)})
        if changed:view_changes[n]=changed
        if av and bv:
            counts['previous_models_byteidentical']+=not changed
        if bv:
            with_bag=(suite in ('masks','assistant','clown') or
                      (suite=='ablate' and ('-full-' in n or '-bag-' in n)))
            bits=(1<<ROLE_BITS['Backpack']) if with_bag else 0
            for row in b:
                if row['reason']!=0 or row['regions']!=126 or row['actual_facing']!=row['native'] or not row['visible'] or not row['pick']:
                    issues.append([n,row['octant'],'accepted body/facing/Cid gate failed'])
                if bits and not (row['roles']&bits):
                    issues.append([n,row['octant'],'Backpack role lost'])
                counts['model_camera_views']+=1
                counts['positive_picks']+=bool(row['pick'])
        else:reasons[str(b[0]['reason'])]+=1
        changes[n]={'state':state,'before':av,'after':bv,'reason':b[0]['reason']}
    if counts['lost']:issues.append(['regression',counts['lost'],'previously accepted model lost'])
    if suite=='masks':
        initial={n for n,r in changes.items() if not r['before']}
        cohort={n for n in ids if is_known_messenger(n)}
        if len(ids)!=1792 or len(cohort)!=56 or initial!=cohort:
            raise ValueError('Stage1 masks baseline must have exactly 56 specified Messenger receipts')
        for n,r in changes.items():
            if (r['state']=='gained' and n not in cohort):
                issues.append([n,'changed a case outside the stage-1 unresolved cohort'])
    return {'suite':suite,'ids':len(ids),'counts':dict(counts),'fallback_reasons':dict(reasons),
            'gains':[k for k,v in changes.items() if v['state']=='gained'],
            'losses':[k for k,v in changes.items() if v['state']=='lost'],
            'unresolved':[k for k,v in changes.items() if v['state']=='fallback'],
            'changed_view_columns':view_changes,'defects':issues}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('before',type=Path);p.add_argument('after',type=Path)
    p.add_argument('suite',choices=('masks','ablate','assistant','clown','individual'))
    p.add_argument('report',type=Path);p.add_argument('--id-reference',type=Path)
    a=p.parse_args();r=audit(a.before,a.after,a.suite,a.id_reference);write_json(a.report,r)
    print(r['suite'],r['ids'],r['counts'],'defects',len(r['defects']))
    if r['defects']:raise SystemExit(1)
