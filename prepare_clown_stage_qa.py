# SPDX-License-Identifier: AGPL-3.0-only
"""Prepare finite Clown source QA: 7 balloon suits x 8 bags x 2 body-fit
branches x 4 native sides x (default mask or removed) = 896 receipts, 7168
planned views. A 224-case deterministic smoke covers every identity pair and
all 128 default-uniform combinations. Four other authored mask styles remain
explicitly held pending their own geometry proof. This is pinned source
preparation only, not live DM, native mask readback, D3D or gameplay proof.
"""
from itertools import combinations, product
import argparse,hashlib,json,re,struct
from pathlib import Path
from PIL import Image, ImageChops
from prepare_gags_qa import PIN, Sources, git_bytes, norm
from prepare_mannequin_qa import base,semantic
from prepare_assistant_stage_qa import raw_hash, source_keys, key_list, static_frames

DEFAULT_PLAN=Path(__file__).resolve().parent/'tests/clown_stage_plan.json'
BAGS=('bag_backpack','bag_satchel','bag_leather','bag_duffel','bag_messenger','bag_clown','bag_clown_duffel','bag_clown_messenger')
UNIFORMS=('clown','blueclown','greenclown','yellowclown','purpleclown','orangeclown','rainbowclown')
MASKS=('clown','sexyclown','joker','rainbow','cards')
CIVILIAN='icons/mob/clothing/under/civilian.dmi'; MASK_ICON='icons/mob/clothing/mask.dmi'; FIT_ICON='icons/mob/clothing/under/masking_helpers.dmi'
BAG_ICON='icons/mob/clothing/back/backpack.dmi'; EAR_ICON='modular_bandastation/aesthetics/radio/icons/mob/ears.dmi'
SLOT_SOURCES=dict(zip(BAGS,[(BAG_ICON,x) for x in ('backpack','satchel-norm','satchel-leather','duffel','messenger','backpack-clown','duffel-clown','messenger_clown')])) | {'shoes':('icons/mob/clothing/feet.dmi','clown'),'ear':(EAR_ICON,'srv_headset_right'),'belt':('icons/mob/clothing/belt.dmi','nothing'),'id':('icons/mob/clothing/id.dmi','nothing')}
ORDER={'body':-23,'eyes':-21,'uniform':-19,'id':-18,'hands':-17.5,'shoes':-16,'ear':-15,'belt':-12,'back':-9,'mask':-7}
ROLES={'uniform':'Uniform','shoes':'Shoes','ear':'Headset','back':'Backpack','mask':'Mask','id':'Detail','belt':'Detail'}
DIRECTIONS='snew'; SHA=lambda b:hashlib.sha256(b).hexdigest()
DM_SOURCES=frozenset(('code/modules/jobs/job_types/clown.dm','code/modules/jobs/job_types/_job.dm','code/game/objects/items/storage/backpack.dm','code/game/objects/items/storage/dufflebags.dm','code/game/objects/items/devices/radio/headset.dm','code/modules/clothing/shoes/clown.dm','code/modules/clothing/masks/gasmask.dm','code/modules/clothing/under/jobs/civilian/clown_mime.dm','code/modules/modular_computers/computers/item/pda.dm','code/game/objects/items/cards_ids.dm','code/modules/mob/living/carbon/human/human_update_icons.dm','code/modules/mob/living/carbon/carbon_update_icons.dm','code/modules/surgery/bodyparts/head.dm','code/modules/surgery/organs/internal/eyes/_eyes.dm','modular_bandastation/balance/code/bodyparts/head.dm'))

def valid_hash(x):return isinstance(x,str) and re.fullmatch(r'[0-9a-f]{64}',x) is not None

def verify_receipt(row,keys_field,sha_field,*,blank=()):
    key_list(row.get(keys_field),blank=blank)
    hashes=row.get(sha_field)
    if not isinstance(hashes,list) or len(hashes)!=4 or not all(valid_hash(x) for x in hashes):raise ValueError('Invalid exact source SHA list')

def validate_plan(plan):
    if not isinstance(plan,dict) or plan.get('asset_pin')!=PIN:raise ValueError('Wrong pinned asset identity')
    if tuple(plan.get(k) for k in ('expected_full_receipts','expected_full_views','expected_smoke_receipts','expected_smoke_views','held_four_mask_variants_receipts'))!=(896,7168,224,1792,1792):raise ValueError('Wrong finite Clown denominator')
    uniforms=plan.get('uniforms')
    if not isinstance(uniforms,list) or any(not isinstance(r,dict) for r in uniforms) or [r.get('name') for r in uniforms]!=list(UNIFORMS):raise ValueError('Balloon uniform source roster changed')
    for row in uniforms:
        if (row.get('icon'),row.get('state'))!=(CIVILIAN,row['name']):raise ValueError('Unreviewed uniform source')
        verify_receipt(row,'raw_keys','raw_sha256');verify_receipt(row,'fitted_keys','fitted_sha256')
    if plan.get('bags')!=list(BAGS) or set(plan.get('slots',{}))!=set(SLOT_SOURCES):raise ValueError('Bag/slot roster changed')
    for name,(icon,state) in SLOT_SOURCES.items():
        row=plan['slots'][name]
        if (row.get('icon'),row.get('state'))!=(icon,state):raise ValueError(f'Unreviewed source slot {name}')
        verify_receipt(row,'keys','sha256',blank=(3,) if name=='ear' else (0,1,2,3) if name in ('belt','id') else ())
    if set(plan.get('mask_styles',{}))!=set(MASKS):raise ValueError('Authored mask styles roster changed')
    for state,row in plan['mask_styles'].items():
        if (row.get('icon'),row.get('state'))!=(MASK_ICON,state) or row.get('runtime_gate')!=('required_core' if state=='clown' else 'held_unapproved_geometry'):raise ValueError('Unsupported mask style cannot be marked required')
        verify_receipt(row,'keys','sha256')
    dm=plan.get('pinned_dm_sha256')
    if not isinstance(dm,dict) or set(dm)!=DM_SOURCES or not all(valid_hash(x) for x in dm.values()):raise ValueError('Missing exact DM source receipts')
    return uniforms

def require_exact(frames,row,keys_field='keys',sha_field='sha256'):
    if source_keys(frames)!=row[keys_field] or [SHA(x) for x in frames]!=row[sha_field]:raise ValueError(f'Pinned exact RGBA differs for {row["icon"]}::{row["state"]}')

def female_top(src,frames):
    masks,pin=static_frames(src,FIT_ICON,'female_top');out=[]
    for raw,mask in zip(frames,masks):
        if any(v not in (0,255) for v in mask):raise ValueError('Unexpected non-binary female_top mask')
        fitted=norm(bytes(a*b//255 for a,b in zip(raw,mask)))
        independent=norm(ImageChops.multiply(Image.frombytes('RGBA',(32,32),raw),Image.frombytes('RGBA',(32,32),mask)).tobytes())
        if fitted!=independent:raise ValueError('Independent binary fit implementations disagree')
        out.append(fitted)
    return out,{'fit_mask':'female_top','fit_mask_sha256':pin,'fit_source':'Expected pinned binary ICON_MULTIPLY, native engine readback NOT RUN'}

def matrix(smoke=False):
    full=list(product(UNIFORMS,BAGS,'mf',range(4),('no-mask','mask')))
    if not smoke:return full
    # Preserve every default uniform case. Cover all remaining identity pairs
    # via exactly two sex/native/mask combinations per other suit x bag.
    selected={('clown',b,s,d,m) for b,s,d,m in product(BAGS,'mf',range(4),('no-mask','mask'))}
    for i,u in enumerate(UNIFORMS[1:],1):
        for j,b in enumerate(BAGS):
            for t in range(2):selected.add((u,b,'mf'[(i+j+t)%2],(i+j+2*t)%4,('no-mask','mask')[(i+j//2+t)%2]))
    return [r for r in full if r in selected]

def verify_coverage(rows,smoke):
    domains=(UNIFORMS,BAGS,'mf',range(4),('no-mask','mask'))
    if len(rows)!=(224 if smoke else 896) or len(set(rows))!=len(rows):raise ValueError('Wrong finite matrix count')
    for a,b in combinations(range(5),2):
        if {(r[a],r[b]) for r in rows}!=set(product(domains[a],domains[b])):raise ValueError('Matrix lacks pairwise coverage')
    if {r for r in rows if r[0]=='clown'}!=set(product(('clown',),*domains[1:])):raise ValueError('Default uniform source subset incomplete')

def assemble(src,plan):
    verify_dm=plan['pinned_dm_sha256']
    for path,sha in verify_dm.items():
        if SHA(git_bytes(src.repo,path))!=sha:raise ValueError(f'Pinned DM source changed: {path}')
    records={};bodykeys={}
    def add(name,slot,icon,state,frames,digest,tint=0xffffffff,**extra):
        if name in records or len(frames)!=4 or any(len(f)!=4096 for f in frames):raise ValueError(f'Invalid source record {name}')
        role=ROLES.get(slot) or semantic(icon,state)[0]
        if slot in ('body','hands','eyes') and role!=('Eyes' if slot=='eyes' else 'Body'):raise ValueError('Unexpected body role')
        records[name]={'slot':slot,'icon':icon,'state':state,'raw':tuple(frames),'tint':tint,'layer':ORDER[slot],'role':role,'dmi_sha256':digest,**extra};return name
    for row in plan['uniforms']:
        icon,state=row['icon'],row['state'];raw,digest=static_frames(src,icon,state);require_exact(raw,row,'raw_keys','raw_sha256');add(state+'-raw','uniform',icon,state,raw,digest)
        fitted,extra=female_top(src,raw);require_exact(fitted,row,'fitted_keys','fitted_sha256');add(state+'-fitted','uniform',icon,state,fitted,digest,**extra)
    for name,row in plan['slots'].items():
        icon,state=row['icon'],row['state'];raw,digest=static_frames(src,icon,state);require_exact(raw,row);add(name,'back' if name in BAGS else name,icon,state,raw,digest)
    # Verify held sources just as rigorously, but never place them in the
    # required-model fixture. Source membership is not geometry admission.
    for state,row in plan['mask_styles'].items():
        raw,digest=static_frames(src,row['icon'],state);require_exact(raw,row)
        if state=='clown':add('mask','mask',row['icon'],state,raw,digest)
    for sex in 'mf':
        keys=[]
        for k,(icon,state,tint) in enumerate(base(sex)):
            slot='eyes' if icon.endswith('human_eyes.dmi') else 'hands' if '_hand' in state else 'body';raw,digest=static_frames(src,icon,state);keys.append(add(f'body-{sex}-{k}',slot,icon,state,raw,digest,tint))
        bodykeys[sex]=keys
    return records,bodykeys

def create_matrix(src,plan,plan_sha,smoke=False):
    validate_plan(plan);records,bodykeys=assemble(src,plan);cases=[];data=bytearray();rows=matrix(smoke);verify_coverage(rows,smoke);ids=set()
    for u,bag,sex,d,mode in rows:
        fit='raw' if sex=='m' else 'fitted';masked=mode=='mask';selected=bodykeys[sex]+[u+'-'+fit,bag,'shoes','belt','id','mask' if masked else 'ear'];chosen=sorted([records[k] for k in selected],key=lambda r:r['layer'])
        name=f'clown-{u}-{bag}-{sex}-{mode}-{DIRECTIONS[d]}';label=name.encode('ascii')
        if name in ids or not 1<=len(label)<=90 or not re.fullmatch(r'[A-Za-z0-9_-]+',name):raise ValueError('Invalid fixture ID')
        ids.add(name);visible=[r for r in chosen if any(r['raw'][d][3::4])];omitted=[{'slot':r['slot'],'icon':r['icon'],'state':r['state'],'role':r['role'],'why':'exact received source alpha empty'} for r in chosen if not any(r['raw'][d][3::4])]
        roles={r['role'] for r in visible}
        if not {'Body','Uniform','Shoes','Backpack'}<=roles or ('Mask' in roles)!=masked or ('Headset'in roles)!=(not masked and d!=3) or not 1<=len(visible)<=96:raise ValueError('Unexpected mask/ear/body layer composition')
        data+=struct.pack('<HBBBB',len(label),d,1,1,len(visible))+label;layers=[]
        for r in visible:
            raw=r['raw'][d];h=raw_hash(raw);data+=struct.pack('<HHIQ',32,32,r['tint'],h)+raw
            layers.append({k:v for k,v in r.items() if k not in ('raw','tint')}|{'hash':f'{h:016x}','raw_sha256':SHA(raw),'direction':d,'phase':0,'size':[32,32],'tint':f'{r["tint"]:08x}'})
        cases.append({'id':name,'fixture':'clown-'+u,'uniform':u,'bag':bag,'sex':sex,'mask_on':masked,'native_direction':DIRECTIONS[d], 'require_model':True,'elevations':1,'policy':'outfit','clown_stage':True,'actual_default_uniform_mask':u=='clown' and masked,'layers':layers,'omitted_blank':omitted,'hidden_source_slots':[{'slot':'ear','role':'Headset','why':'Inherited gas mask HIDEEARS, no worn headset source receipt'}] if masked else [],'removed_slots':[] if masked else ['mask']})
    payload=struct.pack('<4sI',b'MNQ1',len(cases))+data
    return payload,{'schema':1,'pin':PIN,'description':__doc__,'source_plan_sha256':plan_sha,'matrix_mode':'pairwise-smoke-plus-all-default' if smoke else 'full-core','input_sha256':SHA(payload),'cases':cases,'view_count':len(cases)*8,'uniform_identities':list(UNIFORMS),'bag_families':list(BAGS),'required_mask_modes':['no-mask','mask'],'held_mask_styles':[x for x in MASKS if x!='clown'],'held_mask_full_crossproduct_receipts':1792,'scope':plan['scope'],'source_expectation':'Expected FEMALE_UNIFORM_TOP_ONLY binary source, no native engine readback. Default Clown uniform/mask; other authored balloon uniform colors and mask-off are reusable/mixed controlled cases, not a claim of default job or all clothing. Biological iris source retained where nonblank; HIDEEARS omits ear with mask. Blank ID/PDA base does not prove absence of dynamic overlays. Source-only, no rendering.'}

def prepare(assets,pinrepo,output,plan_path=DEFAULT_PLAN,*,smoke=False):
    if output.exists() or output.is_symlink():raise FileExistsError('Fresh output required')
    content=plan_path.read_bytes();plan=json.loads(content);validate_plan(plan);payload,manifest=create_matrix(Sources(assets,pinrepo),plan,SHA(content),smoke)
    output.mkdir(parents=True,exist_ok=False);(output/'mannequin-input.bin').write_bytes(payload);(output/'mannequin-input.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    print(f'{len(manifest["cases"])} exact source receipts, {manifest["view_count"]} planned views; SHA256 {manifest["input_sha256"]}; no native rendering run');return manifest

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('assets_root','pinned_git_repo','output'):p.add_argument(key,type=Path)
    p.add_argument('--plan',type=Path,default=DEFAULT_PLAN);p.add_argument('--smoke',action='store_true',help='224 deterministic pairwise receipts + complete default uniform subset')
    a=p.parse_args();prepare(a.assets_root,a.pinned_git_repo,a.output,a.plan,smoke=a.smoke)
