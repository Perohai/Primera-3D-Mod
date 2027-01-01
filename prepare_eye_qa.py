# SPDX-License-Identifier: AGPL-3.0-only
"""Create pinned actual eye-source and visible occlusion mannequin fixtures.

Source DMI art is verified against the pinned Git tree, never fetched from a
live game. Standard eyes are independent one-texel white layers; their native
display tint, not guessed screenshot colors, defines iris material. Explicit
blank/missing/occlusion and eyelid inputs do not grant a hidden eye.
"""
import argparse
import colorsys
import hashlib
import json
from pathlib import Path
import struct
from prepare_gags_qa import Sources,norm
from prepare_mannequin_qa import base,layer,layer_order,semantic,EYES,FACE,HAIR,HATS,MASK,GREEN,CYAN,SKIN,WHITE,DIRECTIONS, MOD, SECURITY, modsuit
from asset_utils import fingerprint

GLASSES='icons/mob/clothing/eyes.dmi'
BANDAGE='icons/mob/human/bandage.dmi'
COORDS={'eyes_l':{0:(14,6),2:(18,6)},'eyes_r':{0:(16,6),3:(13,6)}}

def body(sex='m',left=GREEN,right=CYAN,skin=SKIN):
    rows=[x for x in base(sex,skin=skin) if x[0]!=EYES]
    if left is not None:rows.append(layer(EYES,'eyes_l',left))
    if right is not None:rows.append(layer(EYES,'eyes_r',right))
    return rows

def lid_tint(skin):
    """Pinned `_eyes.dm`: HSL saturation and lightness multiplied by .85.
    Independent continuous conversion; GPU acceptance allows the native
    integer HSL quantization neighborhood (not generic similar brown).
    """
    rgb=[((skin>>(8*i))&255)/255 for i in range(3)]
    h,l,s=colorsys.rgb_to_hls(*rgb)
    r,g,b=colorsys.hls_to_rgb(h,l*.85,s*.85)
    return 0xff000000|round(r*255)|(round(g*255)<<8)|(round(b*255)<<16)

def specs(stylized=False):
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
    fixtures = [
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
    if stylized:
        lid=lid_tint(SKIN);dark=0xff463423;dark_lid=lid_tint(dark)
        suit=[layer(SECURITY,'security')]
        fixtures += [
            ('dark-brown',body('m',0xff14293b,0xff14293b)),
            ('same-gray',body('f',0xff696969,0xff696969)),
            ('dark-skin-blue',body('f',0xffbf7438,0xffbf7438,skin=dark)),
            ('dark-skin-brown',body('m',0xff1c3148,0xff1c3148,skin=dark)),
            ('derived-dead-m',body('m',lid,lid)),('derived-dead-f',body('f',lid,lid)),
            ('derived-dark-closed',body('m',dark_lid,dark_lid,skin=dark)),
            ('derived-left-blink',body()+[layer(EYES,'eyes_l',lid)]),
            ('derived-blink-zero',body()+[layer(EYES,'eyes_l',lid&0xffffff)]),
            ('derived-blink-partial',body()+[layer(EYES,'eyes_l',(lid&0xffffff)|0x80000000)]),
            ('derived-near-miss',body('m',(lid&0xff00ffff)|(((lid>>16&255)+12)<<16),CYAN)),
            ('medical-eyepatch',body()+[layer(GLASSES,'eyepatch_medical')]),
            ('breath-open',body()+[layer(MASK,'breath')]),
            ('security-mod-sealed',body()+suit+modsuit('security',True)),
            ('security-mod-open',body()+suit+modsuit('security',False)),
            ('security-mod-visor',body()+suit+[layer(MOD,'security-helmet'),layer(MOD,'security-helmet-visor')]),
            ('uncovered-crewcut',body()+[layer(FACE,'hair_crewcut',0xff48bce8)]),
            ('uncovered-hair-d',body('f')+[layer(FACE,'hair_d',0xff48bce8)]),
            ('near-eye-hair-a',body()+[layer(FACE,'hair_a',0xff48bce8)]),
        ]
    return fixtures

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
            px=None;occluders=[];base_rgba=None
            if visible:
                for icon,state,tint,source_art in source:
                    if not source_art[direction].getchannel('A').getbbox() or not tint>>24:continue
                    c=rgba_tint(source_art[side].getpixel((x,y)),tint)
                    if not c[3]:continue
                    if icon==EYES and state==name:
                        if c[3]==255:px=c;base_rgba=c;occluders=[]
                        elif px is not None:
                            px=[(c[k]*c[3]+px[k]*(255-c[3])+127)//255 for k in range(3)]+[255]
                    elif px is not None:
                        occluders.append({'state':state,'alpha':c[3],'rgba':c})
                        if c[3]==255:px=None
                        else:px=[(c[k]*c[3]+px[k]*(255-c[3])+127)//255 for k in range(3)]+[255]
            row[DIRECTIONS[side]]={'xy':[x,y],'rgba':px,'base_rgba':base_rgba,'occluders':occluders}
        result[name]={'observed':bool(visible),'sides':row}
    return result

def source_eye_neighborhoods(source,direction):
    # Independent actual source alpha for the 3x3 eye neighborhood. Only
    # actually received nonblank layers qualify; the eye layer itself is not
    # a cover and a body pixel is not a mask. Exact 255 covers an observed
    # synthetic glyph edge, any visible alpha covers a neutral artistic edge.
    result={}
    for eye,coords in COORDS.items():
        result[eye]={}
        for side,(x,y) in coords.items():
            any_mask=opaque_mask=0
            for icon,state,tint,frames in source:
                if not tint>>24 or not frames[direction].getchannel('A').getbbox():continue
                role=semantic(icon,state)[0]
                if role=='Body' or icon==EYES and state in COORDS:continue
                for dy in (-1,0,1):
                    for dx in (-1,0,1):
                        a=(frames[side].getpixel((x+dx,y+dy))[3]*(tint>>24)+127)//255
                        bit=1<<((dy+1)*3+dx+1)
                        if a:any_mask|=bit
                        if a==255:opaque_mask|=bit
            result[eye][DIRECTIONS[side]]={'any_alpha_mask':any_mask,'opaque_alpha_mask':opaque_mask}
    return result

def neutral_source_clear(source,direction):
    # A conservative *source-visible* predicate; no use of an eye which
    # happens to exist in the original fixture but is blank in this receipt.
    for icon,state,tint,frames in source:
        if not tint>>24 or not frames[direction].getchannel('A').getbbox():continue
        role=semantic(icon,state)[0]
        if role=='Body' or icon==EYES and state in COORDS:continue
        if role in ('Headwear','Eyes','Unknown','Overlay'):return False
        for coords in COORDS.values():
            for side,(x,y) in coords.items():
                for py in range(y-1,y+2):
                    for px in range(x-1,x+2):
                        if frames[side].getpixel((px,py))[3]:return False
    return True

def prepare(assets,repo,output,distances=False,stylized=False):
    if output.exists():raise FileExistsError(output)
    src=Sources(assets,repo);payload=bytearray();cases=[]
    for name,rows in specs(stylized):
        if distances and name not in ('male-heterochromia','female-heterochromia','same-blue','same-brown','left-only','right-only','no-irises','guard-helmet','guard-helmet-novisor','dark-brown','same-gray','dark-skin-blue','dark-skin-brown','derived-dead-m','derived-dark-closed','derived-near-miss','security-mod-sealed','security-mod-open','uncovered-crewcut','near-eye-hair-a'):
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
                          'expected_eyes':source_eye_expectation(source,direction),
                          'head_tint':next((f'{tint:08x}' for icon,state,tint,_ in source if icon.endswith('bodyparts_greyscale.dmi') and 'head' in state),None),
                          'synthetic_style':stylized, 'neutral_source_clear':neutral_source_clear(source,direction),
                          'eye_neighborhoods':source_eye_neighborhoods(source,direction)})
    data=struct.pack('<4sI',b'MNQ1',len(cases))+payload
    manifest={'schema':1,'description':'Pinned source-derived ordinary iris, occlusion and blink; not live game',
              'cases':cases,'view_count':len(cases)*24,'input_sha256':hashlib.sha256(data).hexdigest(),
              'profile_counts':{},'profile_audit':[]}
    output.mkdir(parents=True);(output/'mannequin-input.bin').write_bytes(data)
    (output/'mannequin-input.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    print(f'{len(cases)} native eye fixtures, {len(cases)*24} observer views, SHA {manifest["input_sha256"]}')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('assets_root',type=Path);p.add_argument('pinned_git_repo',type=Path);p.add_argument('output',type=Path);p.add_argument('--distances',action='store_true');p.add_argument('--stylized',action='store_true')
    a=p.parse_args();prepare(a.assets_root,a.pinned_git_repo,a.output,a.distances,a.stylized)
