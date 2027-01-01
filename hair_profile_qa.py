# SPDX-License-Identifier: AGPL-3.0-only
"""Strict exact new hair contour admission, actual texture/geometry and eye
regression gate. Separate from probabilistic hair_seam_qa ranking.
"""
import argparse
from collections import Counter,defaultdict
import csv
import json
from pathlib import Path
from PIL import Image
from asset_utils import fingerprint
from prepare_gags_qa import Sources,norm
from prepare_mannequin_qa import FACE,HAIR
from mannequin_qa import load_results,NATIVE_ORDER,rendered_sheet
from eye_shape_qa import evidence

# Independent reviewed roster and expected exact-cut IDs, not a heuristic on
# source names. Existing unapproved locks are not promoted by this change.
ROSTER={key:i+1 for i,key in enumerate([(FACE,s) for s in ('hair_medfade','hair_highfade','hair_buzzcut','hair_trimmed',
    'hair_bowlcut_over_eyes','hair_d','hair_poofy','hair_bedheadv4','hair_bigflattop','hair_crewcut','hair_bobcurl','hair_ombre',
    'hair_bob2','hair_lowfade','hair_nofade','hair_volaju')]+[(HAIR,s) for s in ('coffee_house','volaju','stride')])}
COFFEE=(FACE,'hair_coffeehouse')
DIRECTIONS='snew'
RELATIVE=('s',None,'w',None,'n',None,'e',None)


def wanted_atlas(sources,desc):
    icon,state=desc['hair_icon'],desc['hair_state'];tint=int(desc.get('hair_tint','ff48bce8'),16)
    out=[]
    for side in range(4):
        im,_=sources.tile(icon,state,side);data=bytearray(im.tobytes())
        for at in range(0,len(data),4):
            for k in range(4):data[at+k]=(data[at+k]*((tint>>(8*k))&255)+127)//255
            if not data[at+3]:data[at:at+3]=b'\0\0\0'
        out.append(fingerprint(Image.frombytes('RGBA',(32,32),norm(data))))
    return out


def read_shape(results):
    rows={}
    with (results/'hair-seam.tsv').open(newline='',encoding='utf-8') as f:
        for r in csv.DictReader(f,delimiter='\t'):
            case=r.pop('case')
            if case in rows:raise ValueError('Duplicate hair proof '+case)
            rows[case]={k:int(v,16 if k.startswith('atlas_') or k=='geometry_hash' else 10) for k,v in r.items()}
    return rows


def audit(manifest,results,assets,repo,baseline=None,require_all=False):
    _,expected,views=load_results(manifest,results);eye,raster=evidence(results,expected);shape=read_shape(results)
    if set(shape)!=set(expected):raise ValueError('Missing actual cut/atlas proof')
    old_views=old_eyes=old_raster=None
    if baseline:
        _,_,old_views=load_results(manifest,baseline);old_eyes,old_raster=evidence(baseline,expected)
    sources=Sources(assets,repo);counts=Counter();fail=[];notes=[];shape_keys=defaultdict(set);directions=defaultdict(set);atlas_cache={}
    def check(ok,case,issue):
        if not ok:fail.append({'case':case,'issue':issue})
    for case,c in expected.items():
        r=shape[case];key=c['hair_icon'],c['hair_state'];native=c['native_direction'];front=NATIVE_ORDER[native]
        positive=c.get('expect_new_shape',key==COFFEE or key in ROSTER)
        model=bool(r['model']);counts['native_cases']+=1;counts['observer_views']+=c['elevations']*8;counts['model_cases']+=model
        check(model==bool(views[case,0,0]['model']),case,'shape proof and actual model mismatch')
        if positive:
            counts['approved_positive_cases']+=1;directions[key].add(native)
            check(model and r['valid'] and r['profile_sides']==15,case,'approved source not admitted on native cardinal')
            check((r['coffeehouse']==1 and r['compact_cut']==0) if key==COFFEE else (r['coffeehouse']==0 and r['compact_cut']==ROSTER[key]),case,'wrong exact source contour ID')
            check(0<r['faces']<=100,case,'approved cap faces outside bounded geometry budget')
            shape_keys[key].add((r['geometry_hash'],r['faces']));cache_key=key,c.get('hair_tint','ff48bce8')
            if cache_key not in atlas_cache:atlas_cache[cache_key]=wanted_atlas(sources,c)
            for d in range(4):
                check(r['atlas_'+DIRECTIONS[d]]==atlas_cache[cache_key][d],case,'approved native directional hair RGBA changed at '+DIRECTIONS[d]);counts['atlas_comparisons']+=1
        else:
            check(not r['coffeehouse'] and not r['compact_cut'],case,'unapproved/altered hair promoted')
            counts['unapproved_or_guard_cases']+=1
        if baseline:
            check(model==bool(old_views[case,0,0]['model']),case,'existing actor admission changed')
            # Click, source eyes, covers and exact native iris/blink material
            # are unaffected by the new hair shape; material comparison is
            # byte-exact even where physical visibility changes.
            check(eye[case]==old_eyes[case],case,'eye source/patch/neutral proof changed with hair shape')
            if not positive:
                # Unapproved cuts (including the rejected messy_chop) stay
                # exactly old geometry. Prove no incidental visual change or
                # residual disappeared profile eye on control cases.
                with Image.open(rendered_sheet(results,case)) as a,Image.open(rendered_sheet(baseline,case)) as b:
                    check(a.convert('RGB').tobytes()==b.convert('RGB').tobytes(),case,'unapproved hair control pixels differ from baseline')
                counts['unchanged_control_images']+=1
        for e in range(c['elevations']):
            for a in range(8):
                check(not model or bool(views[case,e,a]['pick']),case,f'opaque same-Cid native pick failed at {e}/{a}')
                counts['native_picks']+=bool(model and views[case,e,a]['pick'])
                if baseline and positive:
                    rel=(a-front)%8
                    for eye_name,prefix,profile in (('eyes_l','left','e'),('eyes_r','right','w')):
                        before=old_raster[case,e,a][prefix+'_pixels'];after=raster[case,e,a][prefix+'_pixels']
                        if rel%2==0:
                            side=RELATIVE[rel];clear=c['expected_eyes'][eye_name]['sides'].get(side,{}).get('rgba') is not None
                        else:
                            sides=(RELATIVE[(rel-1)%8],RELATIVE[(rel+1)%8]);clear=('s' in sides and profile in sides and all(c['expected_eyes'][eye_name]['sides'].get(s,{}).get('rgba') is not None for s in sides))
                        if clear and before>=2 and after==0:
                            if e==0:check(False,case,f'clear actual {prefix} iris became invisible at normal observer {a}')
                            else:notes.append({'case':case,'issue':f'clear {prefix} iris became invisible at elevation {e} observer {a}'})
    for key,hashes in shape_keys.items():
        check(len(hashes)==1,f'{key[0]}#{key[1]}','approved geometry changes with native direction or tint')
    if require_all:
        check(set(directions)==set(ROSTER)|{COFFEE},'roster','not all reviewed 19+coffeehouse source families present')
        for key,actual in directions.items():check(actual==set(DIRECTIONS),f'{key[0]}#{key[1]}','approved model missing one or more native directions')
    counts['approved_source_families']=len(directions)
    return {'counts':dict(counts),'defects':fail,'elevated_view_review':notes,'geometry_signatures':{f'{k[0]}#{k[1]}':sorted(list(v)) for k,v in shape_keys.items()}}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('manifest',type=Path);p.add_argument('results',type=Path);p.add_argument('assets',type=Path);p.add_argument('repo',type=Path);p.add_argument('output',type=Path);p.add_argument('--baseline',type=Path);p.add_argument('--require-all',action='store_true');p.add_argument('--strict',action='store_true')
    a=p.parse_args();report=audit(a.manifest,a.results,a.assets,a.repo,a.baseline,a.require_all);a.output.mkdir(parents=True,exist_ok=False);(a.output/'hair-profile-report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');print(json.dumps(report['counts'],indent=2));print('Defects',len(report['defects']),'raised/lowered review',len(report['elevated_view_review']));
    for d in report['defects'][:40]:print(d)
    raise SystemExit(1 if a.strict and report['defects'] else 0)
