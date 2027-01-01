# SPDX-License-Identifier: AGPL-3.0-only
"""Stage 8 actual source/eye-art atlas, D3D9 raster morphology and native pick gate.

The raw source iris at y6 remains independent evidence. An authored eye glyph
or neutral inferred counterpart never has the status of observed native art.
Compare eye materials independently of the renderer's implementation and
measure visible projected shape, not just an increase in coloured pixels.
"""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path
from mannequin_qa import load_results,NATIVE_ORDER
from eye_qa import CANONICAL,unpack
from prepare_eye_qa import lid_tint

GLYPH=('...OOOOO...','..OWIIIWO..','.OWWIPIWWO.','OWWIIPIIWWO','.OWWIPIWWO.','..OWIIIWO..','...OOOOO...')
FLAT=('...........',)*3+('...IIIII...',)+('...........',)*3
PALETTE={'W':[232,222,204,255],'P':[28,24,22,255],'O':[96,68,56,255]}
NEUTRAL=[100,100,100,255]
FRONT_POSITIVE={'male-heterochromia','female-heterochromia','same-blue','same-brown','left-only','right-only',
                'dark-brown','same-gray','dark-skin-blue','dark-skin-brown','derived-near-miss',
                'blink-alpha-zero','derived-blink-zero','uncovered-crewcut','uncovered-hair-d',
                'guard-dressed'}

def evidence(path,expected):
    rows={}
    with (path/'eyes.tsv').open(newline='',encoding='utf-8') as f:
        for r in csv.DictReader(f,delimiter='\t'):
            case=r.pop('case')
            if case in rows or case not in expected:raise ValueError('Duplicate/unexpected eye proof '+case)
            rows[case]={k:bytes.fromhex(v) if k.startswith('patch_') else int(v,16 if k in ('s_left','s_right','e_left','w_right') else 10) for k,v in r.items()}
    if set(rows)!=set(expected):raise ValueError('Missing eye proof '+str(set(expected)-set(rows)))
    raster={}
    with (path/'eye-raster.tsv').open(newline='',encoding='utf-8') as f:
        for r in csv.DictReader(f,delimiter='\t'):
            case=r.pop('case');e=int(r.pop('elevation'));a=int(r.pop('octant'));key=(case,e,a)
            if key in raster:raise ValueError('Duplicate eye raster '+str(key))
            raster[key]={k:float(v) if '.' in v else int(v) for k,v in r.items()}
    keys={(c,e,a) for c,d in expected.items() for e in range(d['elevations']) for a in range(8)}
    if set(raster)!=keys:raise ValueError('Missing/unexpected raster views')
    return rows,raster

def blended(base,occluders):
    rgba=list(base)
    for layer in occluders:
        src=layer['rgba'];a=src[3]
        rgba=[(src[c]*a+rgba[c]*(255-a)+127)//255 for c in range(3)]+[255]
    return rgba

def wanted_patch(iris,detailed,occluders=(),cover=0):
    palette={k:blended(v,occluders) for k,v in PALETTE.items()};palette['I']=iris;palette['.']=[0,0,0,0]
    output=[]
    for y,row in enumerate(GLYPH if detailed else FLAT):
        for x,ch in enumerate(row):
            dx=-1 if x<2 else 1 if x>=9 else 0;dy=-1 if y==0 else 1 if y==6 else 0
            # Edge candidate must respect its exact source opaque/neutral
            # neighboring texel. Center iris remains exact source material.
            if (dx or dy) and cover&(1<<((dy+1)*3+dx+1)):ch='.'
            output.extend(palette[ch])
    return bytes(output)

def lid_color(c,head):
    if c is None or head is None:return False
    h=int(head,16)
    return any(all(abs(c[i]-((colour>>(8*i))&255))<=3 for i in range(3)) for colour in (h,lid_tint(h)))

def inspect(expected,views,proof,raster,old=None,radius=62,fit_face=False):
    counts=Counter();issues=[];omissions=[];face_metrics=[]
    def check(ok,case,issue):
        if not ok:issues.append({'case':case,'issue':issue})
    for case,desc in expected.items():
        row=proof[case];native=desc['native_direction'];front=NATIVE_ORDER[native];rear=(front+4)%8;name=desc['fixture'].removeprefix('eyeqa-')
        model=bool(views[case,0,0]['model']);counts['native_cases']+=1;counts['modeled_cases']+=model
        counts['observer_views']+=desc['elevations']*8
        check(bool(row['model'])==model and row['native']=='snew'.index(native),case,'source/native camera model evidence disagreement')
        if old is not None:
            before=bool(old[case,0,0]['model']);check(before==model,case,'existing source model admission changed')
        if name.startswith('guard-'):
            check(model==((native!='n') or name=='guard-dressed'),case,'guard known shell admission changed')
        check(row['other_alpha']==0,case,'noncanonical/rear eye material exists')
        if not model:
            counts['fallback_cases']+=1
            check(not row['neutral_eye'] and not row['left_flags'] and not row['right_flags'] and all(not any(row['patch_'+x]) for x in ('s_left','s_right','e_left','w_right')),case,'native fallback retained synthetic eye geometry')
            continue
        flags={'left_flags':0,'right_flags':0};neutral=row['neutral_eye'];counts['neutral_front_only_cases']+=bool(neutral)
        # Only the visible currently received near iris can establish a
        # generic artistic counterpart. An omitted far-eye source in this
        # profile is not evidence of biological absence; neutral is labelled.
        near_id=1 if native=='e' else 2 if native=='w' else 0
        far_id=3-near_id if near_id else 0
        near_eye='eyes_l' if near_id==1 else 'eyes_r'
        near_source=desc['expected_eyes'][near_eye]['sides'].get(native,{}) if near_id else {}
        near_base=near_source.get('base_rgba');near_visible=bool(near_source.get('rgba') and not lid_color(near_base,desc.get('head_tint')))
        source_clear=desc.get('neutral_source_clear',False)
        neighbors=desc.get('eye_neighborhoods')
        if fit_face:
            if not neighbors:raise ValueError('Fitted face regression requires independent source eye neighborhoods')
            center_clear=not any(neighbors[e]['s']['any_alpha_mask']&16 for e in ('eyes_l','eyes_r'))
            veto=any(l['role'] in ('Headwear','Control','Unknown','Eyes') and not l['state'] in ('eyes_l','eyes_r') for l in desc['layers'])
            source_clear=center_clear and not veto
        check(not neutral or (neutral==far_id and near_visible and source_clear),case,'neutral eye claimed despite visible cover/closed/missing native evidence or wrong direction')
        if source_clear and near_visible and name in FRONT_POSITIVE:
            check(neutral==far_id,case,'regular unobstructed profile did not receive the explicitly artistic front counterpart')
        detail_front={}
        for eye,side,col,flag,which,metric in CANONICAL:
            expected_eye=desc['expected_eyes'][eye]['sides'][side];want=expected_eye['rgba'];got=unpack(row[col]);patch=row['patch_'+col]
            check(len(patch)==11*7*4,case,'eye patch dimensions changed')
            if want is None:check(got[3]==0,case,f'{col} source iris invented or visible through opaque cover')
            elif got[3]:
                check(got==want,case,f'{col} source iris RGBA {got} != {want}')
                counts['exact_source_irises']+=got==want
            elif side==native or name in FRONT_POSITIVE:
                check(False,case,f'{col} actual source iris lost {want}')
            else:omissions.append((case,col))
            eye_id=1 if eye=='eyes_l' else 2
            detailed=bool(row['detail_'+side]&eye_id)
            artistic=neutral==eye_id and side=='s'
            nonzero=any(patch[3::4]);flags[which]|=flag if nonzero else 0
            if artistic:
                check(not got[3] and not detailed,case,f'{col} neutral counterpart falsely marked observed source')
                expected_patch=wanted_patch(NEUTRAL,True,cover=neighbors[eye][side]['any_alpha_mask'] if fit_face else 0)
                counts['neutral_authored_patches']+=1
            elif got[3]:
                base=expected_eye.get('base_rgba');closed=lid_color(base,desc.get('head_tint'))
                check(not (closed and detailed),case,f'{col} closed/blinking eyelid assigned sclera/pupil')
                if not closed and name in FRONT_POSITIVE:
                    check(detailed,case,f'{col} ordinary exact source not stylized')
                expected_patch=wanted_patch(got,detailed,expected_eye.get('occluders',()),neighbors[eye][side]['opaque_alpha_mask'] if fit_face else 0)
                counts['detailed_observed_patches' if detailed else 'flat_observed_patches']+=1
            else:
                expected_patch=bytes(11*7*4)
                check(not detailed,case,f'{col} empty source falsely marked detailed')
            if len(patch)==len(expected_patch):
                mismatches=sum(abs(g-w)>1 for g,w in zip(patch,expected_patch))
                check(not mismatches,case,f'{col} patch {mismatches} material bytes differ from independent eye/lens source-over')
            if side=='s':detail_front[eye]=detailed or artistic
        check(row['left_flags']==flags['left_flags'] and row['right_flags']==flags['right_flags'],case,'eye geometry bits disagree with admitted eye patches')
        for e in range(desc['elevations']):
            for a in range(8):
                v=views[case,e,a];r=raster[case,e,a]
                check(v['model'] and v['actual_facing']==row['native'],case,'camera changed admission/native facing')
                check(v['visible']>0 and v['pick'],case,'model lost whole native opaque pick or visible actor')
                counts['opaque_native_picks']+=bool(v['pick'])
                for eye,prefix in (('eyes_l','left'),('eyes_r','right')):
                    area=r[prefix+'_pixels'];attached=r[prefix+'_attached']
                    if area:check(attached,case,f'{prefix} eye pixel detached from head at {e}/{a}')
                    if a==rear:check(area==0,case,f'{prefix} eye drawn directly behind head at {e}/{a}')
                    if neutral==(1 if prefix=='left' else 2) and a in ((front+2)%8,(front+4)%8,(front+6)%8):
                        check(area==0,case,f'{prefix} inferred eye visible outside front geometry at {e}/{a}')
                    if e==0 and a==front and area:
                        check(r[prefix+'_focus_pick']==1,case,f'{prefix} raster-confirmed eye did not pick actual same-Cid native head pixel')
                        counts['eye_focused_native_picks']+=r[prefix+'_focus_pick']==1
                if a==rear:check(v['green']==0 and v['cyan']==0,case,'raw diagnostic eye color on rear')
        if name in FRONT_POSITIVE:
            r=raster[case,0,front]
            for eye,prefix in (('eyes_l','left'),('eyes_r','right')):
                if not detail_front.get(eye):continue
                area=r[prefix+'_pixels'];s=r[prefix+'_sclera'];i=r[prefix+'_iris'];p=r[prefix+'_pupil'];w=r[prefix+'_w'];h=r[prefix+'_h']
                check(area>0 and r[prefix+'_attached'],case,f'{prefix} detailed frontal material invisible/detached')
                check(r['head_w']>0 and r['head_h']>0 and w<=.47*r['head_w'] and h<=.35*r['head_h'],case,f'{prefix} eye disproportionately occupies head {w}Г—{h} / {r["head_w"]}Г—{r["head_h"]}')
                if radius<=75:
                    check(s>0 and i>0 and p>0,case,f'{prefix} eye not anatomical at r{radius}: sclera{s} iris{i} pupil{p}')
                    check(r[prefix+'_nested']==1,case,f'{prefix} pupil is not centered inside the iris/sclera silhouette')
                    check(p<area-s//2,case,f'{prefix} pupil swallows whole eye')
                counts['front_detailed_rasters']+=1
                counts['front_all_three_materials']+=bool(s and i and p)
                face_metrics.append({'case':case,'eye':prefix,'radius':radius,'pixels':area,'sclera':s,'iris':i,'pupil':p,'outline':r[prefix+'_outline'],'head_width':r['head_w'],'eye_width':w,'eye_height':h})
        if name in ('derived-dead-m','derived-dead-f','derived-dark-closed','closed-both','no-irises','explicit-missing','blindfold','sunglasses','hair-over-both','swat-closed','security-mod-sealed','security-mod-visor'):
            for e in range(desc['elevations']):
                for a in range(8):
                    r=raster[case,e,a]
                    check(not r['left_sclera'] and not r['right_sclera'] and not r['left_pupil'] and not r['right_pupil'],case,f'closed/missing/opaque face exposed detailed eye material at {e}/{a}')
    return {'counts':dict(counts),'defects':issues,'alternate_safe_omissions':omissions,'front_morphology':face_metrics}

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('manifest',type=Path);p.add_argument('results',type=Path)
    p.add_argument('--baseline',type=Path);p.add_argument('--radius',type=float,default=62);p.add_argument('--fit-face',action='store_true');p.add_argument('--strict',action='store_true');p.add_argument('--output',type=Path)
    a=p.parse_args();_,expected,views=load_results(a.manifest,a.results);proof,raster=evidence(a.results,expected);old=None
    if a.baseline:_,_,old=load_results(a.manifest,a.baseline)
    report=inspect(expected,views,proof,raster,old,a.radius,a.fit_face)
    if a.output:
        a.output.mkdir(parents=True,exist_ok=False);(a.output/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({'counts':report['counts'],'defects':len(report['defects']),'alternate_safe_omissions':len(report['alternate_safe_omissions'])},indent=2))
    for r in report['defects'][:70]:print('FAIL',r)
    return int(a.strict and bool(report['defects']))

if __name__=='__main__':raise SystemExit(main())
