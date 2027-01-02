# SPDX-License-Identifier: AGPL-3.0-only
"""Pinned player-colour GAGS fixtures; no BYOND process or game/server interaction.

prepare ASSETS OUT [--pinned-repo GIT]: writes fresh, identical-source CPU and
MNQ1 offscreen fixtures. First use: python compile_clothing_presets.py --assets-root ASSETS.
cpu MOD_CATALOG FIXTURES REPORT.json [--cxx g++|cl] [--require-pilot]: builds the actual C++
matcher against MOD_CATALOG/character_presets.h + generated header and compares
every output byte to independent DMI/JSON composition. Requires Pillow for prepare.
gpu FIXTURES RENDER_DIR REPORT.json [--matcher CPU.json]: reads genuine offscreen metrics.tsv and
gags.tsv; does not launch a renderer. compare OLD.json NEW.json OUT.json:
losses and gains by identical source receipt (never equal net counts alone).
Use separate, empty output paths for old and new runs. Generated game art and
native binaries remain local; the committed files contain no upstream pixels.
"""
import argparse
import csv
from collections import Counter, defaultdict
import hashlib
import json
import random
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

DIRECTIONS = 'snew'  # DMI cardinal cells, not compass clockwise order.
PIN = '756b2da5568a2cc42aa68a8c1c3b505f83e68a93'
FAMILIES = {
    # key : (source sheet, JSON, state, expected semantic role, custom dye slot,
    #         other deliberately distinct test colours). Not a whitelist in production.
    'jumpsuit': ('under/color.dmi', 'jumpsuit_worn', 'jumpsuit', 'Uniform', 0, ['#ffffff']),
    'sneakers': ('feet.dmi', 'sneakers', 'sneakers', 'Shoes', 0, ['#ffffff','#8137a2']),
    'jeans': ('under/shorts_pants_shirts.dmi','jeans_worn','jeans','Uniform',2,
              ['#787878','#723e0e','#ffffff']),
    'labcoat': ('suits/labcoat.dmi','labcoat','labcoat_job','Outer',0,
                ['#ffffff','#2c83ac','#aacf28','#8146d9']),
}
ROLES = {'Uniform': 30, 'Shoes': 60, 'Outer': 70}
SHA = lambda b: hashlib.sha256(b).hexdigest()


def variants(key, defaults, dye_slot):
    def at(i, c, base=defaults):
        v=list(base);v[i]=c;return v
    a=at(dye_slot,'#b3b3b3')
    out=[('grey',a),('near',at(dye_slot,'#b3b3b4')),('blue',at(dye_slot,'#65b8e5')),('grey-return',a)]
    # Also perturb each remaining independent channel, not just the base dye.
    for slot in range(len(a)):
        if slot!=dye_slot and not (key=='labcoat' and slot==3):
            out.append(('slot'+str(slot+1),at(slot,'#e93b7d',a)))
    if key=='labcoat':
        first=at(3,'#226699',a);second=at(3,'#d94428',a)
        out.extend([('back-a',first),('back-b',second),('back-a-return',first)])
    return out


def write_json(path,value):
    with path.open('x',encoding='utf-8') as f:
        json.dump(value,f,ensure_ascii=False,indent=2);f.write('\n')


def prepare(assets,out,git,extra=0,seed=44363):
    if not 0<=extra<=32:raise ValueError("extra palettes per family must be 0..32")
    rng=random.Random(seed)
    from PIL import Image
    from asset_utils import fingerprint
    from prepare_gags_qa import Sources, norm
    from prepare_mannequin_qa import base, layer_order, WHITE
    from prepare_assistant_stage_qa import fitted_frames
    src=Sources(assets,git or assets)
    def fp(raw):return fingerprint(Image.frombytes('RGBA',(32,32),raw))
    def body(sex,side):
        rows=[]
        for rec in base(sex):
            image,_=src.tile(rec[0],rec[1],side)
            raw=norm(image.tobytes())
            if image.size!=(32,32):raise ValueError('non-32px human part')
            if any(raw[3::4]):rows.append((layer_order(rec),raw,rec[2],False))
        return rows
    bodies={(s,d):body(s,d) for s in 'mf' for d in range(4)}
    manifest={'schema':1,'pin':PIN,'cases':{},'labcoat_slot4_changed_pixels':{},'recipe_sources':{}}
    mannequin=bytearray();portable=bytearray()
    for key,(sheet,config,state,role,dye_slot,defaults) in FAMILIES.items():
        icon='icons/mob/clothing/'+sheet;palettes=variants(key,defaults,dye_slot)
        # Optional fuzzer: synthesizes palette values *after* compiling the
        # production library, with a reported reproducible seed.
        for j in range(extra):
            palettes.append(('rnd'+str(j),['#%06x'%rng.randrange(1<<24) for _ in defaults]))
        source={}
        for label,cols in palettes:
            frames,info=src.compose(icon,config,state,''.join(cols))
            source[label]=frames
            manifest['recipe_sources'][key]={k:info[k] for k in
                ('icon','state','config','config_sha256','source_dmi_sha256','source_layers')}
        for sex in 'mf':
            # Only an under/uniform opting into female_full uses a pixel mask:
            # pants.dm sets NO_FEMALE_UNIFORM; shoes and coats are not uniforms.
            # Both real male and female native body stacks are still sent to MNQ1.
            fitted=(key=='jumpsuit' and sex=='f')
            matrix={lab:(fitted_frames(src,v,state)[0] if fitted else v) for lab,v in source.items()}
            if matrix['grey']!=matrix['grey-return']:raise ValueError('source A/B/A cycle drift')
            if key=='labcoat':
                a,b=matrix['back-a'],matrix['back-b']
                differences=[sum(x[i:i+4]!=y[i:i+4] for i in range(0,4096,4)) for x,y in zip(a,b)]
                if differences!=[0,24,0,0]:raise ValueError(f'unexpected pinned rear slot footprint {differences}')
                manifest['labcoat_slot4_changed_pixels'][sex]=dict(zip(DIRECTIONS,differences))
            for lab,cols in palettes:
                frames=matrix[lab];hashes=[f'{fp(raw):016x}' for raw in frames]
                # Last inspect actor A's back, then actor B's identical front, in
                # the same process. Any hidden-channel cache transfer is forbidden.
                sides=(0,2,3,1) if lab.startswith('back-') else range(4)
                for d in sides:
                    layers=sorted(bodies[(sex,d)]+[(ROLES[role],frames[d],WHITE,True)],key=lambda x:x[0])
                    idx=next(i for i,x in enumerate(layers) if x[3])
                    name=f'gags-{role.lower()}-mat-{key}-{sex}-{lab}-l{idx:02d}-{DIRECTIONS[d]}'
                    if name in manifest['cases']:raise ValueError('duplicate fixture key')
                    tag=name.encode('ascii')
                    # A free palette channel with no exposed pigment cannot
                    # be taken from a previous actor. Jeans' buckle vanishes
                    # looking north; labcoat's sash vanishes facing north.
                    forbidden=(2 if d!=1 else 13) if key=='labcoat' else (13 if key=='jeans' and d==1 else 0)
                    for alternative in matrix.values():
                        if alternative[d]==frames[d]:
                            forbidden|=sum((alternative[i]!=frames[i])<<i for i in range(4))
                    manifest['cases'][name]={'family':key,'fit':sex,'mask':'female_full' if fitted else None,
                        'variant':lab,'palette':''.join(cols),'direction':d,'forbidden_sides':forbidden,
                        'expected_role':role,'hashes':hashes}
                    portable.extend(struct.pack('<BBB',len(tag),d,forbidden)+tag+b''.join(frames))
                    # Not required-model: the same inputs measure old and new,
                    # and safe fallback on insufficient evidence is a valid outcome.
                    mannequin.extend(struct.pack('<HBBBB',len(tag),d,1,0,len(layers))+tag)
                    for _,raw,tint,_ in layers:
                        mannequin.extend(struct.pack('<HHIQ',32,32,tint,fp(raw))+raw)
    count=len(manifest['cases'])
    cpu=struct.pack('<4sH',b'GPM1',count)+portable
    gpu=struct.pack('<4sI',b'MNQ1',count)+mannequin
    manifest.update(count=count,source_sha256=SHA(cpu),mannequin_sha256=SHA(gpu),extra_palettes_per_family=extra,seed=seed)
    out.mkdir(parents=True,exist_ok=False)
    (out/'matrix.gpm').write_bytes(cpu);(out/'mannequin-input.bin').write_bytes(gpu)
    write_json(out/'matrix.json',manifest)
    print(f'{count} source receipts, 4 independent reference views each; no renderer run')


def read_manifest(folder):
    with (folder/'matrix.json').open(encoding='utf-8') as f:m=json.load(f)
    if m.get('schema')!=1 or m.get('pin')!=PIN or len(m['cases'])!=m['count']:raise ValueError('invalid manifest')
    return m


def parse_rows(rows,key,expected):
    table={}
    for row in rows:
        name=key(row)
        if name in table or name not in expected:raise ValueError(f'duplicate or foreign row: {name}')
        table[name]=row
    if set(table)!=set(expected):raise ValueError(f'missing {len(set(expected)-set(table))} receipts')
    return table


def finish(suite,m,cases,issues,output,**extra):
    breakdown={}
    for key in sorted({source['family'] for source in m['cases'].values()}):
        family={n:r for n,r in cases.items() if m['cases'][n]['family']==key}
        breakdown[key]={'accepted':sum(r['accepted'] for r in family.values()),'total':len(family)}
    obj={'suite':suite,'source_sha256':m['source_sha256'],'mannequin_sha256':m['mannequin_sha256'],
         'counts':breakdown,'defects':issues,'cases':cases,**extra}
    write_json(output,obj)
    print(suite,breakdown,'defects',len(issues))
    if issues:raise ValueError('see defects in '+str(output))


def pilot_contract(source,rec):
    # Separate the safety oracle from the regression floor. Baselines can run
    # the identical sources without claiming they already implement the pilot.
    # A fallback becoming legitimately modelled is NOT counted as a defect.
    key,sex,d,v=(source[k] for k in ('family','fit','direction','variant'))
    if v.startswith('rnd'):return None  # assertions below cover this fixed corpus only
    must=(key=='sneakers' or (key=='jumpsuit' and (sex=='m' or v in ('grey','grey-return'))) or
          (key=='jeans' and d==0))
    if must and not rec['accepted']:return 'lost independently verified full material'
    if key=='labcoat' and d!=1 and (not rec['recipe'] or not (rec['material_sides']&(1<<d))):
        return 'lost verified visible labcoat projection'
    return None


def reviewed_cut_migrations(path,manifest):
    """An explicit, source-pinned QA migration, never a production override."""
    if path is None:return {}
    from gags_qa import CUTS
    reviewed=json.loads(path.read_text(encoding='utf-8'))
    if reviewed.get('schema')!=1 or reviewed.get('source_sha256')!=manifest['source_sha256']:
        raise ValueError('cut review has a different immutable source receipt')
    rows=reviewed.get('cases',{})
    if not rows or not set(rows)<=set(manifest['cases']):raise ValueError('unknown cut review ID')
    for n,r in rows.items():
        case=manifest['cases'][n]
        if (case.get('expected_cut')!=r['from_cut'] or case['expected_role']!=r['role'] or
                r['from_cut']==r['to_cut'] or r['to_cut'] not in CUTS or not r.get('reason')):
            raise ValueError(f'unapproved/inconsistent cut review {n}')
    return rows


def reviewed_cuts(source,n,migrations,cuts):
    old=cuts.index(source['expected_cut'])
    return {old,cuts.index(migrations[n]['to_cut'])} if n in migrations else {old}


def cpu(catalog,fixtures,output,cxx,require_pilot=False,cut_review=None):
    from gags_qa import CUTS,ROLE_BITS
    m=read_manifest(fixtures);migrations=reviewed_cut_migrations(cut_review,m);data=fixtures/'matrix.gpm'
    if SHA(data.read_bytes())!=m['source_sha256']:raise ValueError('CPU corpus identity mismatch')
    if not (catalog/'clothing_presets.generated.h').is_file():raise ValueError('generate the real clothing catalog first')
    cc=shutil.which(cxx)
    if not cc:raise ValueError(f'compiler unavailable: {cxx}')
    probe=Path(__file__).resolve().with_name('check_gags_material_matrix.cpp')
    with tempfile.TemporaryDirectory() as tmp:
        td=Path(tmp);msvc=Path(cc).stem.lower()=='cl';exe=td/('probe.exe' if msvc else 'probe')
        args=([cc,'/nologo','/EHsc','/std:c++17','/O2','/I'+str(catalog.resolve()),str(probe),'/Fe:'+str(exe)]
              if msvc else [cc,'-std=c++17','-O2','-I',str(catalog.resolve()),str(probe),'-o',str(exe)])
        subprocess.run(args,cwd=td,check=True)
        proc=subprocess.run([str(exe),str(data.resolve())],capture_output=True,text=True)
    if proc.returncode not in (0,1):raise ValueError(proc.stderr)
    all_rows=parse_rows(csv.DictReader(proc.stdout.splitlines(),delimiter='\t'),lambda r:(r['id'],r['mode']),
                        {(n,mode) for n in m['cases'] for mode in ('auto','hint')})
    cases={};issues=[];cycles={}
    for n,source in m['cases'].items():
        for mode in ('auto','hint'):
            row=all_rows[n,mode]
            if int(row['wrong_rgba']) or int(row['forbidden']):issues.append([n,mode,'wrong RGBA or guessed hidden alternate'])
            if not int(row['accepted']) and int(row['alternates']):issues.append([n,mode,'unproved alternate'])
            # Unlabelled hypotheses are not useful for the renderer: explicitly track auto vs native-side hint.
            rec={k:int(row[k]) for k in ('accepted','status','role','cut','group','alternates','recipe','material_sides','bounded_extra','p0','p1','p2','p3')}
            if source.get('negative_full_control') and rec['accepted']:
                issues.append([n,mode,'unknown fractional source palette asserted a full orbit'])
            if source.get('negative_preset') and rec['recipe'] and rec['accepted']:
                issues.append([n,mode,'explicit deferred overlay got a new full symbolic preset'])
            if source.get('expected_cut') and (rec['accepted'] or rec['recipe']):
                if rec['cut'] not in reviewed_cuts(source,n,migrations,CUTS) or rec['role']!=ROLE_BITS[source['expected_role']]:
                    issues.append([n,mode,'wrong reviewed recipe role or cut'])
            # The old finite authored female fit can preserve a separately
            # marked opacity envelope. New symbolic recipes must never take
            # that exemption; a source-alias witness is independently exact.
            if rec['recipe'] and source.get('source_alias_sides',0)&(rec['material_sides']|rec['alternates']):
                issues.append([n,mode,'new symbolic route guessed an aliased hidden side'])
            cycle=(source['family'],source.get('stage','uniform'),source['fit'],source['direction'],source['palette'],mode)
            if cycles.setdefault(cycle,rec)!=rec:issues.append([n,mode,'different match after palette/actor cycle'])
            if mode=='auto':
                cases[n]=rec
                if require_pilot:
                    problem=pilot_contract(source,rec)
                    if problem:issues.append([n,mode,problem])
    if proc.returncode and not issues:issues.append(['probe',proc.stderr.strip()])
    finish('cpu-matcher',m,cases,issues,output,
           notes='Admission is a garment matcher result, NOT a 3D body, GPU atlas or a game.',
           build_sources={p:SHA((catalog/p).read_bytes()) for p in ('character_presets.h','character_gags_material.h',
                         'character_preset_types.h','clothing_presets.generated.h') if (catalog/p).is_file()},
           status_counts=dict(Counter(str(r['status']) for r in cases.values())),
           recognized_by_family={key:sum(bool(rec['recipe']) for n,rec in cases.items() if m['cases'][n]['family']==key) for key in sorted({source['family'] for source in m['cases'].values()})},
           bounded_extra_sides=sum(int(row['bounded_extra']).bit_count() for row in cases.values()),
           hint_accepted=sum(int(all_rows[n,'hint']['accepted']) for n in m['cases']))


def gpu(fixtures,render,output,matcher=None,require_pilot=False,cut_review=None):
    from gags_qa import evidence,CUTS
    from mannequin_qa import ROLE_BITS
    m=read_manifest(fixtures);migrations=reviewed_cut_migrations(cut_review,m)
    ref=None if matcher is None else json.loads(matcher.read_text(encoding='utf-8'))
    if ref is not None and (ref['suite']!='cpu-matcher' or ref['source_sha256']!=m['source_sha256'] or
            set(ref['cases'])!=set(m['cases']) or ref['defects']):
        raise ValueError('mismatched or failing CPU reference')
    if SHA((fixtures/'mannequin-input.bin').read_bytes())!=m['mannequin_sha256']:
        raise ValueError('MNQ1 identity mismatch')
    proof=evidence(render,m['cases']);issues=[];cases={};cycles={};shapes=defaultdict(set)
    with (render/'metrics.tsv').open(encoding='utf-8',newline='') as f:
        views=parse_rows(csv.DictReader(f,delimiter='\t'),lambda r:(r['case'],int(r['elevation']),int(r['octant'])),
                         {(n,0,a) for n in m['cases'] for a in range(8)})
    # Metrics alone cannot prove framebuffer readback; GAGS cases take the real
    # captureCharacterTarget (non-wardrobe) path and atlas LockRect in the native harness.
    for n,source in m['cases'].items():
        r=proof[n];d=source['direction'];model=r['model'];role=ROLE_BITS[source['expected_role']]
        visible=[views[n,0,a] for a in range(8)];material=bool(r['preset_roles']&(1<<role))
        expected=[int(v,16) for v in source['hashes']]
        if r['native']!=d or r['raw_hash']!=expected[d]:issues.append([n,'wrong received source'])
        if any(int(v['model'])!=model or int(v['native'])!=d for v in visible):issues.append([n,'camera/body mismatch'])
        if model and any(int(v['actual_facing'])!=d or not int(v['pick']) or not int(v['visible']) for v in visible):
            issues.append([n,'loss of facing, visible pixels or pick'])
        for i,side in enumerate(DIRECTIONS):
            p=r['proof_'+side]
            # The pre-existing, bounded female fit can add only opaque
            # pixels on an unseen side. Permit this only if the matching
            # C++ build independently verified every RGBA byte and the
            # D3D proof is exactly the independently observed CPU result.
            bounded=(ref is not None and (ref['cases'][n]['bounded_extra']&(1<<i)) and
                     ref['cases'][n]['p'+str(i)]==p)
            if p and p!=expected[i] and not bounded:issues.append([n,'wrong proof '+side])
            if p and (source['forbidden_sides']>>i)&1:issues.append([n,'revealed hidden channel '+side])
            if material and p and r['atlas_'+side]!=p:issues.append([n,'GPU atlas differs from exact source '+side])
        if material:
            if source.get('negative_full_control'):issues.append([n,'fractional control got a full GPU material'])
            if source.get('negative_preset') and ref is not None and ref['cases'][n]['recipe']:
                issues.append([n,'explicit deferred overlay got a new full GPU preset'])
            if source.get('expected_cut') and (r['match_role']!=role or r['match_cut'] not in reviewed_cuts(source,n,migrations,CUTS) or
                                              r['cut']!=r['match_cut']):
                issues.append([n,'wrong reviewed GPU recipe role or cut'])
            if not model or not r['faces'] or not r['geometry_hash'] or r['native_mismatch']:
                issues.append([n,'preset mesh/native material not preserved'])
            shapes[source['family'],source.get('stage','uniform'),source['fit'],d,r['cut'] if n in migrations else -1].add((r['cut'],r['geometry_hash'],r['faces']))
        rec={'accepted':model,'material':int(material),'geometry':r['geometry_hash'],'faces':r['faces'],
             'reason':int(visible[0]['reason']),'cut':r['cut'],'native_mismatch':r['native_mismatch'] if material else None,
             'proof_sides':sum(bool(r['proof_'+s])<<i for i,s in enumerate(DIRECTIONS))}
        cyc=(source['family'],source.get('stage','uniform'),source['fit'],source['palette'],d)
        if cycles.setdefault(cyc,rec)!=rec:issues.append([n,'actor/colour return changed result'])
        if require_pilot and source['family']!='labcoat':
            need=pilot_contract(source,{'accepted':int(bool(model) and material),'recipe':0,'material_sides':0})
            if need:issues.append([n,'lost D3D body or material on a previously proved pilot input'])
        cases[n]=rec
    for k,values in shapes.items():
        if len(values)>1:issues.append([list(k),'preset geometry changed across dye-only inputs'])
    finish('d3d9-offscreen-body',m,cases,issues,output,
           notes='Model admissions are native offscreen mannequins, not live BYOND; identical geometry hashes do not prove a buffer allocation hit.',
           material_counts=dict(Counter(m['cases'][k]['family'] for k,v in cases.items() if v['material'])))


def compare(before,after,out):
    a=json.loads(before.read_text(encoding='utf-8'));b=json.loads(after.read_text(encoding='utf-8'))
    if (a['suite'],a['source_sha256'],a['mannequin_sha256'],set(a['cases']))!=(b['suite'],b['source_sha256'],b['mannequin_sha256'],set(b['cases'])):
        raise ValueError('cannot compare different receipts, sources or measurement layers')
    gained=sorted(k for k in a['cases'] if not a['cases'][k]['accepted'] and b['cases'][k]['accepted'])
    lost=sorted(k for k in a['cases'] if a['cases'][k]['accepted'] and not b['cases'][k]['accepted'])
    material={'both_admitted_cut_changes':[k for k in sorted(a['cases']) if
               a['cases'][k]['accepted'] and b['cases'][k]['accepted'] and a['cases'][k].get('cut')!=b['cases'][k].get('cut')]}
    if a['suite']=='d3d9-offscreen-body':
        material.update({'new_preset_material':sorted(k for k in a['cases'] if not a['cases'][k]['material'] and b['cases'][k]['material']),
                  'lost_preset_material':sorted(k for k in a['cases'] if a['cases'][k]['material'] and not b['cases'][k]['material']),
                  'changed_previous_geometry':[k for k in sorted(a['cases']) if a['cases'][k]['accepted'] and b['cases'][k]['accepted'] and a['cases'][k].get('geometry')!=b['cases'][k].get('geometry')]})
    write_json(out,{'suite':a['suite'],'identical_ids':len(a['cases']),'gained':gained,'lost':lost,**material,
                    'old':a['counts'],'new':b['counts'],'old_defects':a['defects'],'new_defects':b['defects']})
    print(f'{a["suite"]}: {len(gained)} gains, {len(lost)} losses, {len(a["cases"])} exact shared IDs')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);cmd=p.add_subparsers(dest='cmd',required=True)
    prep=cmd.add_parser('prepare');prep.add_argument('assets',type=Path);prep.add_argument('out',type=Path);prep.add_argument('--pinned-repo',type=Path);prep.add_argument('--extra-palettes',type=int,default=0);prep.add_argument('--seed',type=int,default=44363)
    cp=cmd.add_parser('cpu');cp.add_argument('catalog',type=Path);cp.add_argument('fixtures',type=Path);cp.add_argument('report',type=Path);cp.add_argument('--cxx',default='g++');cp.add_argument('--require-pilot',action='store_true');cp.add_argument('--cut-review',type=Path)
    gp=cmd.add_parser('gpu');gp.add_argument('fixtures',type=Path);gp.add_argument('render',type=Path);gp.add_argument('report',type=Path);gp.add_argument('--matcher',type=Path);gp.add_argument('--require-pilot',action='store_true');gp.add_argument('--cut-review',type=Path)
    co=cmd.add_parser('compare');co.add_argument('before',type=Path);co.add_argument('after',type=Path);co.add_argument('out',type=Path)
    a=p.parse_args()
    if a.cmd=='prepare':prepare(a.assets,a.out,a.pinned_repo,a.extra_palettes,a.seed)
    elif a.cmd=='cpu':cpu(a.catalog,a.fixtures,a.report,a.cxx,a.require_pilot,a.cut_review)
    elif a.cmd=='gpu':gpu(a.fixtures,a.render,a.report,a.matcher,a.require_pilot,a.cut_review)
    else:compare(a.before,a.after,a.out)
