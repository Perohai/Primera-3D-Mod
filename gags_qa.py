# SPDX-License-Identifier: AGPL-3.0-only
"""Strict source-derived GAGS proof + actual offscreen D3D mannequin gate."""
import argparse
from collections import Counter, defaultdict
import csv
import json
from pathlib import Path
from mannequin_qa import load_results, audit, sheet, ROLE_BITS, REASONS

CUTS=('None','Tee','Shirt','Jacket','Labcoat','Trousers','Gloves','Boots','Uniform','Skirt','OversizedShoes','BalloonUniform','LinkedFootwear','DrapedCoat')
DIRECTIONS='snew'
# Stage6 exact reviewed mixed cycles: N was already admitted by the immutable
# static source, while S/E/W now have independently proved dynamic material.
# Do not generalize this exception to other source groups or hidden N models.
MIXED_STATIC_N_IDS=frozenset(
    f'gags-outer-{kind}-shirt-graphic-{kind}-shirt-{logo}-native-logo-l08-n'
    for kind in ('wornout','messyworn') for logo in ('gamer','ian'))

def evidence(path, expected):
    rows={}
    with (path/'gags.tsv').open(newline='',encoding='utf-8') as stream:
        for row in csv.DictReader(stream,delimiter='\t'):
            name=row.pop('case')
            if name in rows or name not in expected:raise ValueError('Duplicate/unexpected GAGS case '+name)
            for key in list(row):
                row[key]=int(row[key],16 if key.endswith('_hash') or key.startswith(('proof_','atlas_')) else 10)
            rows[name]=row
    if set(rows)!=set(expected):raise ValueError('Missing GAGS proof rows: '+str(set(expected)-set(rows)))
    return rows

def gags_audit(config,expected,views,proof,old_views=None,old_proof=None):
    standard=audit(config,expected,views)
    failures=list(standard['defects']);counts=Counter(standard['counts']);cycles=defaultdict(list);shapes=defaultdict(set)
    accepted=Counter();fallbacks=Counter();cycle_sides={}
    def check(ok,case,issue):
        if not ok:failures.append({'case':case,'angle':-1,'issue':issue})
    mixed_n={}
    for name in MIXED_STATIC_N_IDS&expected.keys():
        desc=expected[name];target=desc['layers'][desc['target_index']]
        if (desc['expected_model'] and desc['known_exact'] and
            desc['expected_cut']=='None' and desc['native_direction']=='n'):
            family=(target['config'],target['state']);key=(family,target['palette'])
            planned=[d for d in expected.values()
                if not d.get('mutation') and d['gags_mode']=='normal' and
                (d['layers'][d['target_index']]['config'],d['layers'][d['target_index']]['state'])==family and
                d['layers'][d['target_index']]['palette']==key[1]]
            dynamic={DIRECTIONS.index(d['native_direction']) for d in planned
                     if d['expected_model'] and not d['known_exact'] and d['expected_cut']=='Tee'}
            if len(planned)==4 and dynamic=={0,2,3}:
                mixed_n[key]=name
    for name,desc in expected.items():
        row=proof[name];first=views[name,0,0];target=desc['layers'][desc['target_index']]
        side=DIRECTIONS.index(desc['native_direction']);role=ROLE_BITS[desc['expected_role']];cut=CUTS.index(desc['expected_cut'])
        new=bool(cut and desc['expected_model']);model=bool(row['model']);known=desc['known_exact']
        check(row['native']==side and bool(first['model'])==model,name,'evidence disagrees with native camera')
        check(row['raw_hash']==int(target['hash'],16),name,'received source fingerprint mismatch')
        check(model==desc['expected_model'],name,'model admission differs from independent plan')
        if model:
            check(first['actual_facing']==side and all(views[name,0,a]['pick'] for a in range(8)),name,'native direction or opaque picking lost')
        if new:
            counts['dynamic_cases']+=model
            check(row['match_status']==3 and row['candidate'] and row['mask']&(1<<side),name,'source recipe or stable direction not proven')
            check(row['match_role']==role and row['match_cut']==cut,name,'source recipe selected wrong role or cut')
            check(model and row['preset_roles']&(1<<role) and row['cut']==cut and row['faces']>0,name,'runtime chose no expected preset geometry')
            check(row['native_mismatch']==0,name,'live native source tint not preserved exactly')
            check(first['regions']==126,name,'new preset admitted incomplete body')
            for i,d in enumerate(DIRECTIONS):
                check(row['proof_'+d]==int(target['alternate_hashes'][i],16),name,'independent source alternate proof differs '+d)
                check(row['atlas_'+d]==int(desc['tinted_hashes'][i],16),name,'actual GPU atlas differs '+d)
            family=(target['config'],target['state']);accepted[family]+=model
            if desc['gags_mode']=='normal':
                shapes[family].add((row['geometry_hash'],row['faces'],row['cut']))
                key=(family,target['palette'])
                # The reference still proves all four output textures on every
                # admission. Some recipes (e.g. jeans with a hidden rear buckle)
                # can be identified with full certainty from only one native view.
                need=tuple(target.get('required_native_sides',range(4)))
                if key in mixed_n:
                    check(need==(0,1,2,3),name,'reviewed mixed source cycle changed expected direction set')
                    need=(0,2,3)
                check(need==cycle_sides.setdefault(key,need),name,'inconsistent source-side acceptance contract')
                cycles[key].append((side,model,row['cut']))
            if old_proof is not None:check(not old_proof[name]['model'],name,'new dynamic preset was not a baseline fallback')
        else:
            check(row['preset_roles']==0 and row['cut']==0,name,'unproved recipe assigned a new preset')
            if known:
                counts['legacy_exact_cases']+=1
                check(row['exact_role']==role,name,'native exact role changed')
                if name in mixed_n.values():
                    check(row['atlas_n']==int(desc['tinted_hashes'][1],16),name,'reviewed static native North source changed')
                    counts['reviewed_mixed_static_native_cases']+=1
                if old_proof is not None:
                    old=old_proof[name]
                    check(row['model']==old['model'] and row['geometry_hash']==old['geometry_hash'] and row['faces']==old['faces'],name,'legacy exact geometry changed')
                    check(all(row['atlas_'+d]==old['atlas_'+d] for d in DIRECTIONS),name,'legacy exact texture atlas changed')
            else:
                counts['negative_cases']+=1
                if not model:
                    n=first['reason'];fallbacks[REASONS[n] if n<len(REASONS) else str(n)]+=1
                if desc['gags_mode']=='normal' and target.get('proof_status')!='known':
                    # Context failures can have a valid source matcher but must
                    # not reach preset geometry; ordinary candidates cannot.
                    if not desc.get('mutation') and target.get('proof_status') not in ('exact-other',):
                        check(row['match_status']!=3,name,'negative native recipe unexpectedly passed full cycle')
    for key,found in cycles.items():
        wanted=cycle_sides[key]
        check({x[0] for x in found}==set(wanted) and len(found)==len(wanted) and
              all(x[1] for x in found) and len({x[2] for x in found})==1,str(key),'model not stable over all required native directions')
    for key,hashes in shapes.items():
        check(len(hashes)==1,str(key),'same source cut geometry changed across palette or native direction')
    counts['partial_native_direction_variants']=sum(len(s)<4 for s in cycle_sides.values())
    counts['stable_palette_variants']=len(cycles);counts['stable_source_states']=len(shapes)
    return {'counts':dict(counts),'defects':failures,'fallback_reasons':dict(fallbacks),
            'accepted_source_states':[{'config':a,'state':b,'native_cases':n} for (a,b),n in accepted.items()]}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest',type=Path);parser.add_argument('results',type=Path)
    parser.add_argument('--baseline',type=Path);parser.add_argument('--strict',action='store_true')
    parser.add_argument('--output',type=Path);parser.add_argument('--sheet-case',action='append',default=[])
    a=parser.parse_args();config,expected,views=load_results(a.manifest,a.results)
    if any(d.get('policy')!='gags' for d in expected.values()):raise ValueError('Not GAGS fixture input')
    proof=evidence(a.results,expected);old_views=old_proof=None
    if a.baseline:
        _,_,old_views=load_results(a.manifest,a.baseline);old_proof=evidence(a.baseline,expected)
    report=gags_audit(config,expected,views,proof,old_views,old_proof)
    if a.output:
        a.output.mkdir(parents=True,exist_ok=False)
        (a.output/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        for name in a.sheet_case:
            sheet(name,expected[name],views,a.results,a.output,a.baseline,old_views)
    print(json.dumps({**report,'defects':len(report['defects'])},indent=2))
    for d in report['defects'][:50]:print('FAIL',d)
    return int(a.strict and bool(report['defects']))

if __name__=='__main__':raise SystemExit(main())
