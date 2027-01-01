# SPDX-License-Identifier: AGPL-3.0-only
"""Create a reproducible three-elevation hair seam acceptance subset from
actual hash-checked 526-state source audit binaries. No authored hair art is
added. Keep high ranked review candidates plus exact user-relevant and
short/long/flat/intentional-occlusion controls.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import struct

CONTROLS={'hair_coffeehouse','coffee_house','hair_crewcut','hair_a','hair_d','hair_spiky2',
    'hair_longovereye','long_over_eye','hair_dreads','hair_rockstar','hair_bunhead2_a1o','hair_ponytail5_a1',
    'hair_baum','hair_volaju','volaju','hair_stride','stride','hair_bobcurl','bobcurl','hair_bob2','bob2',
    'hair_ombre','ombre','messy_chop','manime','hair_messy_chop','hair_manime',
    'hair_cottonalt','hair_cotton','hair_long2','hair_long3',
    'hair_medfade','hair_highfade','hair_buzzcut','hair_trimmed','hair_bowlcut_over_eyes','hair_poofy',
    'hair_bedheadv4','hair_bigflattop','hair_lowfade','hair_nofade'}


def prepare(inputs,review,output,ranked=12):
    if output.exists():raise FileExistsError(output)
    if ranked<0:raise ValueError('Invalid ranked count')
    plan=json.loads((inputs/'audit-plan.json').read_text(encoding='utf-8'))
    with review.open(newline='',encoding='utf-8') as f:
        rows=list(csv.DictReader(f))
    top=[]
    for r in sorted(rows,key=lambda x:-float(x['score'])):
        if not r['reasons']:continue
        key=r['icon'],r['state']
        if key not in top:top.append(key)
        if len(top)>=ranked:break
    selected=[];found=set();payload=bytearray();counts=[]
    for batch in plan['batches']:
        folder=inputs/batch['directory'];data=(folder/'mannequin-input.bin').read_bytes();m=json.loads((folder/'mannequin-input.json').read_text(encoding='utf-8'))
        if hashlib.sha256(data).hexdigest()!=m['input_sha256'] or data[:4]!=b'MNQ1':raise ValueError('Source audit input SHA mismatch')
        at=8
        for c in m['cases']:
            start=at;length,native,elev,policy,n=struct.unpack_from('<HBBBB',data,at);at+=6
            name=data[at:at+length].decode('ascii');at+=length
            if name!=c['id']:raise ValueError('Manifest actor mismatch')
            for _ in range(n):
                w,h,tint,raw=struct.unpack_from('<HHIQ',data,at);at+=16+w*h*4
            key=(c['hair_icon'],c['hair_state'])
            control=key[1] in CONTROLS
            if control or key in top:
                frame=bytearray(data[start:at]);frame[3]=3;payload.extend(frame)
                selected.append(dict(c,elevations=3,seam_control=control));found.add(key);counts.append(key[1])
        if at!=len(data):raise ValueError('Trailing native source bytes')
    if not {'hair_coffeehouse','coffee_house','hair_crewcut','hair_a','hair_d','hair_spiky2'}.issubset(set(counts)):
        raise ValueError('Required exact source hair controls absent')
    output.mkdir(parents=True);batch_dir=output/'batch-0000';batch_dir.mkdir()
    binary=struct.pack('<4sI',b'MNQ1',len(selected))+payload
    sha=hashlib.sha256(binary).hexdigest();(batch_dir/'mannequin-input.bin').write_bytes(binary)
    manifest={'schema':1,'description':'Exact hair source replay three elevations, selected review + positive and negative controls','pin':plan['pin'],
              'cases':selected,'view_count':len(selected)*24,'input_sha256':sha,'profile_counts':{},'profile_audit':[]}
    (batch_dir/'mannequin-input.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    out={'pin':plan['pin'],'hair_source_states':len(found),'native_cases':len(selected),'observer_views':len(selected)*24,
         'batches':[{'directory':batch_dir.name,'states':len(found),'cases':len(selected),'views':len(selected)*24,'sha256':sha}],
         'selected_source_states':[list(k) for k in sorted(found)],'ranked_source_states':[list(k) for k in top]}
    (output/'audit-plan.json').write_text(json.dumps(out,indent=2)+'\n',encoding='utf-8');print(json.dumps({k:out[k] for k in ('hair_source_states','native_cases','observer_views','batches')},indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('inputs',type=Path);p.add_argument('review',type=Path);p.add_argument('output',type=Path);p.add_argument('--ranked',type=int,default=12)
    a=p.parse_args();prepare(a.inputs,a.review,a.output,a.ranked)
