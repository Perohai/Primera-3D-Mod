# SPDX-License-Identifier: AGPL-3.0-only
"""Prepare deterministic local visible-DMI mannequins for production offscreen QA.

Source state counts are not inventory-item counts. No invisible/far-side
body layer is manufactured. Source hashes, dimensions, native direction and
animation occurrence are saved in the manifest. The source assets are local
and are neither published nor copied into the repository.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import struct

from asset_utils import fingerprint
from compile_structures import read_sheet
from compile_character_layers import family, tag

BODY = 'icons/mob/human/bodyparts_greyscale.dmi'
EYES = 'icons/mob/human/human_eyes.dmi'
FACE = 'icons/mob/human/human_face.dmi'
MOD = 'icons/mob/clothing/modsuit/mod_clothing.dmi'
CAPTAIN = 'icons/mob/clothing/under/captain.dmi'
SECURITY = 'icons/mob/clothing/under/security.dmi'
COAT = 'icons/mob/clothing/suits/labcoat.dmi'
BOOTS = 'icons/mob/clothing/feet.dmi'
HATS = 'icons/mob/clothing/head/helmet.dmi'
MASK = 'icons/mob/clothing/mask.dmi'
HAIR = 'modular_bandastation/customization/icons/sprite_accessories/hair.dmi'
WHITE = 0xffffffff
SKIN = 0xff8ac5e8
GREEN = 0xff48c040
CYAN = 0xffe0c018
RED = 0xff1010f0
BLUE = 0xfff01010
DIRECTIONS = 'snew'
WORN = {'Uniform', 'Outer', 'Shoes', 'Gloves', 'Headwear', 'Hair', 'Detail', 'Overlay',
        'FacialHair','Eyes','Lips','Control'}

def layer(icon, state, tint=WHITE):
    return (icon, state, tint)

def semantic(icon,state):
    return tag(family(icon),state,icon.lower()) or ('Unknown','None')

def layer_order(row):
    # Actual Primera on-mob layer priorities; source assembly, not clothing
    # inventory inference. Same-priority inputs retain their supplied order.
    icon,state,_=row
    role,_=semantic(icon,state)
    if icon==BODY and '_hand' in state:return 40
    if role=='Body':return 10
    if icon==EYES:return 20
    if icon==FACE and state.startswith('hair_') or icon==HAIR:return 90
    if 'mask.dmi' in icon or '/mask/' in icon:return 95
    if '-control' in state and icon in (MOD,):return 80
    return {'Uniform':30,'Gloves':50,'Shoes':60,'Outer':70,'Control':80,
            'Overlay':80,'Hair':90,'Headwear':100}.get(role,85)

def base(sex='m', diagnostic=False, missing=None, hand_only=False,skin=SKIN):
    rows = [layer(BODY, 'human_chest_'+sex, skin), layer(BODY, 'human_head_'+sex, skin)]
    for side in ('r','l'):
        colour = RED if diagnostic and side=='r' else BLUE if diagnostic else skin
        if missing != side:
            rows += [layer(BODY, f'human_{side}_arm', colour)]
        if missing != side or hand_only:
            rows += [layer(BODY, f'human_{side}_hand', colour)]
        rows += [layer(BODY, f'human_{side}_leg', skin)]
    rows += [layer(EYES, 'eyes_l', GREEN), layer(EYES, 'eyes_r', CYAN)]
    return rows

def modsuit(family_name, sealed):
    suffix = '-sealed' if sealed else ''
    return [layer(MOD, family_name+'-'+part+suffix)
            for part in ('control','chestplate','gauntlets','boots','helmet')]

def default_fixtures():
    normal = [layer(CAPTAIN,'captain'),layer(BOOTS,'jackboots')]
    suit = [layer(SECURITY,'security')]
    return [
        ('bare-m', base('m'), True, True, 'complete'),
        ('bare-f', base('f'), True, True, 'complete'),
        ('diagnostic-arms', base(diagnostic=True), True, True, 'complete'),
        ('missing-left', base(diagnostic=True,missing='l'), True, True, 'missing-left'),
        ('hand-only-left', base(diagnostic=True,missing='l',hand_only=True), True, False, 'hand-only-left'),
        ('captain', base()+normal, True, False, 'complete'),
        ('labcoat', base()+normal+[layer(COAT,'labcoat'),layer('icons/mob/clothing/hands.dmi','yellow')], True, False, 'complete'),
        ('hair-a', base()+normal+[layer(FACE,'hair_a',0xff254373)], True, False, 'complete'),
        ('rockstar-flat', base()+normal+[layer(HAIR,'hair_rockstar',0xff254373)], True, False, 'complete'),
        ('hair-over-eye', base()+normal+[layer(FACE,'hair_longovereye',0xff254373)], True, False, 'complete'),
        ('gas-mask', base()+normal+[layer(MASK,'gas_mask')], True, False, 'complete'),
        ('swat-closed', base()+normal+[layer(HATS,'swat')], True, False, 'complete'),
        ('roman-open', base()+normal+[layer(HATS,'roman')], True, False, 'complete'),
        ('security-mod-sealed',base()+suit+modsuit('security',True),True,True,'complete'),
        ('security-mod-open',base()+suit+modsuit('security',False),True,True,'complete'),
        ('security-sealed-tint',base(skin=0xff10f010)+suit+modsuit('security',True),True,True,'sealed-diagnostic'),
        ('security-visor',base()+suit+[layer(MOD,'security-helmet'),layer(MOD,'security-helmet-visor')],True,False,'complete'),
        ('safeguard-mod-sealed',base()+suit+modsuit('safeguard',True),True,False,'complete'),
        ('safeguard-mod-open',base()+suit+modsuit('safeguard',False),True,False,'complete'),
        ('safeguard-sealed-tint',base(skin=0xff10f010)+suit+modsuit('safeguard',True),True,False,'sealed-diagnostic'),
    ]

def safe_name(value):
    return re.sub(r'[^A-Za-z0-9_-]','_',value)[:55]

def load_catalog(path):
    """The generated catalog is evidence, not an inventory count."""
    if path is None:return None
    data=path.read_text(encoding='utf-8')
    found={}
    # Keep exact per-hash Role; all generated entries use named enum labels.
    for h,role in re.findall(r'0x([0-9a-fA-F]+)(?:ull|ULL)\s*,\s*\{\s*Role::(\w+)',data):
        found[int(h,16)] = role
    if not found:
        raise ValueError(f'Could not read generated role hashes from {path}')
    return found

def prepare(root:Path, output:Path, *, selections=(), profile='', catalog_path=None,
            bulk=False, include_defaults=True, max_states=0, elevated=False, outfits=()):
    root=root.resolve(); output=output.resolve()
    if output.exists():raise FileExistsError(f'Choose a fresh output: {output}')
    # Input is only exact local source art. Strict semantic marker optional:
    # it is mandatory in bulk mode, where unsupported source users are explicit.
    known=load_catalog(catalog_path)
    if profile and not known:
        raise ValueError('--profile requires --catalog with generated character role hashes')
    sheets={}
    def sheet(icon):
        p=(root/icon).resolve()
        if not p.is_relative_to(root) or p.suffix.lower()!='.dmi':raise ValueError(icon)
        if icon not in sheets:
            image,states=read_sheet(p)
            sheets[icon]=(image,states,hashlib.sha256(p.read_bytes()).hexdigest())
        return sheets[icon]
    def tile(icon,state,direction,phase=0):
        image,states,digest=sheet(icon)
        refs=states.get(state)
        if not refs:raise ValueError(f'No state {icon}::{state}')
        count=next((i for i,(d,r) in enumerate(refs[1:],1) if d==refs[0][0]),len(refs))
        if refs[0][0]==0:count=1
        index=phase*count+(direction if count>=4 else 0)
        if index>=len(refs):raise ValueError(f'No phase {phase} {icon}::{state}')
        art=image.crop(refs[index][1])
        rgba=art.tobytes(); h=fingerprint(art)
        return art,rgba,h,count,digest
    fixtures=default_fixtures() if include_defaults else []
    custom_specs=[]
    for i,selection in enumerate(selections):
        icon,state=selection.rsplit('::',1)
        if not state:raise ValueError('DMI::STATE required')
        _,states,_=sheet(icon)
        refs=states.get(state)
        if not refs:raise ValueError(f'No state {icon}::{state}')
        dirs=next((j for j,(d,r) in enumerate(refs[1:],1) if d==refs[0][0]),len(refs))
        if refs[0][0]==0:dirs=1
        for phase in range(len(refs)//dirs):
            custom_specs.append((f'custom-{i:03d}-{safe_name(state)}-p{phase:03d}',icon,state,phase))
    outfit_specs=[]
    for source in outfits:
        records=json.loads(Path(source).read_text(encoding='utf-8'))
        if not isinstance(records,list) or not records:raise ValueError('Outfit JSON must contain nonempty case list')
        for case in records:
            name=safe_name(case['name'])
            if not name or not case['layers']:raise ValueError('Outfit case requires name and layers')
            rows=base(case.get('sex','m')); phases={}
            for record in case['layers']:
                icon,state=record['icon'],record['state']
                tint=record.get('tint',WHITE)
                tint=int(tint,0) if isinstance(tint,str) else int(tint)
                phase=int(record.get('phase',0))
                if not 0<=tint<=0xffffffff or phase<0:raise ValueError('Invalid native tint/phase')
                sheet(icon)
                rows.append(layer(icon,state,tint));phases[icon,state]=phase
            outfit_specs.append((f'outfit-{len(outfit_specs):03d}-{name}',rows,phases))
    bulk_specs=[]; profile_audit=[]; counts=Counter()
    if profile:
        for parent in ('icons','modular_bandastation'):
            for path in sorted((root/parent).rglob('*.dmi')):
                icon=path.relative_to(root).as_posix()
                group=family(icon)
                if not group or group in WORN and group!=profile:continue
                image,states=read_sheet(path)
                for state,refs in states.items():
                    role=tag(group,state,icon.lower())
                    if not role or role[0]!=profile:continue
                    dirs=next((i for i,(d,r) in enumerate(refs[1:],1) if d==refs[0][0]),len(refs))
                    if refs[0][0]==0:dirs=1
                    count=len(refs)//dirs; eligible=[]
                    for phase in range(count):
                        matches=[]
                        for d in range(dirs):
                            art=image.crop(refs[phase*dirs+d][1])
                            if art.size!=(32,32) or not art.getchannel('A').getbbox():continue
                            h=fingerprint(art)
                            if known.get(h)==profile:matches.append((d,h))
                        if matches:eligible.append((phase,matches))
                    row={'icon':icon,'state':state,'role':profile,'phases':count,
                         'accepted_phases':len(eligible),'accepted_visible_hashes':sum(len(x[1]) for x in eligible)}
                    profile_audit.append(row); counts['source_states']+=1
                    if not eligible:
                        counts['unsupported_states']+=1
                        continue
                    counts['registered_states']+=1
                    # Each new profile's exact recognized state and each visible
                    # animation phase gets one actual received direction + eight
                    # distinct observer positions. Default representative cases
                    # independently cover all four received cardinals.
                    for phase,matches in eligible:
                        d,h=next((x for x in matches if x[0]==0),matches[0])
                        if d>=4:
                            # Native diagonal evidence deserves its own fixture,
                            # but the current human body has only four directions.
                            counts['noncardinal_only_phases']+=1
                            continue
                        name=f'profile-{len(bulk_specs):04d}-{safe_name(state)}'
                        bulk_specs.append((name,icon,state,phase,d))
                    if max_states and counts['registered_states']>=max_states:break
                if max_states and counts['registered_states']>=max_states:break
            if max_states and counts['registered_states']>=max_states:break
    manifest={'schema':1,'description':'Local pinned source state/phase, actual visible native layers; not inventory item count',
              'cases':[],'profile_audit':profile_audit,'profile_counts':dict(counts),'profile':profile,'profile_limit':max_states}
    payload=bytearray()
    def add_case(name,rows,direction,high,policy,override=None):
        case_id=f'{name}-{DIRECTIONS[direction]}'
        pieces=[]; details=[]; omitted=[]
        for icon,state,tint in sorted(rows,key=layer_order):
            phase=(override.get((icon,state),0) if isinstance(override,dict) else
                   override[2] if override and (icon,state)==override[:2] else 0)
            art,rgba,h,dirs,digest=tile(icon,state,direction,phase)
            record={'icon':icon,'state':state,'phase':phase,'direction':direction,
                    'size':list(art.size),'hash':f'{h:016x}','sha256':digest,'tint':f'{tint:08x}',
                    'role':semantic(icon,state)[0]}
            if not art.getchannel('A').getbbox():
                omitted.append(record);continue
            # Native visible data remains unchanged except native layer tint.
            w,ht=art.size
            if not 0<w<=96 or not 0<ht<=96:raise ValueError(f'Oversized fixture {icon}::{state}')
            pieces.append(struct.pack('<HHIQ',w,ht,tint,h)+rgba)
            details.append(record)
        name_b=case_id.encode('ascii')
        # Expected model policy: accepted complete native S/N, no false requirement
        # to reconstruct an unobserved far-side arm from E/W.
        body_required=int(policy=='complete' and (name.startswith(('bare-','diagnostic-')) or
            name in ('captain','labcoat','gas-mask') or direction in (0,1)))
        payload.extend(struct.pack('<HBBBB',len(name_b),direction,3 if high else 1,body_required,len(pieces)))
        payload.extend(name_b)
        for piece in pieces:payload.extend(piece)
        manifest['cases'].append({'id':case_id,'fixture':name,'native_direction':DIRECTIONS[direction],
                                  'elevations':3 if high else 1,'require_model':bool(body_required),
                                  'policy':policy,'layers':details,'omitted_blank':omitted})
    for name,rows,all_directions,high,policy in fixtures:
        for d in (range(4) if all_directions else (0,)):
            add_case(name,rows,d,high and not bulk,policy)
    for name,icon,state,phase in custom_specs:
        for direction in range(4):
            add_case(name,base()+[layer(icon,state)],direction,elevated and not bulk,'custom',(icon,state,phase))
    for name,rows,phases in outfit_specs:
        for direction in range(4):
            add_case(name,rows,direction,elevated and not bulk,'outfit',phases)
    for name,icon,state,phase,d in bulk_specs:
        add_case(name,base()+[layer(icon,state)],d,False,'profile',(icon,state,phase))
    if not manifest['cases']:raise ValueError('No cases to render')
    data=struct.pack('<4sI',b'MNQ1',len(manifest['cases']))+payload
    output.mkdir(parents=True,exist_ok=False)
    (output/'mannequin-input.bin').write_bytes(data)
    manifest['input_sha256']=hashlib.sha256(data).hexdigest()
    manifest['view_count']=sum(c['elevations']*8 for c in manifest['cases'])
    (output/'mannequin-input.json').write_text(json.dumps(manifest,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    print(f"{len(manifest['cases'])} native actor cases, {manifest['view_count']} required camera angles; "
          f"input {len(data):,} bytes; {dict(counts)} in profile audit")
    return manifest

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('assets_root',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--select',action='append',default=[],metavar='DMI::STATE')
    p.add_argument('--outfit-json',action='append',type=Path,default=[],
                   help='Local JSON list of {name, sex?, layers:[{icon,state,tint?,phase?}]}')
    p.add_argument('--profile',choices=sorted(WORN))
    p.add_argument('--catalog',type=Path)
    p.add_argument('--elevated',action='store_true',help='Add raised and lowered views for --select');p.add_argument('--bulk',action='store_true',help='Only level-elevation angles (faster)')
    p.add_argument('--no-defaults',action='store_true')
    p.add_argument('--max-states',type=int,default=0,help='Limit only exploratory profile scan; not an acceptance run')
    a=p.parse_args()
    prepare(a.assets_root,a.output,selections=a.select,profile=a.profile,catalog_path=a.catalog,
            bulk=a.bulk,include_defaults=not a.no_defaults,max_states=a.max_states,elevated=a.elevated,outfits=a.outfit_json)
