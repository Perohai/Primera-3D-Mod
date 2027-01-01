# SPDX-License-Identifier: AGPL-3.0-only
"""Audit actual D3D hair/eye results, preserving known source visibility,
uncertain alternate art and safe native model fallback as distinct evidence.
No blanket promotion from a hairstyle label or an omitted eye layer.
"""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path
from mannequin_qa import load_results,NATIVE_ORDER,REASONS
from eye_shape_qa import evidence
from eye_qa import unpack


def inspect_batch(manifest,results):
    _,expected,views=load_results(manifest,results);proof,raster=evidence(results,expected)
    rows=[]
    for case,desc in expected.items():
        row=proof[case];native=desc['native_direction'];model=bool(row['model']);front=NATIVE_ORDER[native]
        # Front and true rear in observer octants relative to actor yaw.
        actual_front=raster[case,0,front];actual_rear=raster[case,0,(front+4)%8]
        issues=[];notes=[];matches=0
        if not model:
            notes.append('native_fallback:'+REASONS[views[case,0,0]['reason']])
        if row['other_alpha'] or row['detail_n'] or actual_rear['left_pixels'] or actual_rear['right_pixels'] or views[case,0,(front+4)%8]['green'] or views[case,0,(front+4)%8]['cyan']:
            issues.append('rear_eye_geometry_or_atlas')
        for eye,short,prefix,bit,profile in (('eyes_l','left','left',1,'e'),('eyes_r','right','right',2,'w')):
            eye_proof=desc['expected_eyes'][eye];visible=eye_proof['observed'] and native in ('s',profile)
            expected_native=eye_proof['sides'].get(native,{}).get('rgba') if visible else None
            expected_front=eye_proof['sides']['s']['rgba'] if visible else None
            front_source_clear=desc['hair_center_alpha'][eye]['s']['center']==0
            current_source_clear=visible and desc['hair_center_alpha'][eye][native]['center']==0
            current_nonopaque=visible and desc['hair_center_alpha'][eye][native]['center']<255
            front_raw=unpack(row['s_'+short]);native_raw=unpack(row['s_'+short] if native=='s' else row[profile+'_'+short])
            actual_front_visible=actual_front[prefix+'_pixels']>0
            neutral=(row['neutral_eye']==bit)
            if not model:
                if any(front_raw) or neutral:issues.append(prefix+':synthetic_in_fallback')
                continue
            if native=='n' and (front_raw[3] or neutral):issues.append(prefix+':unobserved_rear_eye')
            if not visible and front_raw[3]:issues.append(prefix+':raw_unobserved_eye_invented')
            if visible and current_nonopaque and expected_native is not None:
                if native_raw[3]:
                    matches+=1
                    if native_raw!=expected_native:
                        if all(abs(a-b)<=1 for a,b in zip(native_raw,expected_native)) and all(o['alpha']<=8 for o in eye_proof['sides'][native]['occluders']):
                            notes.append(prefix+':source_subthreshold_hair_alpha')
                        else:issues.append(prefix+':wrong_observed_iris_rgba')
                else:issues.append(prefix+':lost_observed_native_iris')
            if visible and not current_nonopaque and (front_raw[3] or neutral):
                # A real opaque receipt cannot establish an invisible iris.
                issues.append(prefix+':opaque_current_eye_inferred')
            if visible and current_source_clear and front_source_clear and expected_front is not None:
                if not front_raw[3]:notes.append(prefix+':front_exact_source_omitted')
                elif front_raw!=expected_front:issues.append(prefix+':wrong_front_iris_rgba')
                elif not actual_front_visible:
                    zone=desc['hair_center_alpha'][eye]['s']['zone']
                    notes.append(prefix+(':front_glyph_hidden_clear_neighborhood' if zone==0 else ':front_glyph_hidden_neighbor_hair'))
                elif not actual_front[prefix+'_sclera'] or not actual_front[prefix+'_pupil']:
                    notes.append(prefix+':front_limited_raster_detail')
            if visible and not front_source_clear and desc['hair_center_alpha'][eye]['s']['center']==255 and front_raw[3]:
                issues.append(prefix+':opaque_front_eye_exposed')
            if neutral:
                if native not in ('e','w') or visible or desc['hair_center_alpha'][eye]['s']['center']!=0:
                    issues.append(prefix+':neutral_front_counterpart_not_safe')
            elif native in ('e','w') and not visible and model:
                near_eye='eyes_l' if native=='e' else 'eyes_r'
                near_front=desc['expected_eyes'][near_eye]['sides']['s']['rgba']
                near_alpha=desc['hair_center_alpha'][near_eye][native]['center']
                if near_front and near_alpha==0 and front_source_clear:
                    notes.append(prefix+(':neutral_clear_all_zone_omitted' if desc['neutral_source_clear'] else ':neutral_center_clear_but_conservative'))
        rows.append({'id':case,'icon':desc['hair_icon'],'state':desc['hair_state'],'native':native,'model':int(model),
            'reason':REASONS[views[case,0,0]['reason']], 'actual_raw_matches':matches,
            'left_front_pixels':actual_front['left_pixels'],'right_front_pixels':actual_front['right_pixels'],
            'neutral':row['neutral_eye'],'source_clear_all_zone':int(desc['neutral_source_clear']),
            'issues':';'.join(issues),'notes':';'.join(notes)})
    return rows


def report(inputs,results,output,partial=False,baseline=None,strict=False):
    plan=json.loads((inputs/'audit-plan.json').read_text(encoding='utf-8'));rows=[];done=[]
    for batch in plan['batches']:
        name=batch['directory'];source=inputs/name/'mannequin-input.json';dest=results/name
        if not (dest/'eye-raster.tsv').is_file():
            if partial:continue
            raise ValueError('Missing completed audit batch '+name)
        batch_rows=inspect_batch(source,dest);rows.extend(batch_rows);done.append(name)
    if not rows:raise ValueError('No completed batches')
    counts=Counter(native_cases=len(rows),actual_observer_views=len(rows)*8,modeled=sum(r['model'] for r in rows),
        distinct_hair_states=len({(r['icon'],r['state']) for r in rows}),neutral_front_only=sum(bool(r['neutral']) for r in rows))
    counts['fallback']=len(rows)-counts['modeled']
    for r in rows:
        for k in ('issues','notes'):
            for s in r[k].split(';'):
                if s:counts[s.split(':',1)[-1]]+=1
    comparison={}
    if baseline:
        with (baseline/'hair-eye-audit.csv').open(encoding='utf-8',newline='') as f:
            old={r['id']:r for r in csv.DictReader(f)}
        now={r['id']:r for r in rows}
        if set(old)!=set(now):raise ValueError('Baseline and final native hair coverage differ')
        failures=[]
        for case,row in now.items():
            before=old[case]
            if int(before['model']) and not row['model']:failures.append({'case':case,'issue':'prior 3D hair receipt now native fallback'})
            if 'front_exact_source_omitted' in before['notes'] and 'front_exact_source_omitted' in row['notes']:
                failures.append({'case':case,'issue':'previous proved front iris still omitted'})
        comparison={'previous_front_source_omissions':sum('front_exact_source_omitted' in r['notes'] for r in old.values()),
            'final_front_source_omissions':sum('front_exact_source_omitted' in r['notes'] for r in now.values()),
            'new_neutral_cases':sum(not int(old[c]['neutral']) and bool(r['neutral']) for c,r in now.items()),
            'comparison_failures':failures}
    output.mkdir(parents=True,exist_ok=False)
    with (output/'hair-eye-audit.csv').open('w',encoding='utf-8',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0].keys());writer.writeheader();writer.writerows(rows)
    summary={'counts':dict(counts),'completed_batches':done,'expected_batches':len(plan['batches']),
        'hard_issue_cases':sum(bool(r['issues']) for r in rows),'review_note_cases':sum(bool(r['notes']) for r in rows),'baseline_comparison':comparison}
    (output/'hair-eye-summary.json').write_text(json.dumps(summary,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(summary,indent=2));
    if strict and (summary['hard_issue_cases'] or comparison.get('comparison_failures') or len(done)!=len(plan['batches'])):raise SystemExit(1)
    return summary

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('inputs',type=Path);p.add_argument('results',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--partial',action='store_true');p.add_argument('--baseline',type=Path);p.add_argument('--strict',action='store_true');a=p.parse_args();report(a.inputs,a.results,a.output,a.partial,a.baseline,a.strict)
