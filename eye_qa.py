# SPDX-License-Identifier: AGPL-3.0-only
"""Strict actual native eye atlas + visible D3D9 eye acceptance review."""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path
from mannequin_qa import load_results,NATIVE_ORDER,sheet

CANONICAL=(('eyes_l','s','s_left',1,'left_flags','green'),('eyes_r','s','s_right',1,'right_flags','cyan'),
           ('eyes_l','e','e_left',2,'left_flags','green'),('eyes_r','w','w_right',4,'right_flags','cyan'))

def read_evidence(path,expected):
    rows={}
    with (path/'eyes.tsv').open(newline='',encoding='utf-8') as stream:
        for r in csv.DictReader(stream,delimiter='\t'):
            case=r.pop('case')
            if case in rows or case not in expected:raise ValueError('Unexpected/duplicate eye proof '+case)
            rows[case]={k:int(v,16 if k in ('s_left','s_right','e_left','w_right') else 10) for k,v in r.items()}
    if set(rows)!=set(expected):raise ValueError(f'Missing eye proof {set(expected)-set(rows)}')
    return rows

def unpack(v):return [(v>>(8*i))&255 for i in range(4)]

def inspect(config,expected,views,proof,baseline=None,radius=62):
    errors=[];counts=Counter();visibility=[];omissions=[]
    def test(ok,case,reason):
        if not ok:errors.append({'case':case,'issue':reason})
    for case,desc in expected.items():
        row=proof[case];native=desc['native_direction'];front=NATIVE_ORDER[native];rear=(front+4)%8
        model=bool(views[case,0,0]['model']);counts['native_cases']+=1;counts['modeled_cases']+=model
        counts['observer_views']+=desc['elevations']*8
        test(model==bool(row['model']) and row['native']=='snew'.index(native),case,'GPU eye proof/native camera disagreement')
        if baseline:
            old_model=bool(baseline[case,0,0]['model'])
            test(model or not old_model,case,'formerly modeled ordinary source fell back')
            if model and not old_model:counts['newly_modeled_cases']+=1
        if desc['fixture'].startswith('eyeqa-guard-'):
            # The verified guard-family lateral proof cannot be approved by
            # leaving all actors native. Closed/open N raw state still cannot
            # prove the visor, so that direction must remain exact native.
            if desc['fixture']=='eyeqa-guard-dressed':
                test(model,case,'ordinary guard outfit without helmet should stay modeled')
            else:
                test(model==(native!='n'),case,'guard helmet expected proven S/E/W shell, ambiguous N native')
        flags={'left_flags':0,'right_flags':0}
        if not model:
            counts['fallback_cases']+=1
            test(not row['left_flags'] and not row['right_flags'] and not row['other_alpha'],case,'native fallback retained eye geometry')
            continue
        test(not row['other_alpha'],case,'eye-material atlas contains noncanonical or rear texel')
        is_plain=any(desc['fixture']=='eyeqa-'+n for n in ('male-heterochromia','female-heterochromia','same-blue','same-brown','left-only','right-only','no-irises','left-blink','closed-both','blink-alpha-zero','head-bandage'))
        for eye,side,col,flag,which,metric in CANONICAL:
            want=desc['expected_eyes'][eye]['sides'][side]['rgba'];got=unpack(row[col])
            if got[3]>8:flags[which]|=flag
            if want is None:
                test(got[3]==0,case,f'{col} material invented or shown behind proven opaque source cover {got}')
            elif got[3]:
                test(got==want,case,f'{col} actual GPU iris/lens compositing {got} != source {want}')
                counts['exact_iris_texels']+=got==want
            else:
                if side==native or is_plain:
                    test(False,case,f'{col} actual source iris dropped {want}')
                else:omissions.append({'case':case,'coordinate':col,'why':'alternate covering source may be unresolved'})
        test(row['left_flags']==flags['left_flags'] and row['right_flags']==flags['right_flags'],case,'eye geometry flag differs from exact visible atlas material')
        for e in range(desc['elevations']):
            for a in range(8):
                view=views[case,e,a]
                test(view['model'] and view['actual_facing']==row['native'],case,'camera changed model/native facing')
                test(view['visible']>0 and view['pick'],case,'blank/unclickable modeled actor')
                counts['opaque_native_picks']+=bool(view['pick'])
            v=views[case,e,rear]
            test(v['green']==0 and v['cyan']==0,case,f'raw diagnostic iris visible directly behind head elevation {e}')
        # True front is relative to the delivered native actor facing, not
        # necessarily the world-S observer. Compare distinctive diagnostic
        # source hues only; a lens/skin tint is not counted as a raw iris.
        near=views[case,0,front]
        fixture=desc['fixture'];diagnostic=fixture in ('eyeqa-male-heterochromia','eyeqa-female-heterochromia','eyeqa-left-only','eyeqa-right-only','eyeqa-no-irises')
        if diagnostic:
            for eye,metric in (('eyes_l','green'),('eyes_r','cyan')):
                want=desc['expected_eyes'][eye]['sides']['s']['rgba'];actual=near[metric]
                if want:
                    old=baseline[case,0,front][metric] if baseline and radius==62 else None
                    minimum=(max(5,int(old*1.15)) if old is not None else (2 if radius>=100 else 5))
                    test(actual>=minimum,case,f'{eye} at true front has {actual} pixels, needs {minimum}')
                    visibility.append({'case':case,'eye':eye,'radius':radius,'front_pixels':actual,'old_front_pixels':old})
                else:test(actual==0,case,f'{eye} unobserved or missing but visible at true front')
        if fixture in ('eyeqa-blindfold','eyeqa-sunglasses','eyeqa-hair-over-both','eyeqa-swat-closed','eyeqa-closed-both','eyeqa-explicit-missing','eyeqa-no-irises'):
            for e in range(desc['elevations']):
                for a in range(8):
                    v=views[case,e,a]
                    test(not v['green'] and not v['cyan'],case,f'raw diagnostic hue leaked through cover/missing eye at {e}/{a}')
        if fixture in ('eyeqa-eyepatch','eyeqa-eyepatch-flipped','eyeqa-left-blink','eyeqa-hair-over-one','eyeqa-modular-hair-one'):
            for eye,metric in (('eyes_l','green'),('eyes_r','cyan')):
                want=desc['expected_eyes'][eye]['sides']['s']['rgba']
                # Exact unmodified diagnostic tint is the only positive raw
                # hue. Skin-colored blink appears as a covered eye, not glow.
                if want and want[:3] in ([64,192,72],[24,192,224]):continue
                test(near[metric]==0,case,f'{eye} hidden/closed eye leaked raw color at true front')
    return {'counts':dict(counts),'defects':errors,'alternate_safe_omissions':omissions,'front_visibility':visibility}

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('manifest',type=Path);p.add_argument('results',type=Path)
    p.add_argument('--baseline',type=Path);p.add_argument('--radius',type=float,default=62);p.add_argument('--strict',action='store_true')
    p.add_argument('--output',type=Path);p.add_argument('--sheet-case',action='append',default=[]);a=p.parse_args()
    config,expected,views=load_results(a.manifest,a.results);proof=read_evidence(a.results,expected);old=None
    if a.baseline:_,_,old=load_results(a.manifest,a.baseline)
    report=inspect(config,expected,views,proof,old,a.radius)
    if a.output:
        a.output.mkdir(parents=True,exist_ok=False);(a.output/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        for name in a.sheet_case:sheet(name,expected[name],views,a.results,a.output,a.baseline,old)
    print(json.dumps({'counts':report['counts'],'defects':len(report['defects']),'alternate_safe_omissions':len(report['alternate_safe_omissions'])},indent=2))
    for r in report['defects'][:60]:print('FAIL',r)
    for r in report['front_visibility']:print('FRONT',r)
    return int(a.strict and bool(report['defects']))

if __name__=='__main__':raise SystemExit(main())
