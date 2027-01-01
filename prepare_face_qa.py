# SPDX-License-Identifier: AGPL-3.0-only
"""Independent actual pinned humanoid base-face acceptance fixtures.

Observed skin/eye/lips/beard color is source art + native tint. The nose and
neutral mouth line are artistic geometry, never claimed as hidden native
expression or additional source eyes. Actual covers are source-space alpha.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from prepare_gags_qa import Sources,norm,PIN
from prepare_eye_qa import body,source_eye_expectation,neutral_source_clear,GLASSES,BANDAGE,HATS,MASK,FACE,HAIR,EYES,MOD,SECURITY,modsuit,layer,lid_tint,SKIN,GREEN,CYAN,DIRECTIONS
from prepare_mannequin_qa import layer_order,semantic
from asset_utils import fingerprint


def plan():
    pale=0xffc4d8ec;dark=0xff463423;blond=0xff48bce8
    normal=body('m',GREEN,CYAN,SKIN)
    female=body('f',0xff14293b,0xff14293b,pale)
    red_uniform=[layer(SECURITY,'rsecurity')]
    armor=[layer('icons/mob/clothing/suits/armor.dmi','armor_sec')]
    flashlight=layer('icons/mob/inhands/items/devices_lefthand.dmi','flashlight')
    guitar=layer('icons/mob/inhands/equipment/instruments_lefthand.dmi','guitar')
    return [
        ('male',normal),('female-pale',female),('dark-male',body('m',0xffbf7438,0xffbf7438,dark)),
        ('dark-female',body('f',0xff1c3148,0xff1c3148,dark)),
        ('heterochromia-uniform',normal+red_uniform),('left-only',body('m',GREEN,None)),
        ('right-only',body('f',None,CYAN)),('no-irises',body('m',None,None)),
        ('derived-dead',body('m',lid_tint(SKIN),lid_tint(SKIN))),
        ('left-blink',normal+[layer(EYES,'eyes_l',SKIN)]),
        ('lipstick-red',female+[layer(FACE,'lips_lipstick',0xff2743aa)]),
        ('lipstick-upper',female+[layer(FACE,'lips_lipstick_upper',0xff2743aa)]),
        ('lipstick-lower',female+[layer(FACE,'lips_lipstick_lower',0xff2743aa)]),
        ('male-stache',normal+[layer(FACE,'facial_moustache',0xff463423)]),
        ('male-beard',normal+[layer(FACE,'facial_fullbeard',0xff463423)]),
        ('female-coffee',female+red_uniform+[layer(FACE,'hair_coffeehouse',blond)]),
        ('female-coffee-modular',female+red_uniform+[layer(HAIR,'coffee_house',blond)]),
        ('armor-blond-coffee',female+red_uniform+armor+[layer(FACE,'hair_coffeehouse',blond)]),
        ('armor-blond-modular',female+red_uniform+armor+[layer(HAIR,'coffee_house',blond)]),
        ('armor-blond-spiky',female+red_uniform+armor+[layer(FACE,'hair_spiky2',blond)]),
        ('held-clear',normal+[flashlight]),('held-alternate-cover',normal+[guitar]),
        ('hair-longest',normal+[layer(FACE,'hair_longest',blond)]),
        ('hair-bunhead2',normal+[layer(FACE,'hair_bunhead2_a1o',blond)]),
        ('hair-overeye',normal+[layer(HAIR,'long_over_eye',blond)]),
        ('hair-both-overeyes',normal+[layer(HAIR,'ponytail_both_eyes',blond)]),
        ('hair-crewcut',normal+[layer(FACE,'hair_crewcut',blond)]),
        ('eye-patch',normal+[layer(GLASSES,'eyepatch')]),
        ('opaque-glasses',normal+[layer(GLASSES,'sun_thin')]),('partial-lenses',normal+[layer(GLASSES,'meson')]),
        ('partial-regular-glasses',normal+[layer(GLASSES,'glasses_regular')]),
        ('gas-mask',normal+[layer(MASK,'gas_mask')]),('breath-mask',normal+[layer(MASK,'breath')]),
        ('head-bandage',normal+[layer(BANDAGE,'head1')]),
        ('guard-closed',normal+[layer(HATS,'helmet')]),('guard-open',normal+[layer(HATS,'helmet-novisor')]),
        ('swat-closed',normal+[layer(HATS,'swat')]),('roman-open',normal+[layer(HATS,'roman')]),
        ('MOD-sealed',normal+red_uniform+modsuit('security',True)),('MOD-open',normal+red_uniform+modsuit('security',False)),
        ('MOD-visor',normal+[layer(MOD,'security-helmet'),layer(MOD,'security-helmet-visor')]),
    ]


def prepare(assets,repo,output):
    if output.exists():raise FileExistsError(output)
    src=Sources(assets,repo);payload=bytearray();cases=[]
    for name,rows in plan():
        rows=sorted(rows,key=layer_order);sources=[(icon,state,tint,[src.tile(icon,state,d)[0] for d in range(4)]) for icon,state,tint in rows]
        for direction in range(4):
            label=f'eyeqa-face-{name.lower()}-{DIRECTIONS[direction]}';b=label.encode('ascii');pieces=[];layers=[];omitted=[]
            coverage=[];lip_marks=[];skin_reference=None;head_alpha=None
            for icon,state,tint,arts in sources:
                art=arts[direction];_,sha=src.tile(icon,state,direction);w,h=art.size
                record={'icon':icon,'state':state,'direction':direction,'phase':0,'hash':f'{fingerprint(art):016x}',
                        'tint':f'{tint:08x}','role':semantic(icon,state)[0],'sha256':sha,'size':[w,h]}
                if not art.getchannel('A').getbbox():omitted.append(record);continue
                if record['role']=='Body' and 'head' in state:
                    head_alpha=art.getchannel('A')
                    center={0:15,2:18,3:13}.get(direction)
                    if center is not None:
                        skin_reference={str(y):[(int(v)*((tint>>(8*k))&255)+127)//255 for k,v in enumerate(art.getpixel((center,y)))] for y in (7,8)}
                if record['role'] in ('Lips','FacialHair'):
                    for y in range(min(h,12)):
                        for x in range(max(0,9),min(w,23)):
                            raw=art.getpixel((x,y));c=[(int(v)*((tint>>(8*k))&255)+127)//255 for k,v in enumerate(raw)]
                            if c[3]>=255:lip_marks.append({'x':x,'y':y,'rgba':c,'role':record['role'],'source_head_alpha':head_alpha.getpixel((x,y)) if head_alpha is not None else 0})
                pieces.append(struct.pack('<HHIQ',w,h,tint,fingerprint(art))+norm(art.tobytes()));layers.append(record)
                # Independent native source alpha windows surrounding canonical
                # source face positions in S/E/W. Include exact received
                # layers only, and retain raw per-frame bytes for audit.
                if record['role']!='Body' and not (icon==EYES and state in ('eyes_l','eyes_r')):
                    detail={}
                    for side in (0,2,3):
                        center={0:15,2:18,3:13}[side]
                        detail[DIRECTIONS[side]]={'window':[[arts[side].getpixel((x,y))[3] for x in range(center-2,center+3)] for y in range(4,10)],'x':center-2,'y':4}
                    coverage.append({'icon':icon,'state':state,'role':record['role'],'tint':record['tint'],'alpha':detail})
            payload.extend(struct.pack('<HBBBB',len(b),direction,3,0,len(pieces)));payload.extend(b);payload.extend(b''.join(pieces))
            cases.append({'id':label,'fixture':f'eyeqa-face-{name.lower()}','native_direction':DIRECTIONS[direction],
                'elevations':3,'require_model':False,'policy':'eyeqa','layers':layers,'omitted_blank':omitted,
                'expected_eyes':source_eye_expectation(sources,direction),'head_tint':next(f'{tint:08x}' for icon,state,tint,_ in sources if 'bodyparts_greyscale.dmi' in icon and 'head' in state),
                'synthetic_style':True,'neutral_source_clear':neutral_source_clear(sources,direction),'face_source_alpha':coverage,'source_visible_skin':skin_reference,'source_face_marks':lip_marks})
    data=struct.pack('<4sI',b'MNQ1',len(cases))+payload
    manifest={'schema':1,'description':'Pinned source-derived visible base face and native cover, not live game','pin':PIN,'cases':cases,
        'view_count':len(cases)*24,'input_sha256':hashlib.sha256(data).hexdigest(),'profile_counts':{},'profile_audit':[]}
    output.mkdir(parents=True);(output/'mannequin-input.bin').write_bytes(data)
    (output/'mannequin-input.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    print(f'{len(cases)} actual face receipts, {len(cases)*24} observer views, SHA {manifest["input_sha256"]}')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('assets',type=Path);p.add_argument('repo',type=Path);p.add_argument('output',type=Path)
    a=p.parse_args();prepare(a.assets,a.repo,a.output)
