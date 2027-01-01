# SPDX-License-Identifier: AGPL-3.0-only
"""Create pinned actual eye-source and visible occlusion mannequin fixtures.

Source DMI art is verified against the pinned Git tree, never fetched from a
live game. Standard eyes are independent one-texel white layers; their native
display tint, not guessed screenshot colors, defines iris material. Explicit
blank/missing/occlusion and eyelid inputs do not grant a hidden eye.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from prepare_gags_qa import Sources,norm
from prepare_mannequin_qa import base,layer,layer_order,semantic,EYES,FACE,HAIR,HATS,MASK,GREEN,CYAN,SKIN,WHITE,DIRECTIONS
from asset_utils import fingerprint

GLASSES='icons/mob/clothing/eyes.dmi'
BANDAGE='icons/mob/human/bandage.dmi'
COORDS={'eyes_l':{0:(14,6),2:(18,6)},'eyes_r':{0:(16,6),3:(13,6)}}

def body(sex='m',left=GREEN,right=CYAN):
    rows=[x for x in base(sex) if x[0]!=EYES]
    if left is not None:rows.append(layer(EYES,'eyes_l',left))
    if right is not None:rows.append(layer(EYES,'eyes_r',right))
    return rows

def specs():
    guard=[layer('icons/mob/clothing/under/security.dmi','rsecurity'),
           layer('icons/mob/clothing/suits/armor.dmi','armor_sec'),
           layer('icons/mob/clothing/feet.dmi','jackboots_sec'),
           layer('icons/mob/clothing/hands.dmi','sec'),
           layer('icons/mob/clothing/back/backpack.dmi','backpack-security'),
           layer('modular_bandastation/aesthetics/radio/icons/mob/ears.dmi','sec_headset_right')]
    guard_states=('helmet','helmet-flight','helmet-flight-on','helmet-novisor',
                  'helmet-novisor-flight','helmet-novisor-flight-on')
    guards=[('guard-'+state,body()+[layer(HATS,state)]) for state in guard_states]
    guards += [('guard-dressed',body()+guard),
               ('guard-dressed-closed',body()+guard+[layer(HATS,'helmet')]),
               ('guard-dressed-open',body()+guard+[layer(HATS,'helmet-novisor')])]
    return [
        ('male-heterochromia',body()),('female-heterochromia',body('f')),
        ('same-blue',body('m',0xffc37337,0xffc37337)),('same-brown',body('f',0xff235785,0xff235785)),
        ('left-only',body('m',GREEN,None)),('right-only',body('f',None,CYAN)),('no-irises',body('m',None,None)),
        ('left-blink',body()+[layer(EYES,'eyes_l',SKIN)]),
        ('closed-both',body()+[layer(EYES,'eyes_l',SKIN),layer(EYES,'eyes_r',SKIN)]),
        ('blink-alpha-zero',body()+[layer(EYES,'eyes_l',SKIN&0xffffff)]),
        ('blink-partial',body()+[layer(EYES,'eyes_l',(SKIN&0xffffff)|0x80000000)]),
        ('explicit-missing',body('m',None,None)+[layer(EYES,'eyes_missing')]),
        ('regular-glasses',body()+[layer(GLASSES,'glasses_regular')]),('meson-lenses',body()+[layer(GLASSES,'meson')]),
        ('eyepatch',body()+[layer(GLASSES,'eyepatch')]),
        ('eyepatch-flipped',body()+[layer(GLASSES,'eyepatch_flipped')]),
        ('blindfold',body()+[layer(GLASSES,'blindfold')]),
        ('sunglasses',body()+[layer(GLASSES,'sun_thin')]),('unrecognized-sun',body()+[layer(GLASSES,'sun')]),
        ('gas-mask',body()+[layer(MASK,'gas_mask')]),
        ('health-hud',body()+[layer(GLASSES,'healthhud')]),
        ('hair-over-one',body()+[layer(FACE,'hair_longovereye',0xff254373)]),
        ('hair-over-both',body()+[layer(HAIR,'ponytail_both_eyes',0xff254373)]),
        ('modular-hair-one',body()+[layer(HAIR,'long_over_eye',0xff254373)]),
        ('head-bandage',body()+[layer(BANDAGE,'head1')]),
        ('swat-closed',body()+[layer(HATS,'swat')]),('roman-open',body()+[layer(HATS,'roman')]),
    ] + guards

def rgba_tint(pixel,tint):
    return [(int(v)*((tint>>(8*i))&255)+127)//255 for i,v in enumerate(pixel)]

def source_eye_expectation(source,direction):
    # Exact source-space proof independent of runtime mesh. A canonical eye
    # can be known only from a visible supplied source layer; an unobserved
    # opposite eye/other actor side is not synthesized. Later opacity is
    # evaluated only at the four canonical source texel coordinates.
    result={}
    for name,coords in COORDS.items():
        visible=any(state==name and icon==EYES and (tint>>24) and source_art[direction].getchannel('A').getbbox()
                    for icon,state,tint,source_art in source)
        row={}
        for side,(x,y) in coords.items():
            px=None;occluders=[]
            if visible:
                for icon,state,tint,source_art in source:
                    if not source_art[direction].getchannel('A').getbbox() or not tint>>24:continue
                    c=rgba_tint(source_art[side].getpixel((x,y)),tint)
                    if not c[3]:continue
                    if icon==EYES and state==name:
                        if c[3]==255:px=c
                        elif px is not None:px=[(c[k]*c[3]+px[k]*(255-c[3])+127)//255 for k in range(3)]+[255]
                    elif px is not None:
                        occluders.append({'state':state,'alpha':c[3]})
                        if c[3]==255:px=None
                        else:px=[(c[k]*c[3]+px[k]*(255-c[3])+127)//255 for k in range(3)]+[255]
            row[DIRECTIONS[side]]={'xy':[x,y],'rgba':px,'occluders':occluders}
        result[name]={'observed':bool(visible),'sides':row}
    return result

def prepare(assets,repo,output,distances=False):
    if output.exists():raise FileExistsError(output)
    src=Sources(assets,repo);payload=bytearray();cases=[]
    for name,rows in specs():
        if distances and name not in ('male-heterochromia','female-heterochromia','same-blue','same-brown','left-only','right-only','no-irises','guard-helmet','guard-helmet-novisor'):
            continue
        source=[]
        for icon,state,tint in sorted(rows,key=layer_order):
            frames=[];sha=None
            for d in range(4):
                im,sha=src.tile(icon,state,d);frames.append(im.convert('RGBA'))
            source.append((icon,state,tint,frames))
        for direction in range(4):
            label=f'eyeqa-{name}-{DIRECTIONS[direction]}';b=label.encode('ascii');pieces=[];layers=[];omitted=[]
            for icon,state,tint,frames in source:
                art=frames[direction];_,sha=src.tile(icon,state,direction);w,h=art.size
                record={'icon':icon,'state':state,'direction':direction,'phase':0,'hash':f'{fingerprint(art):016x}',
                        'tint':f'{tint:08x}','role':semantic(icon,state)[0],'sha256':sha,'size':[w,h]}
                if not art.getchannel('A').getbbox():omitted.append(record);continue
                pieces.append(struct.pack('<HHIQ',w,h,tint,fingerprint(art))+norm(art.tobytes()));layers.append(record)
            payload.extend(struct.pack('<HBBBB',len(b),direction,3,0,len(pieces)));payload.extend(b);payload.extend(b''.join(pieces))
            cases.append({'id':label,'fixture':'eyeqa-'+name,'native_direction':DIRECTIONS[direction],
                          'elevations':3,'require_model':False,'policy':'eyeqa','layers':layers,'omitted_blank':omitted,
                          'expected_eyes':source_eye_expectation(source,direction)})
    data=struct.pack('<4sI',b'MNQ1',len(cases))+payload
    manifest={'schema':1,'description':'Pinned source-derived ordinary iris, occlusion and blink; not live game',
              'cases':cases,'view_count':len(cases)*24,'input_sha256':hashlib.sha256(data).hexdigest(),
              'profile_counts':{},'profile_audit':[]}
    output.mkdir(parents=True);(output/'mannequin-input.bin').write_bytes(data)
    (output/'mannequin-input.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    print(f'{len(cases)} native eye fixtures, {len(cases)*24} observer views, SHA {manifest["input_sha256"]}')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('assets_root',type=Path);p.add_argument('pinned_git_repo',type=Path);p.add_argument('output',type=Path);p.add_argument('--distances',action='store_true')
    a=p.parse_args();prepare(a.assets_root,a.pinned_git_repo,a.output,a.distances)
