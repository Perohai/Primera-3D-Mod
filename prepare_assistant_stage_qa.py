# SPDX-License-Identifier: AGPL-3.0-only
"""Prepare the finite standard-human Assistant offscreen source QA matrix.

Each of 34 reviewed ordinary suit/skirt source identities is exercised with
5 ordinary bag families, two standard human body/fit branches and four native
cardinal directions (1,360 receipts; 10,880 planned observer views). The
optional 272-receipt smoke set covers every two-way combination, not all
four-way combinations. This is source fixture preparation only; no BYOND
server, live player, native mask readback, D3D device or FPS is tested here.
"""
from itertools import combinations, product
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

from PIL import Image, ImageChops

from asset_utils import fingerprint
from prepare_gags_qa import PIN, Sources, norm
from prepare_mannequin_qa import base, semantic

DEFAULT_PLAN = Path(__file__).resolve().parent / 'tests' / 'assistant_stage_plan.json'
BAGS = ('bag_backpack', 'bag_satchel', 'bag_leather', 'bag_duffel', 'bag_messenger')
COLORS = ('black', 'blue', 'brown', 'darkblue', 'darkgreen', 'green', 'grey',
          'lightbrown', 'lightpurple', 'maroon', 'orange', 'pink', 'red',
          'teal', 'white', 'yellow')
UNIFORMS = frozenset(
    [f'assistant-{style}-{color}' for style in ('jumpsuit','jumpskirt') for color in COLORS]
    + ['assistant-static-rainbow', 'assistant-static-rainbow_skirt']
)
SLOT_SOURCES = {
    'shoes': ('icons/mob/clothing/feet.dmi', 'sneakers'),
    'ear': ('modular_bandastation/aesthetics/radio/icons/mob/ears.dmi', 'headset_right'),
    'bag_backpack': ('icons/mob/clothing/back/backpack.dmi', 'backpack'),
    'bag_satchel': ('icons/mob/clothing/back/backpack.dmi', 'satchel-norm'),
    'bag_leather': ('icons/mob/clothing/back/backpack.dmi', 'satchel-leather'),
    'bag_duffel': ('icons/mob/clothing/back/backpack.dmi', 'duffel'),
    'bag_messenger': ('icons/mob/clothing/back/backpack.dmi', 'messenger'),
    'id': ('icons/mob/clothing/id.dmi', 'nothing'),
    'belt': ('icons/mob/clothing/belt.dmi', 'nothing'),
}
MASK_ICON = 'icons/mob/clothing/under/masking_helpers.dmi'
COLOR_ICON = 'icons/mob/clothing/under/color.dmi'
# Actual DM build_worn_icon layer ordering (negative layer2use);
# within a layer, preserve the existing source receipt order.
ORDER = {'body':-23,'eyes':-21,'uniform':-19,'id':-18,'hands':-17.5,
         'shoes':-16,'ear':-15,'belt':-12,'back':-9}
ROLES = {'uniform':'Uniform','shoes':'Shoes','back':'Backpack','ear':'Headset',
         'belt':'Detail','id':'Detail'}
DIRECTIONS = 'snew'
SHA = lambda value: hashlib.sha256(value).hexdigest()


def raw_hash(raw):
    if len(raw) != 4096:
        raise ValueError('Expected exact 32x32 RGBA source receipt')
    return fingerprint(Image.frombytes('RGBA', (32, 32), raw))


def source_keys(raw):
    return [f'{raw_hash(x):016x}' if any(x[3::4]) else None for x in raw]


def require_keys(raw, expected, label):
    actual = source_keys(raw)
    if actual != expected:
        raise ValueError(f'Pinned source key mismatch: {label}: {actual} != {expected}')


def key_list(keys, *, blank=()):
    if not isinstance(keys,list) or len(keys)!=4:
        raise ValueError('Expected four native source keys')
    if any((k is not None if i in blank else
            not isinstance(k,str) or re.fullmatch(r'[0-9a-f]{16}',k) is None)
           for i,k in enumerate(keys)):
        raise ValueError('Invalid source key or unexpected blank direction')


def validate_plan(plan):
    if not isinstance(plan,dict) or plan.get('asset_pin')!=PIN:
        raise ValueError('Wrong pinned Primera asset commit')
    if (plan.get('expected_full_receipts'),plan.get('expected_full_views'))!=(1360,10880):
        raise ValueError('Unexpected Assistant matrix denominator')
    rows=plan.get('uniforms')
    if not isinstance(rows,list) or len(rows)!=34 or any(not isinstance(x,dict) for x in rows):
        raise ValueError('Expected the 34 reviewed ordinary uniform source identities')
    names=[x.get('name') for x in rows]
    if len(set(names))!=34 or set(names)!=UNIFORMS:
        raise ValueError('Assistant uniform identity roster changed')
    for row in rows:
        name=row['name']
        if row.get('icon')!=COLOR_ICON:
            raise ValueError('Unexpected uniform fixture icon')
        key_list(row.get('raw_keys')); key_list(row.get('fitted_keys'))
        if name.startswith('assistant-static-'):
            if row.get('state')!=name.removeprefix('assistant-static-') or 'config' in row or 'palette' in row:
                raise ValueError('Unexpected static rainbow uniform source')
        elif (row.get('state')!=name.split('-')[1] or row.get('config')!='jumpsuit_worn'
              or not isinstance(row.get('palette'),str)
              or re.fullmatch(r'#[0-9a-fA-F]{6}',row['palette']) is None):
            raise ValueError('Unexpected solid uniform recipe/palette')
    if plan.get('bags')!=list(BAGS) or set(plan.get('slots',{}))!=set(SLOT_SOURCES):
        raise ValueError('Unexpected ordinary Assistant slot roster')
    for name,(icon,state) in SLOT_SOURCES.items():
        slot=plan['slots'][name]
        if not isinstance(slot,dict) or (slot.get('icon'),slot.get('state'))!=(icon,state):
            raise ValueError(f'Unexpected pinned source slot: {name}')
        blanks=(0,1,2,3) if name in ('id','belt') else (3,) if name=='ear' else ()
        key_list(slot.get('keys'),blank=blanks)
        if name=='shoes':
            if (slot.get('config'),slot.get('palette'))!=('sneakers','#2d2d33#ffffff'):
                raise ValueError('Expected authored black sneaker source palette')
        elif 'config' in slot or 'palette' in slot:
            raise ValueError('Unexpected non-GAGS slot recipe')
    return {x['name']:x for x in rows}


def matrix(uniforms, smoke):
    """Deterministic pairwise smoke subset, preserving full-matrix ordering."""
    uniforms=tuple(sorted(uniforms))
    return [(u,b,s,d)
            for i,u in enumerate(uniforms)
            for j,b in enumerate(BAGS)
            for k,s in enumerate('mf')
            for d in range(4)
            if not smoke or j==(i+4*k+d)%len(BAGS)]


def verify_pairwise(rows, uniforms):
    domains=(tuple(sorted(uniforms)),BAGS,tuple('mf'),tuple(range(4)))
    for a,b in combinations(range(4),2):
        expected=set(product(domains[a],domains[b]))
        if {(r[a],r[b]) for r in rows} != expected:
            raise ValueError('Smoke coverage does not cover every identity pair')


def static_frames(src,icon,state):
    raw=[]; digest=None
    for d in range(4):
        image,dmi_digest=src.tile(icon,state,d)
        if image.size!=(32,32) or digest is not None and dmi_digest!=digest:
            raise ValueError(f'Invalid static source dimensions/identity: {icon}::{state}')
        digest=dmi_digest; raw.append(norm(image.tobytes()))
    return raw,digest


def fitted_frames(src,raw,state):
    """Pinned binary endpoint multiplication; independent Pillow cross-check."""
    mask='female_top' if 'skirt' in state else 'female_full'
    fitted=[]; digest=None
    for d in range(4):
        icon,source_digest=src.tile(MASK_ICON,mask,d)
        if icon.size!=(32,32) or digest is not None and source_digest!=digest:
            raise ValueError('Invalid female-fit source mask')
        digest=source_digest; mask_bytes=norm(icon.tobytes())
        if any(v not in (0,255) for v in mask_bytes):
            raise ValueError('Female fit mask no longer uses binary channel endpoints')
        exact=norm(bytes(a*b//255 for a,b in zip(raw[d],mask_bytes)))
        independent=norm(ImageChops.multiply(Image.frombytes('RGBA',(32,32),raw[d]),
                                              Image.frombytes('RGBA',(32,32),mask_bytes)).tobytes())
        if exact!=independent:
            raise ValueError('Female-fit source multiplication disagrees')
        fitted.append(exact)
    return fitted,{'fit_mask':mask,'fit_mask_sha256':digest,
                   'fit_source':'Expected default binary ICON_MULTIPLY; no native BYOND readback'}


def assemble_records(src,plan):
    uniforms=validate_plan(plan)
    records={}
    def add(name,slot,icon,state,frames,tint=0xffffffff,**metadata):
        if name in records or len(frames)!=4 or any(len(x)!=4096 for x in frames):
            raise ValueError(f'Invalid/duplicate source record: {name}')
        role=ROLES.get(slot) or semantic(icon,state)[0]
        if slot in ('body','hands','eyes') and role!=('Eyes' if slot=='eyes' else 'Body'):
            raise ValueError(f'Unexpected body source role: {state}')
        records[name]={'slot':slot,'icon':icon,'state':state,'raw':tuple(frames),
                       'tint':tint,'layer':ORDER[slot],'role':role,**metadata}
        return name
    for name,row in uniforms.items():
        icon,state=row['icon'],row['state']
        if 'config' in row:
            raw,recipe=src.compose(icon,row['config'],state,row['palette'])
            extra={'recipe':recipe}
        else:
            raw,dsi=static_frames(src,icon,state);extra={'dmi_sha256':dsi}
        require_keys(raw,row['raw_keys'],name+' raw')
        add(name+'-raw','uniform',icon,state,raw,**extra)
        fitted,fit_meta=fitted_frames(src,raw,state)
        require_keys(fitted,row['fitted_keys'],name+' fitted')
        add(name+'-fitted','uniform',icon,state,fitted,**extra,**fit_meta)
    for name,slot in plan['slots'].items():
        icon,state=slot['icon'],slot['state']
        if 'config' in slot:
            raw,recipe=src.compose(icon,slot['config'],state,slot['palette'])
            extra={'recipe':recipe}
        else:
            raw,dsi=static_frames(src,icon,state);extra={'dmi_sha256':dsi}
        require_keys(raw,slot['keys'],name)
        add(name,'back' if name in BAGS else name,icon,state,raw,**extra)
    bodykeys={}
    for sex in 'mf':
        keys=[]
        for k,(icon,state,tint) in enumerate(base(sex)):
            slot='eyes' if icon.endswith('human_eyes.dmi') else 'hands' if '_hand' in state else 'body'
            raw,digest=static_frames(src,icon,state)
            keys.append(add(f'body-{sex}-{k}',slot,icon,state,raw,tint,dmi_sha256=digest))
        bodykeys[sex]=keys
    return records,bodykeys


def create_matrix(src,plan,plan_sha,smoke=False):
    records,bodykeys=assemble_records(src,plan)
    uniforms=sorted(x['name'] for x in plan['uniforms'])
    rows=matrix(uniforms,smoke)
    if len(rows)!=(272 if smoke else 1360):
        raise ValueError('Unexpected native matrix size')
    verify_pairwise(rows,uniforms)
    cases=[];payload=bytearray();ids=set()
    for u,bag,sex,d in rows:
        fit='raw' if sex=='m' else 'fitted'
        chosen=sorted([records[k] for k in bodykeys[sex]+[u+'-'+fit,bag,'ear','shoes','id','belt']],
                      key=lambda record:record['layer'])
        sid=f'{u}-{bag}-{sex}-{fit}-{DIRECTIONS[d]}'
        label=sid.encode('ascii')
        if sid in ids or not 1<=len(label)<=90 or re.fullmatch(r'[A-Za-z0-9_-]+',sid) is None:
            raise ValueError('Duplicate/invalid native fixture ID')
        ids.add(sid)
        visible=[x for x in chosen if any(x['raw'][d][3::4])]
        omitted=[{'slot':x['slot'],'icon':x['icon'],'state':x['state'],'role':x['role'],
                  'why':'exact received source alpha empty'} for x in chosen if not any(x['raw'][d][3::4])]
        actual_roles={x['role'] for x in visible}
        if not {'Body','Uniform','Shoes','Backpack'}<=actual_roles or ('Headset' in actual_roles)!=(d!=3):
            raise ValueError(f'Missing/unexpected visible source role: {sid}')
        if not 1<=len(visible)<=96:
            raise ValueError('Native fixture layer count out of bounds')
        # MNQ1 header case required=1 (not a documentation-only case).
        payload.extend(struct.pack('<HBBBB',len(label),d,1,1,len(visible)));payload.extend(label)
        layers=[]
        for rec in visible:
            raw=rec['raw'][d];key=raw_hash(raw)
            payload.extend(struct.pack('<HHIQ',32,32,rec['tint'],key));payload.extend(raw)
            layers.append({k:v for k,v in rec.items() if k not in ('raw','tint')} |
                          {'hash':f'{key:016x}','direction':d,'phase':0,'size':[32,32],
                           'tint':f'{rec["tint"]:08x}'})
        cases.append({'id':sid,'fixture':u,'bag':bag,'sex':sex,'native_direction':DIRECTIONS[d],
                      'require_model':True,'elevations':1,'policy':'outfit','assistant_stage':True,
                      'layers':layers,'omitted_blank':omitted})
    data=struct.pack('<4sI',b'MNQ1',len(cases))+payload
    manifest={'schema':1,'pin':PIN,'description':__doc__,'source_plan_sha256':plan_sha,
              'matrix_mode':'pairwise-smoke' if smoke else 'full',
              'input_sha256':SHA(data),'cases':cases,'view_count':len(cases)*8,
              'uniform_identities':uniforms,'bag_families':list(BAGS),
              'actual_default_assistant_base_slots':['uniform','shoes','back','ear_right','belt','id'],
              'source_expectation':'Raw male and expected binary default fitted female source; not native engine readback. Fresh ordinary human, no custom/holiday/loadout/adjusted/damage/species variants. Blank ID/PDA base is not a claim about dynamic overlays.'}
    return data,manifest


def prepare(assets_root:Path,pinned_git_repo:Path,output:Path,plan_path:Path=DEFAULT_PLAN,*,smoke=False):
    if output.exists() or output.is_symlink():
        raise FileExistsError(f'Fresh output required: {output}')
    content=plan_path.read_bytes();plan=json.loads(content)
    validate_plan(plan)
    data,manifest=create_matrix(Sources(assets_root,pinned_git_repo),plan,SHA(content),smoke)
    output.mkdir(parents=True,exist_ok=False)
    (output/'mannequin-input.bin').write_bytes(data)
    (output/'mannequin-input.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    print(f'{len(manifest["cases"])} source receipts, {manifest["view_count"]} planned observer views, input SHA256 {manifest["input_sha256"]}; actual native rendering not run')
    return manifest


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('assets_root',type=Path)
    parser.add_argument('pinned_git_repo',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--plan',type=Path,default=DEFAULT_PLAN)
    parser.add_argument('--smoke',action='store_true',help='272 deterministic pairwise receipts, not full 1360')
    args=parser.parse_args()
    prepare(args.assets_root,args.pinned_git_repo,args.output,args.plan,smoke=args.smoke)
