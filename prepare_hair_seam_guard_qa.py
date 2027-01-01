# SPDX-License-Identifier: AGPL-3.0-only
"""Exact pinned hair promotion guard fixtures: recolor invariance and
multiple/covered/shifted/transparent source refusal. Only shifted placement
is explicitly synthetic; every rendered layer is actual pinned native art.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from prepare_gags_qa import Sources,norm,PIN
from prepare_eye_qa import body,source_eye_expectation,neutral_source_clear,FACE,HAIR,HATS,layer
from prepare_mannequin_qa import semantic,layer_order,DIRECTIONS,SKIN
from asset_utils import fingerprint


def prepare(assets,repo,output):
    if output.exists():raise FileExistsError(output)
    src=Sources(assets,repo);normal=body();blue=0xffe07824;brown=0xff284573;black=0xff242424;blond=0xff48bce8
    casespec=[
        ('crewcut-blue',FACE,'hair_crewcut',blue,[],True),('crewcut-dark',FACE,'hair_crewcut',black,[],True),
        ('coffeehouse-brown',FACE,'hair_coffeehouse',brown,[],True),('coffee-modular-dark',HAIR,'coffee_house',black,[],True),
        ('trimmed-blue',FACE,'hair_trimmed',blue,[],True),
        ('held-clear-profile',FACE,'hair_crewcut',blond,[layer('icons/mob/inhands/items/devices_lefthand.dmi','flashlight')],'profile'),
        ('negative-held-overlap',FACE,'hair_crewcut',blond,[layer('icons/mob/inhands/equipment/instruments_lefthand.dmi','guitar')],False),
        ('negative-double',FACE,'hair_crewcut',blond,[layer(FACE,'hair_a',brown)],False),
        ('negative-duplicate',FACE,'hair_coffeehouse',blond,[layer(FACE,'hair_coffeehouse',brown)],False),
        ('negative-helmet',FACE,'hair_crewcut',blond,[layer(HATS,'helmet')],False),
        ('negative-shift',FACE,'hair_crewcut',blond,[],False),
        ('negative-alpha',FACE,'hair_crewcut',blond&0xffffff|0x80000000,[],False),
        ('negative-flat-dreads',FACE,'hair_dreads',blond,[],False),
        ('negative-unapproved-baum',HAIR,'hair_baum',blond,[],False),
    ];payload=bytearray();cases=[]
    for name,icon,state,tint,extra,positive in casespec:
        layers=sorted(normal+[layer(icon,state,tint)]+extra,key=layer_order)
        assembled=[(p,s,c,[src.tile(p,s,d)[0] for d in range(4)]) for p,s,c in layers]
        for d,side in enumerate(DIRECTIONS):
            label=f'eyeqa-hair-guard-{name}-{side}';key=label.encode('ascii');chunks=[];records=[];omitted=[]
            for p,s,c,arts in assembled:
                art=arts[d];_,sha=src.tile(p,s,d);w,h=art.size
                rec={'icon':p,'state':s,'direction':d,'phase':0,'hash':f'{fingerprint(art):016x}','tint':f'{c:08x}',
                     'role':semantic(p,s)[0],'sha256':sha,'size':[w,h]}
                if not art.getchannel('A').getbbox():omitted.append(rec);continue
                records.append(rec);chunks.append(struct.pack('<HHIQ',w,h,c,fingerprint(art))+norm(art.tobytes()))
            payload.extend(struct.pack('<HBBBB',len(key),d,1,0,len(chunks)));payload.extend(key);payload.extend(b''.join(chunks))
            cases.append({'id':label,'fixture':f'eyeqa-hair-guard-{name}','native_direction':side,'elevations':1,'require_model':False,'policy':'eyeqa',
                          'layers':records,'omitted_blank':omitted,'expected_eyes':source_eye_expectation(assembled,d),'head_tint':f'{SKIN:08x}',
                          'synthetic_style':True,'neutral_source_clear':neutral_source_clear(assembled,d),'hair_icon':icon,'hair_state':state,
                          'hair_tint':f'{tint:08x}','expect_new_shape':(d in (2,3) if positive=='profile' else positive),'guard_shape_case':True,'shifted_source':name=='negative-shift'})
    data=struct.pack('<4sI',b'MNQ1',len(cases))+payload;sha=hashlib.sha256(data).hexdigest()
    output.mkdir(parents=True);(output/'mannequin-input.bin').write_bytes(data)
    manifest={'schema':1,'description':'Pinned exact hair source promotion guards, shifted placement explicitly synthetic','pin':PIN,'cases':cases,'view_count':len(cases)*8,'input_sha256':sha,'profile_counts':{},'profile_audit':[]}
    (output/'mannequin-input.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8');print(len(cases),'native receipts',len(cases)*8,'views',sha)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('assets',type=Path);p.add_argument('repo',type=Path);p.add_argument('output',type=Path);a=p.parse_args();prepare(a.assets,a.repo,a.output)
