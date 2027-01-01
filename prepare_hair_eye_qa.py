# SPDX-License-Identifier: AGPL-3.0-only
"""Enumerate each pinned human hair source state, four native directions and
8 observer views. Report source visibility and exact catalog proof separately;
all frames are local source fixtures, not live players or inventory items.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from prepare_gags_qa import Sources,norm,PIN
from prepare_eye_qa import body,source_eye_expectation,neutral_source_clear,COORDS
from prepare_mannequin_qa import FACE,HAIR,EYES,SKIN,DIRECTIONS,layer,layer_order,semantic
from asset_utils import fingerprint


def prepare(assets,repo,output,batch_size=72,resume=False):
    if output.exists() and not resume:raise FileExistsError(output)
    if not 1<=batch_size<=256:raise ValueError('batch size must be 1..256 hair states')
    src=Sources(assets,repo);states=[];excluded=[]
    for icon in (FACE,HAIR):
        _,sheet,_=src.sheet(icon)
        for state,frames in sheet.items():
            if icon==FACE and not state.startswith('hair_'):continue
            if not state or len(frames)!=4 or [d for d,_ in frames]!=[1,2,3,4]:
                excluded.append({'icon':icon,'state':state,'frame_count':len(frames),'reason':'unnamed/noncardinal preview, not named worn hair'})
                continue
            states.append((icon,state))
    source_rows=sorted(body()+[],key=layer_order)
    root_rows=[(icon,state,tint,[src.tile(icon,state,d)[0] for d in range(4)]) for icon,state,tint in source_rows]
    output.mkdir(parents=True,exist_ok=resume)
    batches=[]
    for start in range(0,len(states),batch_size):
        target=output/f'batch-{len(batches):04}'
        if target.exists():
            if not resume:raise FileExistsError(target)
            saved=json.loads((target/'mannequin-input.json').read_text(encoding='utf-8'))
            data=(target/'mannequin-input.bin').read_bytes();cases=saved['cases']
            wanted=[(f'eyeqa-hair-{i:04}-{DIRECTIONS[d]}',icon,state) for i,(icon,state) in enumerate(states[start:start+batch_size],start) for d in range(4)]
            actual=[(c['id'],c['hair_icon'],c['hair_state']) for c in cases]
            if saved.get('pin')!=PIN or actual!=wanted or hashlib.sha256(data).hexdigest()!=saved['input_sha256'] or saved['view_count']!=len(cases)*8:
                raise ValueError(f'Existing batch differs from exact audit plan: {target}')
            batches.append({'directory':target.name,'states':len(cases)//4,'cases':len(cases),'views':len(cases)*8,'sha256':saved['input_sha256']})
            print('Verified resume',target.name,flush=True)
            continue
        payload=bytearray();cases=[]
        for i,(icon,state) in enumerate(states[start:start+batch_size],start):
            frames=[src.tile(icon,state,d)[0] for d in range(4)]
            # Both independent real native iris hues distinguish the correct
            # observed iris from a generic front-only artistic counterpart.
            rows=root_rows+[(icon,state,0xff48bce8,frames)]
            for direction in range(4):
                label=f'eyeqa-hair-{i:04}-{DIRECTIONS[direction]}';b=label.encode('ascii');pieces=[];layers=[];omitted=[]
                for path,part,tint,art in rows:
                    image=art[direction];_,sha=src.tile(path,part,direction);w,h=image.size
                    record={'icon':path,'state':part,'direction':direction,'phase':0,'hash':f'{fingerprint(image):016x}',
                            'tint':f'{tint:08x}','role':semantic(path,part)[0],'sha256':sha,'size':[w,h]}
                    if not image.getchannel('A').getbbox():omitted.append(record);continue
                    pieces.append(struct.pack('<HHIQ',w,h,tint,fingerprint(image))+norm(image.tobytes()));layers.append(record)
                payload.extend(struct.pack('<HBBBB',len(b),direction,1,0,len(pieces)));payload.extend(b);payload.extend(b''.join(pieces))
                # Raw coverage of the separate native hair source, all actual
                # directions, not inferred from receiving its opposite side.
                alpha={}
                for eye,coords in COORDS.items():
                    alpha[eye]={DIRECTIONS[d]:{'center':frames[d].getpixel(xy)[3],
                        'zone':max(frames[d].getpixel((x,y))[3] for x in range(xy[0]-1,xy[0]+2) for y in range(xy[1]-1,xy[1]+2))} for d,xy in coords.items()}
                cases.append({'id':label,'fixture':f'eyeqa-hair-{i:04}','native_direction':DIRECTIONS[direction],
                    'elevations':1,'require_model':False,'policy':'eyeqa','layers':layers,'omitted_blank':omitted,
                    'expected_eyes':source_eye_expectation(rows,direction),'head_tint':f'{SKIN:08x}',
                    'synthetic_style':True,'neutral_source_clear':neutral_source_clear(rows,direction),
                    'hair_icon':icon,'hair_state':state,'native_hair_hash':f'{fingerprint(frames[direction]):016x}',
                    'hair_center_alpha':alpha})
        target.mkdir()
        data=struct.pack('<4sI',b'MNQ1',len(cases))+payload
        manifest={'schema':1,'description':'Pinned full human hair-state eye audit, not live game','pin':PIN,
            'cases':cases,'view_count':len(cases)*8,'input_sha256':hashlib.sha256(data).hexdigest(),'profile_counts':{},'profile_audit':[]}
        (target/'mannequin-input.bin').write_bytes(data)
        (target/'mannequin-input.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
        batches.append({'directory':target.name,'states':len(cases)//4,'cases':len(cases),'views':len(cases)*8,'sha256':manifest['input_sha256']})
    summary={'pin':PIN,'hair_source_states':len(states),'native_cases':len(states)*4,'observer_views':len(states)*32,'batches':batches,'excluded_source_states':excluded}
    (output/'audit-plan.json').write_text(json.dumps(summary,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(summary,indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('assets',type=Path);p.add_argument('repo',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--batch-size',type=int,default=72);p.add_argument('--resume',action='store_true');a=p.parse_args();prepare(a.assets,a.repo,a.output,a.batch_size,a.resume)
