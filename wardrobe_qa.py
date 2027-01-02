# SPDX-License-Identifier: AGPL-3.0-only
"""Exhaustive, bounded native wardrobe audit (source-state/phase/cardinal, not items).

Prepare pinned source fixtures, run the existing isolated Windows D3D mannequin,
and compare role-row GPU bytes against actual source alternatives. No game client,
server or player files are opened. An unsupported appearance is reported, never
silently admitted. The optional fast mode measures production atlas + CPU
geometry/clip/pick, not raster visibility.
"""
import argparse
from collections import Counter, defaultdict
from functools import lru_cache
import csv
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import os

from PIL import Image
from asset_utils import fingerprint
from compile_character_layers import family, tag
from compile_structures import read_sheet
from prepare_gags_qa import PIN, Sources, norm
from prepare_mannequin_qa import base, layer, layer_order, semantic, DIRECTIONS
from mannequin_qa import ROLE_BITS, REASONS, NATIVE_ORDER

ROLES = ('Headwear','Outer','Uniform','Shoes','Gloves','Hair','Control','Detail','Overlay','Eyes','FacialHair','Lips')
ISOLATED = frozenset(ROLES[:7])
EMPTY = bytes(4096)
EMPTY_HASH = fingerprint(Image.frombytes('RGBA',(32,32),EMPTY))
EYES = ((0,14,6,'eye_sl'),(0,16,6,'eye_sr'),(2,18,6,'eye_el'),(3,13,6,'eye_wr'))
GUARD = {'1196db135487965c','866be1fdf75232f4','b965505117515a16','ec2501a204ca9a46'}
VEST = '1d443435701c1a04'
NEUTRAL = {(VEST,2,'Outer'):('icons/mob/clothing/suits/armor.dmi','armor'),
           ('7e7d3045ace43115',1,'Gloves'):('icons/mob/clothing/hands.dmi','yellow')}
@lru_cache(maxsize=8192)
def hash32(raw):
    return f'{fingerprint(Image.frombytes("RGBA",(32,32),raw)):016x}'
def file_digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def layout(refs):
    if not refs:raise ValueError('Empty DMI state')
    dirs=1 if refs[0][0]==0 else next((i for i,v in enumerate(refs[1:],1) if v[0]==refs[0][0]),len(refs))
    if dirs not in (1,4,8) or len(refs)%dirs:raise ValueError('Malformed DMI state layout')
    return dirs,len(refs)//dirs

def frame_set(image,refs,phase):
    dirs,count=layout(refs)
    if phase>=count:raise ValueError('Invalid animation phase')
    arts=[image.crop(refs[phase*dirs+(d if dirs>=4 else 0)][1]) for d in range(4)]
    return arts,dirs,count

def alpha(raw):
    return raw[3::4]

def common(frames):
    if not frames:return EMPTY
    out=bytearray(frames[0])
    for other in frames[1:]:
        for p in range(0,4096,4):
            if out[p:p+4]!=other[p:p+4]:out[p:p+4]=b'\0'*4
    return bytes(out)

def parse_selection(value):
    if '::' not in value:raise ValueError('Use exact DMI::STATE')
    icon,state=value.rsplit('::',1)
    if not icon or not state:raise ValueError('Empty DMI/state selection')
    return icon,state

def pinned_frame(source,icon,state,phase,d):
    image,states,digest=source.sheet(icon)
    if state not in states:raise ValueError(f'Unknown DMI state {icon}::{state}')
    arts,dirs,count=frame_set(image,states[state],phase)
    raw=norm(arts[d].tobytes())
    return arts[d],raw,digest,dirs,count

def roster(source,roles,selected,max_states=0):
    explicit=set(selected);out=[];unsupported=[];found=set()
    for folder in ('icons','modular_bandastation'):
        for p in sorted((source.root/folder).rglob('*.dmi')):
            icon=p.relative_to(source.root).as_posix()
            k=family(icon)
            if not k and not any(i==icon for i,s in explicit):continue
            if not roles and not any(i==icon for i,s in explicit):continue
            if k in ROLES and k not in roles and not any(i==icon for i,s in explicit):continue
            # Read dimensions/state layout before pinning only scope-selected sheets.
            image,states=read_sheet(p)
            wanted=[(s,semantic(icon,s)[0]) for s in states if (icon,s) in explicit or semantic(icon,s)[0] in roles]
            if not wanted:continue
            image,states,digest=source.sheet(icon)
            for state,role in wanted:
                found.add((icon,state))
                if max_states and len(out)+len(unsupported)>=max_states:continue
                refs=states[state];dirs,count=layout(refs)
                first=image.crop(refs[0][1])
                row={'icon':icon,'state':state,'role':role,'phases':count,'native_dirs':dirs,
                     'size':list(first.size),'sha256':digest}
                if first.size!=(32,32):
                    row['reason']='unsupported_dimensions';unsupported.append(row);continue
                out.append(row)
    if explicit-found:raise ValueError(f'Unknown explicit states: {sorted(explicit-found)}')
    return out,unsupported

def global_aliases(source,targets):
    # Exact RGBA matching after alpha shortlist; never use produced atlas or
    # generated catalogue as source truth. Only matching source files are
    # validated against pinned Git here; the selected fixtures are all pinned.
    masks={alpha(raw) for raw in targets};matches=defaultdict(set)
    stats=Counter()
    for folder in ('icons','modular_bandastation'):
        for p in (source.root/folder).rglob('*.dmi'):
            icon=p.relative_to(source.root).as_posix()
            with Image.open(p) as im:
                meta=im.info.get('Description','')
                if not meta:continue
                def prop(key,default):
                    m=re.search(r'^\s*'+key+r'\s*=\s*(\d+)',meta,re.M)
                    return int(m[1]) if m else default
                if (prop('width',32),prop('height',32))!=(32,32):continue
                rgba=im.convert('RGBA')
            a=rgba.getchannel('A');cols=rgba.width//32;rows=rgba.height//32;idx=0
            if not cols or not rows:raise ValueError(f'Bad atlas: {icon}')
            stats['source_sheets']+=1
            for block in re.split(r'^state\s*=',meta,flags=re.M)[1:]:
                state=block.splitlines()[0].strip().strip('"')
                dm=re.search(r'^\s*dirs\s*=\s*(\d+)',block,re.M)
                fm=re.search(r'^\s*frames\s*=\s*(\d+)',block,re.M)
                dirs=int(dm[1]) if dm else 1;count=int(fm[1]) if fm else 1
                if dirs not in (1,4,8) or count<1 or idx+dirs*count>cols*rows:
                    raise ValueError(f'Malformed source atlas: {icon}::{state}')
                for j in range(dirs*count):
                    k=idx+j;x=k%cols*32;y=k//cols*32;box=(x,y,x+32,y+32)
                    if a.crop(box).tobytes() not in masks:continue
                    stats['alpha_hits']+=1
                    raw=norm(rgba.crop(box).tobytes())
                    if raw not in targets:continue
                    # A matching file must be the pinned source, even if it
                    # was outside the registered wardrobe family.
                    source.sheet(icon)
                    matches[raw].add((icon,state,j//dirs,j%dirs,dirs))
                idx+=dirs*count;stats['source_frames']+=dirs*count
    return matches,stats

def candidate_proof(source,raw,native,role,aliases):
    rows=[];cross=[]
    for icon,state,phase,d,dirs in sorted(aliases.get(raw,())):
        if dirs!=1 and d!=native:continue
        image,states,digest=source.sheet(icon)
        arts,_,_=frame_set(image,states[state],phase)
        alt=tuple(norm(a.tobytes()) for a in arts)
        if alt[native]!=raw:raise AssertionError('Alias occurrence not exact')
        info={'icon':icon,'state':state,'phase':phase,'direction':d,'dirs':dirs,'role':semantic(icon,state)[0]}
        if info['role']!=role:cross.append(info)
        rows.append((info,alt))
    return rows,cross

def expected_sides(source,raw,side,role,aliases):
    rows,cross=candidate_proof(source,raw,side,role,aliases)
    if not rows:raise AssertionError('Source omitted from global alias roster')
    out=[]
    native=hash32(raw)
    for d in range(4):
        alternatives=list(dict.fromkeys(alt[d] for _,alt in rows))
        material=common(alternatives)
        all_equal=len(alternatives)==1
        # Compare exact source alpha independently. Common accepted pixels
        # require equal RGBA, not simply equal alpha or a silhouette.
        same_alpha=len({alpha(a) for a in alternatives})==1
        approved_neutral=None
        approved_source=NEUTRAL.get((native,side,role))
        if approved_source and same_alpha and len(rows)==2 and not cross:
            proven=[alt[d] for info,alt in rows if (info['icon'],info['state'])==approved_source]
            if len(set(proven))==1:
                # Explicit approved decorative substitute: identical alpha,
                # differing opaque RGB sourced from visible E palette only.
                pal={raw[i:i+3] for i in range(0,4096,4) if raw[i+3]}
                candidate=proven[0]
                def palette_proves(pattern):
                    return all(pattern[i+3]==0 or all(a[i:i+4]==pattern[i:i+4] for a in alternatives)
                               or pattern[i:i+3] in pal for i in range(0,4096,4))
                possible=[a for a in alternatives if palette_proves(a)]
                if possible==[candidate]:
                    approved_neutral=hash32(candidate)
        # Worst source-alpha mismatch if a renderer simply replays the
        # received side on another face. This is a ranking aid, not a
        # measured screenshot defect or permission to copy one variant.
        incoming=alpha(raw);missing=extra=0;missing_pct=0.
        for alternative in alternatives:
            coverage=alpha(alternative)
            miss=sum(bool(b) and not a for a,b in zip(incoming,coverage))
            add=sum(bool(a) and not b for a,b in zip(incoming,coverage))
            missing=max(missing,miss);extra=max(extra,add)
            missing_pct=max(missing_pct,100.*miss/max(1,sum(bool(b) for b in coverage)))
        out.append({'exact':hash32(alternatives[0]) if all_equal else None,
                    'common':hash32(material),'same_alpha':same_alpha,
                    'replay_missing_alpha_pixels':missing,'replay_extra_alpha_pixels':extra,
                    'replay_missing_alpha_pct':round(missing_pct,2),
                    'candidate_hashes':sorted({hash32(a) for a in alternatives}),
                    'approved_neutral':approved_neutral,
                    'eye_opaque':{col:material[4*(y*32+x)+3]==255 for s,x,y,col in EYES if s==d},
                    'native':d==side})
    return out, [info for info,_ in rows],cross

def make_case(source,case_id,record,native,phase,body_rows,extra_rows,aliases,kind='isolated'):
    icon,state,role=record['icon'],record['state'],record['role']
    art,target_raw,digest,dirs,_=pinned_frame(source,icon,state,phase,native)
    target=layer(icon,state)
    rows=sorted(body_rows+extra_rows+[target],key=layer_order)
    pieces=[];details=[];omitted=[];target_index=99
    for row in rows:
        loc,st,tint=row
        fr,raw,sha,nd,pc=pinned_frame(source,loc,st,phase if row is target else 0,native)
        record2={'icon':loc,'state':st,'phase':phase if row is target else 0,'direction':DIRECTIONS[native],
                 'size':list(fr.size),'hash':f'{fingerprint(fr):016x}','sha256':sha,'tint':f'{tint:08x}','role':semantic(loc,st)[0]}
        if not fr.getchannel('A').getbbox():
            omitted.append(record2);continue
        if row is target:target_index=len(details)
        if not 0<fr.width<=96 or not 0<fr.height<=96:raise ValueError('Oversize test layer')
        pieces.append(struct.pack('<HHIQ',fr.width,fr.height,tint,fingerprint(fr))+raw);details.append(record2)
    name=f'wardrobe-{role.lower()}-{case_id}-l{target_index:02d}-{DIRECTIONS[native]}'
    namebytes=name.encode('ascii')
    encoded=struct.pack('<HBBBB',len(namebytes),native,1,0,len(pieces))+namebytes+b''.join(pieces)
    expected,source_aliases,cross=(expected_sides(source,target_raw,native,role,aliases)
                                if target_index!=99 else ([],[],[]))
    desc={'id':name,'fixture':name,'native_direction':DIRECTIONS[native],'elevations':1,
          'require_model':False,'policy':'wardrobe','layers':details,'omitted_blank':omitted,
          'target':{'icon':icon,'state':state,'phase':phase,'role':role,'index':target_index,
                    'native_hash':hash32(target_raw),'kind':kind,'alias_roster':source_aliases,'cross_role_aliases':cross,
                    'expected_sides':expected}}
    return desc,encoded

def prepare(args):
    output=args.output.resolve()
    if output.exists():raise FileExistsError(output)
    source=Sources(args.assets,args.repo)
    roles=set(args.role);explicit=list(args.select);outfits=[]
    if args.priority_plan:
        plan=json.loads(args.priority_plan.read_text(encoding='utf-8'))
        if plan.get('source_asset_commit')!=PIN:raise ValueError('Priority plan requires current pinned source')
        explicit+=plan['select'];outfits+=plan['outfits']
    selected=[parse_selection(s) for s in explicit]
    risk=[]
    if args.risk_json:
        risk=json.loads(args.risk_json.read_text(encoding='utf-8'))
        if not isinstance(risk,list):raise ValueError('Expected source-risk records')
        selected+=sorted({(r['path'],r['state']) for r in risk})
    if not roles and not selected:raise ValueError('Choose --role and/or explicit --select')
    records,unsupported=roster(source,roles,selected,args.max_states)
    targets=set()
    for record in records:
        image,states,_=source.sheet(record['icon'])
        for phase in range(record['phases']):
            arts,_,_=frame_set(image,states[record['state']],phase)
            for art in arts:
                raw=norm(art.tobytes())
                if any(raw[3::4]):targets.add(raw)
    if not records:raise ValueError('No testable source states')
    aliases,stats=global_aliases(source,targets)
    output.mkdir(parents=True)
    counts=Counter();batches=[];payload=[];cases=[];source_inventory=[]
    def flush():
        if not cases:return
        folder=output/f'batch-{len(batches):04d}';folder.mkdir()
        data=struct.pack('<4sI',b'MNQ1',len(cases))+b''.join(payload)
        (folder/'mannequin-input.bin').write_bytes(data)
        manifest={'schema':1,'description':'Pinned exhaustive wardrobe QA, 8 observer octants','cases':cases,
                  'input_sha256':hashlib.sha256(data).hexdigest(),'view_count':len(cases)*8}
        (folder/'mannequin-input.json').write_text(json.dumps(manifest,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
        batches.append({'name':folder.name,'cases':len(cases),'views':len(cases)*8})
        cases.clear();payload.clear()
    def add(record,phase,d,extra,kind,sex):
        case_id=f'{counts["native_cases"]:07d}'
        desc,encoded=make_case(source,case_id,record,d,phase,base(sex),extra,aliases,kind)
        cases.append(desc);payload.append(encoded);counts['native_cases']+=1;counts['observer_views']+=8
        if desc['target']['index']==99:counts['blank_cases']+=1
        else:
            counts['visible_cases']+=1
            exp=desc['target']['expected_sides']
            counts['alpha_ambiguous_cases']+=any(not e['same_alpha'] for e in exp)
            counts['rgba_ambiguous_cases']+=any(e['same_alpha'] and e['exact'] is None for e in exp)
            counts['cross_role_alias_cases']+=bool(desc['target']['cross_role_aliases'])
        source_inventory.append({**record,'phase':phase,'direction':DIRECTIONS[d],'fixture':kind,
                                 'case':desc['id'],'target_visible':desc['target']['index']!=99})
        if len(cases)>=args.batch_size:flush()
    for record in records:
        for phase in range(record['phases']):
            for d in range(4):add(record,phase,d,[],'isolated','m')
    # Optional exact representative outfit combinations: one target per
    # fixture, other known layers use their actual pinned state. Isolated
    # alpha/row comparisons are not asserted for multiple same-role layers.
    if args.outfit:outfits+=json.loads(args.outfit.read_text(encoding='utf-8'))
    for outfit in outfits:
        target_icon,target_state=parse_selection(outfit['target'])
        record=next(r for r in records if r['icon']==target_icon and r['state']==target_state)
        extra=[layer(*parse_selection(v)) for v in outfit['other']]
        for d in range(4):add(record,0,d,extra,'outfit',outfit.get('sex','m'))
    flush()
    plan={'schema':1,'pinned_asset_commit':PIN,'source_scope':sorted(roles),'explicit':explicit,'risk_source_view_pairs':len(risk),'risk_unique_keys':len({r.get('hash') for r in risk}),'max_states':args.max_states,
          'selected_source_states':len(records),'unsupported_states':unsupported,
          'native_diagonal_not_rendered':sum(r['native_dirs']==8 for r in records),'counts':dict(counts),
          'global_alias_scan':dict(stats),'batches':batches}
    (output/'plan.json').write_text(json.dumps(plan,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    with (output/'source-inventory.csv').open('w',encoding='utf-8-sig',newline='') as stream:
        fields=('icon','state','role','sha256','phases','native_dirs','size','phase','direction','fixture','case','target_visible')
        writer=csv.DictWriter(stream,fields);writer.writeheader();writer.writerows(source_inventory)
    with (output/'unsupported-source.csv').open('w',encoding='utf-8-sig',newline='') as stream:
        writer=csv.DictWriter(stream,('icon','state','role','sha256','phases','native_dirs','size','reason'))
        writer.writeheader();writer.writerows(unsupported)
    print(json.dumps({k:v for k,v in plan.items() if k not in ('batches','unsupported_states')},indent=2))

def read_table(path,expected,angles=False):
    result={}
    with path.open(newline='',encoding='utf-8') as f:
        for row in csv.DictReader(f,delimiter='\t'):
            case=row.pop('case')
            key=(case,int(row['elevation']),int(row['octant'])) if angles else case
            if case not in expected or key in result:raise ValueError(f'Duplicate/unknown evidence: {key}')
            result[key]=row
    keys={(c,0,d) for c in expected for d in range(8)} if angles else set(expected)
    if set(result)!=keys:raise ValueError(f'Missing or extra evidence: {path}, {len(keys-set(result))}/{len(set(result)-keys)}')
    return result

def hexval(v):return f'{int(v,16):016x}'
def reason(r):
    n=int(r)
    return REASONS[n] if 0<=n<len(REASONS) else f'UnknownReason:{n}'

def analyze_batch(folder,results):
    manifest=json.loads((folder/'mannequin-input.json').read_text(encoding='utf-8'))
    if file_digest(folder/'mannequin-input.bin')!=manifest['input_sha256']:raise ValueError('Fixture SHA mismatch')
    expected={d['id']:d for d in manifest['cases']}
    raw=read_table(results/'wardrobe.tsv',expected);metrics=read_table(results/'metrics.tsv',expected,True)
    findings=[]
    for case,d in expected.items():
        t=d['target'];p=raw[case];native=DIRECTIONS.index(d['native_direction'])
        issues=[];notes=[];model=int(p['model']);r=reason(p['reason']);row_valid=int(p['row_valid'])
        view=[metrics[case,0,x] for x in range(8)]
        if any(int(v['model'])!=model or int(v['actual_facing'])!=int(p['facing']) for v in view):
            issues.append('observer_changed_model_or_facing')
        if any(int(v['visible'])<=0 for v in view):issues.append('blank_projection')
        if model and any(not int(v['pick']) for v in view):issues.append('native_pick_missing')
        if model and int(p['facing'])!=native:issues.append('native_direction_changed')
        if t['index']==99:
            status='blank_expected' if model else 'blank_base_fallback'
            if model and ROLE_BITS.get(t['role']) and (int(p['roles'])&(1<<ROLE_BITS[t['role']])) and t['kind']=='isolated':
                issues.append('blank_garment_invented')
        elif not model:
            status='fallback'
        else:
            status='model'
            if not ROLE_BITS.get(t['role']) or not int(p['roles'])&(1<<ROLE_BITS[t['role']]):
                notes.append('no_corresponding_model_role')
            if t['role'] in ISOLATED and not row_valid:issues.append('missing_isolated_role_row')
            if row_valid:
                if int(p['native_mismatch']) and t['kind']=='isolated':issues.append('native_atlas_mismatch')
                if int(p['raw_hash'],16)!=int(t['native_hash'],16):issues.append('received_source_hash_mismatch')
                for side,e in enumerate(t['expected_sides']):
                    actual=hexval(p['atlas_'+DIRECTIONS[side]])
                    # Same-role sorting/overlap in compound outfits can
                    # legitimately change a row. Isolated cases are strict.
                    if t['kind']=='outfit':continue
                    if e['exact'] is not None and actual==e['exact']:pass
                    elif e['exact'] is None and actual==e['common']:notes.append(f'{DIRECTIONS[side]}:common_subset')
                    elif e.get('approved_neutral')==actual:
                        notes.append(f'{DIRECTIONS[side]}:approved_neutral_colour')
                        if not (int(p.get('approx_color_'+DIRECTIONS[side],0)) & (1<<ROLE_BITS[t['role']])):
                            issues.append(f'{DIRECTIONS[side]}:unmarked_approximate_colour')
                    elif side!=native and actual==f'{EMPTY_HASH:016x}':
                        # A known blank matched above. Omitting an unproved
                        # alternate is conservative; losing exact nonblank
                        # source art from an isolated valid row is not.
                        if e['exact'] is None:
                            notes.append(f'{DIRECTIONS[side]}:safe_omission')
                        else:
                            issues.append(f'{DIRECTIONS[side]}:exact_alternate_missing')
                    else:
                        issue=f'{DIRECTIONS[side]}:unproven_alternate_or_side_texture'
                        issues.append(issue)
                        borrowed=int(p.get('borrowed_garment_'+DIRECTIONS[side],0))
                        if borrowed & (1<<ROLE_BITS[t['role']]):
                            notes.append(f'{DIRECTIONS[side]}:acknowledged_legacy_borrow')
                    for col,opaque in e['eye_opaque'].items():
                        if opaque and t['role'] in ('Headwear','Hair','Control') and int(p[col],16)>>24:
                            issues.append(f'{col}:eye_under_opaque_cover')
                if int(p.get('backing_mismatch',0)):issues.append('native_skin_backing_mismatch')
            else:notes.append('no_isolated_role_row_for_exact_rgba')
            if t['kind']=='isolated' and t['role'] in ISOLATED and int(p['faces'])==0:
                notes.append('no_profile_geometry_or_flat_role')
        if model and int(p.get('eye_other',0)):issues.append('noncanonical_eye_atlas')
        if model and t['role']!='Eyes':
            absent_cols={1:('eye_sl','eye_sr','eye_el','eye_wr'),2:('eye_sr','eye_wr'),3:('eye_sl','eye_el')}.get(native,())
            if any(int(p[col],16)>>24 for col in absent_cols):issues.append('unobserved_native_eye_invented')
        uncertain_alpha=any(not s['same_alpha'] for s in t['expected_sides'])
        uncertain_rgb=any(s['same_alpha'] and s['exact'] is None for s in t['expected_sides'])
        findings.append({'case':case,'icon':t['icon'],'state':t['state'],'phase':t['phase'],'direction':d['native_direction'],
                         'role':t['role'],'fixture':t['kind'],'model':model,'status':status,'reason':r,
                         'alpha_ambiguity':int(uncertain_alpha),'rgb_only_ambiguity':int(uncertain_rgb),
                         'max_replay_missing_alpha_pct':max((v.get('replay_missing_alpha_pct',0) for v in t['expected_sides']),default=0),
                         'max_replay_extra_alpha_pixels':max((v.get('replay_extra_alpha_pixels',0) for v in t['expected_sides']),default=0),
                         'borrowed_sides':';'.join(d for d in DIRECTIONS if int(p.get('borrowed_garment_'+d,0))&(1<<ROLE_BITS.get(t['role'],0))),
                         'alias_count':len(t['alias_roster']),'cross_role_alias_count':len(t['cross_role_aliases']),
                         'geometry_hash':p['geometry_hash'],'faces':p['faces'],'raw_hash':t['native_hash'],
                         'backing_pixels':p.get('backing_pixels','0'),'backing_mismatch':p.get('backing_mismatch','0'),
                         'issues':';'.join(sorted(set(issues))),'notes':';'.join(sorted(set(notes))),
                         'sheet':str((results/(case+'.bmp')).name) if (results/(case+'.bmp')).is_file() else ''})
    return findings

def compare_findings(before,after):
    prior={r['case']:r for r in before};rows=[];counts=Counter()
    for final in after:
        old=prior.get(final['case'])
        if old is None:continue
        old_issues=set(filter(None,old['issues'].split(';')))
        final_issues=set(filter(None,final['issues'].split(';')))
        row={'case':final['case'],'icon':final['icon'],'state':final['state'],'phase':final['phase'],
             'direction':final['direction'],'role':final['role'],
             'before_model':old['model'],'after_model':final['model'],
             'before_reason':old['reason'],'after_reason':final['reason'],
             'before_issues':old['issues'],'after_issues':final['issues'],
             'cleared_issues':';'.join(sorted(old_issues-final_issues)),
             'new_issues':';'.join(sorted(final_issues-old_issues))}
        rows.append(row);counts['matched_cases']+=1
        counts['gained_model_cases']+=not old['model'] and bool(final['model'])
        counts['lost_model_cases']+=bool(old['model']) and not final['model']
        counts['cleared_issue_cases']+=bool(old_issues) and not final_issues
        counts['new_issue_cases']+=bool(final_issues-old_issues)
    return rows,counts

def audit_exit_status(strict, issue_count, unrun):
    return int(bool(strict and (issue_count or unrun)))


def audit(args):
    plan=json.loads((args.plan/'plan.json').read_text(encoding='utf-8'));findings=[];unrun=[];before=[]
    for batch in plan['batches']:
        folder=args.plan/batch['name'];result=args.results/batch['name']
        if not (result/'wardrobe.tsv').is_file() or not (result/'metrics.tsv').is_file():
            unrun.append(batch);continue
        findings+=analyze_batch(folder,result)
        if args.baseline_results:
            old=args.baseline_results/batch['name']
            if (old/'wardrobe.tsv').is_file() and (old/'metrics.tsv').is_file():
                before+=analyze_batch(folder,old)
    geometry=defaultdict(set)
    for r in findings:
        if r['model'] and r['fixture']=='isolated' and r['geometry_hash'] not in ('0','0000000000000000'):
            geometry[r['icon'],r['state'],r['phase']].add(r['geometry_hash'])
    for r in findings:
        if len(geometry[r['icon'],r['state'],r['phase']])>1:
            r['notes']=';'.join(filter(None,(r['notes'],'review_direction_geometry_variation')))
    counts=Counter(r['status'] for r in findings)
    failures=[r for r in findings if r['issues'] or r['status'] not in ('model','blank_expected') or r['notes']]
    counts.update({'rendered_native_cases':len(findings),'rendered_observer_views':8*len(findings),
                   'automated_issue_cases':sum(bool(r['issues']) for r in findings),'review_candidates':len(failures),
                   'unrun_native_cases':sum(b['cases'] for b in unrun),'unrun_observer_views':sum(b['views'] for b in unrun)})
    args.output.mkdir(parents=True,exist_ok=False)
    fields=('case','icon','state','phase','direction','role','fixture','model','status','reason','alpha_ambiguity',
            'rgb_only_ambiguity','max_replay_missing_alpha_pct','max_replay_extra_alpha_pixels','borrowed_sides','alias_count','cross_role_alias_count','geometry_hash','faces','raw_hash','backing_pixels','backing_mismatch','issues','notes','sheet')
    for name,rows in [('all-cases.csv',findings),('review-backlog.csv',failures)]:
        with (args.output/name).open('w',encoding='utf-8-sig',newline='') as stream:
            writer=csv.DictWriter(stream,fields);writer.writeheader()
            writer.writerows(sorted(rows,key=lambda r:(not bool(r['issues']),-r['alpha_ambiguity'],-r['max_replay_missing_alpha_pct'],-r['max_replay_extra_alpha_pixels'],-r['rgb_only_ambiguity'],r['icon'],r['state'],r['phase'],r['direction'])))
    mode_path=args.results/'mode.json'
    mode=json.loads(mode_path.read_text(encoding='utf-8')) if mode_path.is_file() else {'mode':'unknown'}
    report={'counts':dict(counts),'plan_counts':plan['counts'],'unrun_batches':unrun,'mode':mode,
            'fallback_reasons':dict(Counter(r['reason'] for r in findings if r['status']=='fallback')),
            'source_asset_commit':plan['pinned_asset_commit']}
    if args.baseline_results:
        comparison,delta=compare_findings(before,findings)
        report['comparison']=dict(delta)
        oldmode=args.baseline_results/'mode.json'
        report['baseline_mode']=json.loads(oldmode.read_text(encoding='utf-8')) if oldmode.is_file() else {'mode':'unknown'}
        fields=('case','icon','state','phase','direction','role','before_model','after_model','before_reason','after_reason',
                'before_issues','after_issues','cleared_issues','new_issues')
        with (args.output/'before-after.csv').open('w',encoding='utf-8-sig',newline='') as stream:
            writer=csv.DictWriter(stream,fields);writer.writeheader();writer.writerows(comparison)
    (args.output/'report.json').write_text(json.dumps(report,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    print(json.dumps(report,indent=2,ensure_ascii=False))
    return audit_exit_status(args.strict, counts['automated_issue_cases'], unrun)

def run(args):
    plan=json.loads((args.plan/'plan.json').read_text(encoding='utf-8'))
    settings={'mode':'cpu_geometry_proxy' if args.fast else 'offscreen_d3d9','save_all':args.save,'mannequin_only':args.mannequin_only}
    if args.results.exists():
        if not args.resume:raise FileExistsError(args.results)
        if json.loads((args.results/'mode.json').read_text())!=settings:
            raise ValueError('Cannot resume with different audit mode')
    else:
        args.results.mkdir(parents=True)
        (args.results/'mode.json').write_text(json.dumps(settings)+'\n')
    batches=[]
    for b in plan['batches']:
        previous=args.results/b['name']
        if previous.exists():
            if not args.resume:raise FileExistsError(previous)
            analyze_batch(args.plan/b['name'],previous) # validate complete evidence before skipping
        else:batches.append(b)
    if args.max_batches:batches=batches[:args.max_batches]
    env=os.environ.copy()
    for key in list(env):
        if key.startswith(('PRIMERA_MANNEQUIN_','PRIMERA_GAGS_','PRIMERA_EYE_QA_','PRIMERA_WARDROBE_','PRIMERA_CHARACTER_CAPTURE','PRIMERA_PORTABLE_QA','PRIMERA_FACING_QA','PRIMERA_BENCH_CHARACTERS')):
            env.pop(key)
    env['PRIMERA_TEST_CHARACTER_DEVICE']='1'
    if args.mannequin_only:env['PRIMERA_MANNEQUIN_ONLY']='1'
    if args.fast:env['PRIMERA_WARDROBE_FAST']='1'
    if args.save:env['PRIMERA_WARDROBE_SAVE']='1'
    for b in batches:
        folder=(args.plan/b['name']).resolve();result=(args.results/b['name']).resolve();result.mkdir()
        env['PRIMERA_MANNEQUIN_INPUT']=str(folder/'mannequin-input.bin')
        env['PRIMERA_MANNEQUIN_OUTPUT']=str(result)
        with (result/'native.log').open('wb') as log:
            subprocess.run([str(args.harness.resolve())],env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
        print('completed',b['name'],b['cases'],b['views'],flush=True)

def main():
    p=argparse.ArgumentParser(description=__doc__);s=p.add_subparsers(dest='command',required=True)
    a=s.add_parser('prepare');a.add_argument('assets',type=Path);a.add_argument('repo',type=Path);a.add_argument('output',type=Path)
    a.add_argument('--role',choices=ROLES,action='append',default=[]);a.add_argument('--select',action='append',default=[])
    a.add_argument('--batch-size',type=int,default=64);a.add_argument('--max-states',type=int,default=0)
    a.add_argument('--outfit',type=Path);a.add_argument('--priority-plan',type=Path);a.add_argument('--risk-json',type=Path,help='Optional external source-risk shortlist: path/state/current/target/hash; all phases/cardinals of each selected state are still tested')
    a=s.add_parser('run');a.add_argument('plan',type=Path);a.add_argument('harness',type=Path);a.add_argument('results',type=Path)
    a.add_argument('--max-batches',type=int,default=0);a.add_argument('--fast',action='store_true');a.add_argument('--save',action='store_true');a.add_argument('--resume',action='store_true');a.add_argument('--mannequin-only',action='store_true',help='Diagnostic isolation when default legacy suite is blocked; never sufficient for release')
    a=s.add_parser('audit');a.add_argument('plan',type=Path);a.add_argument('results',type=Path);a.add_argument('output',type=Path);a.add_argument('--strict',action='store_true');a.add_argument('--baseline-results',type=Path)
    args=p.parse_args()
    if args.command=='prepare':
        if not 1<=args.batch_size<=128 or args.max_states<0:raise ValueError('Batch size 1..128; nonnegative state limit')
        prepare(args);return 0
    if args.command=='run':
        run(args);return 0
    return audit(args)
if __name__=='__main__':raise SystemExit(main())
