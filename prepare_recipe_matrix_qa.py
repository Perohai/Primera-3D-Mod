# SPDX-License-Identifier: AGPL-3.0-only
"""Schema-driven, pinned GAGS recipe matrix. No BYOND, game, server or production tables.

The manifest describes reviewed DM declarations and intended role/cut, not
an allowlist used by the renderer. Material bytes come independently from
pinned JSON/DMI, authored palette inheritance and simple binary female masks.
Every explicit hidden-slot witness is recorded even when no alternate is
authorized. An optional future recipe can be added as a plan row; no new
fixture-specific Python is required.
"""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re
import struct
from PIL import Image

from asset_utils import fingerprint
from gags_material_matrix import write_json,PIN
from prepare_gags_qa import Sources,norm,git_bytes,palette
from prepare_fit_palette_qa import fit
from prepare_mannequin_qa import base,layer_order,WHITE,DIRECTIONS

ASSIGN=re.compile(r'^\s*(?:var/)?(icon_file|json_config|parent_type|greyscale_config_worn|greyscale_colors|post_init_icon_state|icon_state|female_sprite_flags)\s*=\s*(.+?)\s*$')
TYPE=re.compile(r'^(/[\w/]+)\s*$')
CONFIG_FILE='code/datums/greyscale/config_types/greyscale_configs/greyscale_clothes.dm'
COLORS='code/__DEFINES/colors.dm'
ROLES={'Uniform':30,'Outer':70,'Shoes':60,'Gloves':50}
def fingerprint32(raw):
    return fingerprint(Image.frombytes('RGBA',(32,32),raw))
def declarations(src,files):
    d=defaultdict(dict)
    for f in files:
        p=git_bytes(src.repo,f).decode('utf-8-sig')
        k=None
        for line in p.splitlines():
            line=line.split('//',1)[0].rstrip()
            if not line:continue
            if not line[0].isspace():
                m=TYPE.fullmatch(line);k=m[1] if m else None
            elif k and (m:=ASSIGN.fullmatch(line)):
                # All QA rows must resolve to one unambiguous explicit
                # field, never the last of conflicting source declarations.
                if m[1] in d[k] and d[k][m[1]]!=m[2]:
                    raise ValueError(f'Conflicting declared {k}.{m[1]}')
                d[k][m[1]]=m[2]
    return d
def resolve(d,k,field):
    seen=set()
    while k and k not in seen:
        seen.add(k);row=d.get(k,{})
        if field in row:return row[field]
        k=row.get('parent_type',k.rpartition('/')[0])
    raise ValueError(f'Unresolved declaration {field} at {sorted(seen)}')
def quoted(v,quote):
    if not (isinstance(v,str) and len(v)>2 and v[0]==v[-1]==quote):raise ValueError(f'not a literal {v}')
    return v[1:-1]
def load_plan(path):
    p=json.loads(path.read_text(encoding='utf-8'))
    if p.get('schema')!=1 or p.get('pin')!=PIN or not p.get('recipes'):raise ValueError('wrong recipe QA schema/asset pin')
    ids=[r['id'] for r in p['recipes']]
    if len(ids)!=len(set(ids)) or any(not re.fullmatch('[a-z0-9-]+',i) for i in ids):raise ValueError('bad recipe IDs')
    return p
def gather(src,entry,common):
    files=list(dict.fromkeys([*common,*entry['dm_files']]))
    d=declarations(src,files)
    config='/datum/greyscale_config/'+entry['config']
    slot=entry['role'];item=entry['item_type']
    if resolve(d,item,'greyscale_config_worn')!=config:raise ValueError(f'{entry["id"]}: DM worn binding changed')
    icon=quoted(resolve(d,config,'icon_file'),"'")
    full_config=quoted(resolve(d,config,'json_config'),"'")
    dir_name='code/datums/greyscale/json_configs/'
    if not full_config.startswith(dir_name) or not full_config.endswith('.json'):
        raise ValueError('unsupported source JSON location')
    json_name=full_config[len(dir_name):-5]
    expected=entry['state']
    own=quoted(resolve(d,item,'post_init_icon_state'),'"')
    # Alternate states require a documented exact state derivation. An item
    # may publish a toggled/chained picture of the same GAGS config; require
    # the actual state spelling and check the source JSON contains it.
    if expected!=own:
        transition=entry.get('transition',{})
        if transition.get('base')!=own or transition.get('kind') not in ('toggle','updated-icon-state','declared-suffix'):
            raise ValueError(f'{entry["id"]}: state is not the declared item state')
        if transition['kind']=='toggle' and expected!=own+'_t':raise ValueError('invalid toggle target')
        if transition['kind']=='updated-icon-state':
            t=git_bytes(src.repo,transition['source']).decode('utf-8')
            if f'"{expected}"' not in t:raise ValueError('missing actual runtime state')
        if transition['kind']=='declared-suffix':
            t=git_bytes(src.repo,transition['source']).decode('utf-8')
            if expected!=own+transition['suffix'] or transition['evidence'] not in t:
                raise ValueError('unproved runtime suffix source')
    value=resolve(d,item,'greyscale_colors')
    if not value.startswith('"'):
        # DM macro resolution is deliberately narrow, not eval.
        text=git_bytes(src.repo,COLORS).decode('utf-8')
        m=re.search(r'^#define\s+'+re.escape(value)+r'\s+"(#[0-9a-fA-F]{6})"\s*$',text,re.M)
        if not m:raise ValueError(f'unresolved palette macro {value}')
        native=m[1]
    else:native=quoted(value,'"')
    colors=palette(native)
    fits={'m':None,'f':None}
    if item.startswith('/obj/item/clothing/under/'):
        rule=resolve(d,item,'female_sprite_flags')
        fit_rule={'NO_FEMALE_UNIFORM':None,'FEMALE_UNIFORM_FULL':'female_full',
                  'FEMALE_UNIFORM_TOP_ONLY':'female_top'}
        if rule not in fit_rule:raise ValueError(f'unsupported female fit {rule}')
        fits['f']=fit_rule[rule]
    first,info=src.compose(icon,json_name,expected,native)
    if entry.get('channels')!=len(colors):raise ValueError('runtime authored palette channels differ')
    return dict(entry,icon=icon,json_name=json_name,native=native,fits=fits,source=info,first=first)
def change_slot(p,i,c):
    vals=[p[k:k+7] for k in range(0,len(p),7)]
    if i>=len(vals):raise ValueError('absent slot')
    vals[i]=c;return ''.join(vals)
def changed_mask(a,b):
    return sum((a[i]!=b[i])<<i for i in range(4))
def variant_rows(spec):
    original=spec['native']
    # A->B->C->A exact return; all dye slots vary across the inexact palette,
    # not only the fabric base. The 3 user-specified colors get exposed.
    def mutate(values):
        return ''.join(values[i%len(values)] for i in range(spec['channels']))
    rows=[('native',original),('near',mutate(['#b3b3b4','#65b8e5','#b3b3b3','#e93b7d'])),
          ('blue',mutate(['#65b8e5','#b3b3b3','#e93b7d','#b3b3b4'])),('native-return',original)]
    for slot in spec.get('slot_cycles',[]):
        if type(slot) is not int or not 1<=slot<=spec['channels']:raise ValueError('invalid palette cycle slot')
        a=change_slot(original,slot-1,'#e93b7d');b=change_slot(original,slot-1,'#223b91')
        rows.extend([(f'slot{slot}-a',a),(f'slot{slot}-b',b),(f'slot{slot}-a-return',a)])
    if len({k for k,v in rows})!=len(rows):raise ValueError('duplicate palette cycle')
    return rows

def prepare(assets,plan_path,out,repo=None):
    src=Sources(assets,repo or assets);plan=load_plan(plan_path);specs=[]
    prefix=plan.get('receipt_prefix','recipe4')
    if not re.fullmatch(r'recipe[0-9]+',prefix):raise ValueError('invalid receipt prefix')
    for e in plan['recipes']:specs.append(gather(src,e,plan['common_dm_files']))
    all_frames={};rows=[];body={}
    for sex in 'mf':
        for d in range(4):
            parts=[]
            for o in base(sex):
                im,_=src.tile(o[0],o[1],d)
                if im.getchannel('A').getbbox():parts.append((layer_order(o),norm(im.tobytes()),o[2],False))
            body[sex,d]=parts
    for spec in specs:
        id=spec['id'];present=variant_rows(spec)
        witness_masks=set(spec['fits'].values())|set(spec.get('witness_fits',[]))
        for label,pal in present:
            frames,_=src.compose(spec['icon'],spec['json_name'],spec['state'],pal)
            for sex,mask in spec['fits'].items():
                r=fit(src,frames,mask);key=(id,pal,mask)
                all_frames[key]=r
                rows.append((spec,sex,label,pal,mask,key))
            for mask in witness_masks:
                key=(id,pal,mask)
                if key not in all_frames:all_frames[key]=fit(src,frames,mask)
        # Explicit per-channel witness on every distinct current palette.
        # Witness is not additional GPU work, but it provides a concrete
        # alternative that differs somewhere if the observed slot is hidden.
        for _,pal in present:
            for slot in range(spec['channels']):
                for col in ('#000000','#ffffff'):
                    other=change_slot(pal,slot,col)
                    for mask in witness_masks:
                        key=(id,other,mask)
                        if key in all_frames:continue
                        frames,_=src.compose(spec['icon'],spec['json_name'],spec['state'],other)
                        all_frames[key]=fit(src,frames,mask)
    # Source aliases are tested across the whole plan for equal received RGBA,
    # not just same name/recipe. Including different roles is conservative;
    # the complete runtime corpus may find further blockers.
    by_frame=defaultdict(list)
    for key,frames in all_frames.items():
        for side,raw in enumerate(frames):
            by_frame[side,raw].append((key,frames))
    manifest={'schema':1,'pin':PIN,'plan_sha256':hashlib.sha256(plan_path.read_bytes()).hexdigest(),'cases':{},
              'recipe_sources':{},'alias_witnesses':{}}
    for sp in specs:
        manifest['recipe_sources'][sp['id']]={k:v for k,v in sp.items() if k!='first'}
    cpu=bytearray();gpu=bytearray()
    for spec,sex,label,pal,mask,key in rows:
        id=spec['id'];role=spec['role'];frames=all_frames[key]
        for d,direction in enumerate(DIRECTIONS):
            parts=sorted(body[sex,d]+[(ROLES[role],frames[d],WHITE,True)],key=lambda x:x[0])
            if not any(frames[d][3::4]):raise ValueError('blank candidate needs separate omitted-source fixture')
            idx=next(i for i,x in enumerate(parts) if x[3])
            name=f'gags-{role.lower()}-{prefix}-{id}-{sex}-{label}-l{idx:02d}-{direction}'
            tag=name.encode('ascii')
            hidden=0;witnesses=[]
            for other,v in by_frame[d,frames[d]]:
                mask_sides=changed_mask(frames,v)
                if mask_sides:
                    hidden|=mask_sides;witnesses.append([*other,mask_sides])
            # Existing fixed authored material paths may explicitly use
            # bounded hidden opacity. No such case is intentionally in this
            # batch; record exact alternatives rather than accepting a guess.
            manifest['cases'][name]={'family':id,'fit':sex,'stage':'canonical','mask':mask,'variant':label,'palette':pal,
                                     'direction':d,'forbidden_sides':hidden,'expected_role':role,
                                     'expected_cut':spec['cut'],'negative_preset':bool(spec.get('negative_preset')),
                                     'hashes':[f'{fingerprint32(f):016x}' for f in frames]}
            if name in manifest['alias_witnesses'] or len(tag)>90:raise ValueError('invalid/duplicate ID')
            if witnesses:manifest['alias_witnesses'][name]=witnesses
            cpu.extend(struct.pack('<BBB',len(tag),d,hidden)+tag+b''.join(frames))
            gpu.extend(struct.pack('<HBBBB',len(tag),d,1,0,len(parts))+tag)
            for _,raw,tint,_ in parts:gpu.extend(struct.pack('<HHIQ',32,32,tint,fingerprint32(raw))+raw)
    count=len(manifest['cases'])
    if count!=len(rows)*4:raise ValueError('duplicate fixture')
    a=struct.pack('<4sH',b'GPM1',count)+cpu;b=struct.pack('<4sI',b'MNQ1',count)+gpu
    manifest.update(count=count,source_sha256=hashlib.sha256(a).hexdigest(),mannequin_sha256=hashlib.sha256(b).hexdigest())
    out.mkdir(parents=True,exist_ok=False);(out/'matrix.gpm').write_bytes(a);(out/'mannequin-input.bin').write_bytes(b)
    write_json(out/'matrix.json',manifest)
    print(count,'real source receipts;',len(specs),'declared recipes;',len(manifest['alias_witnesses']),'hidden/alias controls')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('assets',type=Path);p.add_argument('plan',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--pinned-repo',type=Path);a=p.parse_args();prepare(a.assets,a.plan,a.output,a.pinned_repo)
