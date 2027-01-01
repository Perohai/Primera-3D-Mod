# SPDX-License-Identifier: AGPL-3.0-only
"""Strict actual source/atlas/production geometry + D3D A/B base-face audit.

Feature pixels are intentionally artistic, not received hidden expression.
The nose uses actual head material and the mouth must use actual visible
skin; native lips/face cover must not be supplanted by a generic feature.
"""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path
from mannequin_qa import load_results,NATIVE_ORDER
from eye_shape_qa import evidence
from eye_qa import unpack

MOUTH=('...........','..SSSSSSS..','.SLLLLLLLS.','..SSSSSSS..','...........')
BASE_POSITIVE={'male','female-pale','dark-male','dark-female','heterochromia-uniform','left-only','right-only','no-irises','derived-dead','left-blink','hair-crewcut','held-clear'}


def feature_zone(side,feature):
    if side=='s':return (range(15,17),range(6,8)) if feature=='nose' else (range(14,17),range(8,10))
    if side=='e':return (range(18,20),range(7,8)) if feature=='nose' else (range(18,20),range(8,10))
    if side=='w':return (range(12,14),range(7,8)) if feature=='nose' else (range(12,14),range(8,10))
    return (),()


def known_cover(desc,side,feature):
    xs,ys=feature_zone(side,feature)
    for layer in desc['face_source_alpha']:
        zone=layer['alpha'].get(side)
        if zone is None:continue
        opacity=int(layer['tint'],16)>>24
        for x in xs:
            for y in ys:
                if (zone['window'][y-zone['y']][x-zone['x']]*opacity+127)//255>8:return True
    return False


def expected_mouth(skin):
    values={'.':(0,0,0,0),'S':tuple(int(skin[i]*v) for i,v in enumerate((.84,.73,.70)))+(255,),
            'L':tuple(int(skin[i]*v) for i,v in enumerate((.60,.47,.45)))+(255,)}
    return bytes(c for row in MOUTH for ch in row for c in values[ch])


def tab(path,keys):
    rows={}
    with path.open(encoding='utf-8',newline='') as f:
        for row in csv.DictReader(f,delimiter='\t'):
            key=tuple(row[k] if k=='case' else int(row[k]) for k in keys)
            if key in rows:raise ValueError('Duplicate face result '+str(key))
            rows[key]=row
    return rows


def audit(manifest,results):
    _,expected,metrics=load_results(manifest,results);eyes,eye_raster=evidence(results,expected)
    face=tab(results/'face.tsv',('case',));raster=tab(results/'face-raster.tsv',('case','elevation','octant'))
    if set(face)!={(c,) for c in expected} or set(raster)!=set(metrics):raise ValueError('Missing face proof or views')
    counts=Counter();defects=[];notes=[]
    def check(ok,case,text):
        if not ok:defects.append({'case':case,'issue':text})
    for case,desc in expected.items():
        name=desc['fixture'].removeprefix('eyeqa-face-');native=desc['native_direction'];front=NATIVE_ORDER[native]
        f=face[case,];model=bool(int(f['model']));nose=int(f['nose_sides']);mouth=int(f['mouth_sides']);patch=bytes.fromhex(f['mouth_rgba']);head=bytes.fromhex(f['head_rgba'])
        counts['native_cases']+=1;counts['observer_views']+=desc['elevations']*8;counts['modeled_cases']+=model
        check(model==bool(metrics[case,0,0]['model']),case,'face model admission mismatch')
        check(not nose&~13 and mouth in (0,1),case,'unsupported generic face direction')
        check(len(patch)==220 and len(head)==4096,case,'unexpected face readback extent')
        check(bool(nose)==bool(nose&1),case,'nose profile without attached front')
        check(bool(mouth)==any(patch[3::4]),case,'mouth flag and declared actual texture disagree')
        if not model or native=='n':check(not nose and not mouth,case,'native fallback/rear-only receipt invented generic face')
        if not model:counts['fallback_cases']+=1
        if model:
            for side,bit in (('s',1),('e',4),('w',8)):
                if nose&bit:check(not known_cover(desc,side,'nose') and not known_cover(desc,native,'nose'),case,'nose drawn on proven native cover')
            if mouth:
                check(not known_cover(desc,'s','mouth') and not known_cover(desc,native,'mouth'),case,'mouth drawn through proven native cover')
                x={'s':15,'e':18,'w':13}[native];skin=head[4*(8*32+x):4*(8*32+x)+4]
                check(skin[3]>8,case,'mouth material not backed by opaque received head region')
                check(all(abs(a-b)<=1 for a,b in zip(patch,expected_mouth(skin))),case,'neutral mouth not exact observed skin-derived two shades')
                ref=desc.get('source_visible_skin',{}).get('8') if desc.get('source_visible_skin') else None
                if ref and ref[3]>8:check(all(abs(a-b)<=1 for a,b in zip(skin,ref)),case,'neutral mouth skin changed native visible material')
            # Existing native lipstick/beard marks in the actual head region
            # must not be replaced by artistic generic mouth texels.
            for m in desc.get('source_face_marks',[]):
                x,y=m['x'],m['y'];actual=head[4*(y*32+x):4*(y*32+x)+4]
                if m.get('source_head_alpha',0)>8 or m['role']=='Lips':
                    check(actual[3]>8,case,'native face mark disappeared from supported head material')
                    counts['source_face_mark_checks']+=1
                    check(all(abs(a-b)<=1 for a,b in zip(actual,m['rgba'])),case,'actual lipstick/beard source color overwritten')
            if name in BASE_POSITIVE and native!='n':
                check(nose&1 and mouth,case,'ordinary positively uncovered face not admitted')
            if name in ('guard-closed','swat-closed'):
                # These actual closed-visor sprites cover the eyes/nose but
                # leave the central lower mouth opening alpha-clear in S/E/W.
                # Do not confuse closed visor with a fully closed facial mask.
                check(not nose,case,'closed visor exposed generic nose')
                if native!='n' and not known_cover(desc,'s','mouth') and not known_cover(desc,native,'mouth'):
                    check(mouth,case,'proved exposed lower mouth under visor was suppressed')
            if name in ('mod-sealed','mod-visor','held-alternate-cover'):
                check(not nose and not mouth,case,'fully closed/uncertain cover exposed generic face')
        counts['nose_cases']+=bool(nose);counts['mouth_cases']+=bool(mouth)
        actual=eyes[case]
        check(not actual['other_alpha'],case,'unexpected atlas eye/face region material')
        check(not actual['detail_n'],case,'rear eye detail')
        # Existing observed native color remains exact; retain safe omitted
        # unproved alternates, never synthesize a raw unobserved iris.
        for eye,col,side,prefix,raw_key in (('eyes_l','s_left','s','left','s_left'),('eyes_r','s_right','s','right','s_right'),('eyes_l','e_left','e','left','e_left'),('eyes_r','w_right','w','right','w_right')):
            wanted=desc['expected_eyes'][eye]['sides'][side]['rgba'];got=unpack(actual[raw_key])
            if not model:check(got[3]==0,case,'native fallback retained raw iris')
            elif not wanted:check(got[3]==0,case,'hidden/absent source iris invented')
            elif got[3]:check(all(abs(a-b)<=1 for a,b in zip(got,wanted)),case,'received eye color changed')
            elif side==native:check(False,case,'visible exact native iris lost')
        for e in range(desc['elevations']):
            for a in range(8):
                r=raster[case,e,a];nt=int(r['nose_triangles']);mt=int(r['mouth_triangles']);relative=(a-front)%8
                check(nt<=12 and mt<=2,case,'face geometry exceeds bounded body mesh')
                if relative in (3,4,5):check(not nt and not mt,case,'rear quadrant emitted generic face geometry')
                if relative in (2,6):check(not mt,case,'profile rendered a generic mouth on invisible far face')
                if not nose:check(not nt,case,'inactive nose emitted triangles')
                if not mouth:check(not mt,case,'inactive mouth emitted triangles')
                if e==0 and a==front and model:
                    check(int(r['raster_ab_measured'])==1,case,'missing actual frontal D3D A/B')
                    for flag,feature,tris in ((nose,'nose',nt),(mouth,'mouth',mt)):
                        if flag:
                            check(tris>0,case,f'front {feature} mesh not submitted')
                            pixel_count=int(r[feature+'_diff_pixels']);counts[feature+'_visible_rasters']+=pixel_count>0
                            if name in BASE_POSITIVE:check(pixel_count>0,case,f'bare {feature} invisible in actual D3D A/B')
                            elif not pixel_count:notes.append({'case':case,'issue':f'covered/subpixel {feature} has no frontal A/B changed pixels'})
                    if int(r['mouth_diff_pixels']):
                        check(int(r['mouth_focus_pick'])==1,case,'actual mouth pixel did not pick native opaque same-Cid head')
                        counts['mouth_focused_native_picks']+=int(r['mouth_focus_pick'])==1
                    er=eye_raster[case,e,a];left,right=er['left_projected_w'],er['right_projected_w']
                    if left and right:
                        check(abs(left-right)<=max(1.0,.16*max(left,right)),case,'front eye geometry proportions differ')
                        counts['paired_front_eye_geometry']+=1
        counts['model_camera_picks']+=sum(bool(metrics[case,e,a]['pick']) for e in range(desc['elevations']) for a in range(8) if model)
    return {'counts':dict(counts),'defects':defects,'visual_review_notes':notes}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('manifest',type=Path);p.add_argument('results',type=Path);p.add_argument('output',type=Path);p.add_argument('--strict',action='store_true')
    a=p.parse_args();report=audit(a.manifest,a.results);a.output.mkdir(exist_ok=False,parents=True)
    (a.output/'face-report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');print(json.dumps(report['counts'],indent=2));print('Defects',len(report['defects']),'review notes',len(report['visual_review_notes']));
    for d in report['defects'][:40]:print(d)
    raise SystemExit(1 if a.strict and report['defects'] else 0)
