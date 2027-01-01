# SPDX-License-Identifier: AGPL-3.0-only
"""Verify prioritized model candidates against exact local DMI and MDL1.

The candidate roster supplies *verified* DM declaration/state provenance.
This tool verifies the actual visible frames and both renderer indexes; it
never guesses a DM runtime state, and absence of an index is not itself a
claim of missing 3D. A separate reviewed presentation_status records whether
a direct plane, legacy primitive, shared alias, dynamic art or real billboard
is involved. Map placement counts are a pinned-file proxy, not live usage.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import struct
from inventory_world_objects import CONFIGS, EXTRA, PIN
from compile_structures import read_sheet
from asset_utils import fingerprint
from structure_meshes import HINT, FACE

def resources(mod):
    data=(mod/'structures.generated.bin').read_bytes()
    if len(data)<12:raise ValueError('Missing MDL1 header')
    magic,n,faces=struct.unpack_from('<4sII',data)
    if magic!=b'MDL1' or not n or len(data)!=12+n*HINT.size+faces*FACE.size:raise ValueError('Corrupted MDL1')
    hints={}
    for i in range(n):
        h,first,count,w,height,facing,kind,flags,priority,turn=HINT.unpack_from(data,12+i*HINT.size)
        if not count or first+count>faces:raise ValueError('Invalid MDL1 face range')
        if (h,w,height) in hints:raise ValueError('Duplicate MDL1 entry')
        hints[h,w,height]={'kind':kind,'faces':count,'facing':facing,'flags':flags,'priority':priority,'turnable':bool(turn)}
    raw=(mod/'geometry.generated.h').read_bytes()
    _,sep,tail=raw.decode('ascii').partition('geometryHints[] = {')
    block,close,_=tail.partition('};')
    if not sep or not close:raise ValueError('Invalid geometry hints')
    legacy={int(h,16):{'kind':int(k),'axis':int(a)} for h,k,a in re.findall(r'\{0x([0-9a-f]+)ull,(\d+),(\d+)\}',block)}
    if not legacy or len(legacy)!=block.count('{'):raise ValueError('Missing or duplicate geometry hints')
    return hints,legacy,{'mdl_sha256':hashlib.sha256(data).hexdigest(),'mdl_entries':n,'mdl_faces':faces,
                         'legacy_sha256':hashlib.sha256(raw).hexdigest(),'legacy_entries':len(legacy)}

def verify(mod,assets,roster,map_summary,output):
    if output.exists():raise FileExistsError(output)
    candidates=json.loads(roster.read_text(encoding='utf8'))
    if not isinstance(candidates,dict) or candidates.get('pin')!=PIN or not candidates.get('rows'):
        raise ValueError('Missing pinned candidate roster')
    candidates=candidates['rows']
    maps=json.loads(map_summary.read_text(encoding='utf8'))
    if maps['pin']!=PIN:raise ValueError('Map pin mismatch')
    if maps['map_set']!=[*CONFIGS, *(Path(f).stem for f in EXTRA)]:raise ValueError('Map set mismatch')
    map_counts={r['dm_path']:r for r in maps['rows']}
    if not map_counts or len(map_counts)!=len(maps['rows']):raise ValueError('Invalid map rows')
    mdl,legacy,resource_info=resources(mod)
    cache={}
    source_sha={}
    out=[];seen=set()
    for row in candidates:
        family,dm,icon,state=(row[k] for k in ('family','dm_path','icon','state'))
        token=family,dm,icon,state
        if token in seen:raise ValueError(f'Duplicate candidate {token}')
        seen.add(token)
        if not dm.startswith('/obj/'):raise ValueError(f'Not a world object: {dm}')
        if not row.get('source_provenance'):raise ValueError(f'Missing verified DM source: {dm}')
        if not row.get('presentation_status'):raise ValueError(f'Missing reviewed runtime status: {dm}')
        loc=(assets/icon).resolve()
        if not loc.is_relative_to(assets.resolve()) or loc.suffix!='.dmi' or not loc.is_file():raise ValueError(f'Invalid source DMI: {icon}')
        if icon not in source_sha:source_sha[icon]=hashlib.sha256(loc.read_bytes()).hexdigest()
        if source_sha[icon]!=row.get('source_sha256'):
            raise ValueError(f'Source SHA mismatch: {icon}')
        if icon not in cache:cache[icon]=read_sheet(loc)
        image,states=cache[icon]
        if state not in states:raise ValueError(f'No exact state: {icon}#{state}')
        frames={}
        for direction,box in states[state]:
            frame=image.crop(box)
            if frame.getchannel('A').getextrema()[1]<=8:continue
            h=fingerprint(frame);w,height=frame.size;key=(h,w,height)
            if key not in frames:
                frames[key]={'hash':f'{h:016x}','size':[w,height],'directions':[],
                            'mdl':mdl.get(key),'legacy':legacy.get(h)}
            frames[key]['directions'].append(direction)
        if not frames:raise ValueError(f'No visible exact frames: {icon}#{state}')
        m=map_counts.get(dm,{})
        row=dict(row)
        row['map_occurrences_8']=m.get('placed_selectable_8',0)
        row['map_occurrences_10']=m.get('placed_10',0)
        row['maps_8']=m.get('maps_selectable_8',0)
        row['maps_10']=m.get('maps_10',0)
        row['explicit_visual_override_10']=m.get('explicit_visual_override_10',0)
        covered=set(row.get('mapped_paths',[]))|{dm}
        row['covered_path_occurrences_8']=sum(map_counts.get(p,{}).get('placed_selectable_8',0) for p in covered)
        row['covered_path_occurrences_10']=sum(map_counts.get(p,{}).get('placed_10',0) for p in covered)
        row['source_sha256']=source_sha[icon]
        row['verified_frames']=list(frames.values())
        row['binding_summary']=dict(Counter('mdl' if f['mdl'] else 'legacy_hint' if f['legacy'] else 'unbound' for f in frames.values()))
        out.append(row)
    output.parent.mkdir(parents=True,exist_ok=True)
    result={'pin':PIN,'resources':resource_info,'families':len({r['family'] for r in out}),
            'distinct_type_paths':len({r['dm_path'] for r in out}),'source_state_rows':len(out),
            'rows':out}
    output.write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
    print('Verified',result['families'],'proposed families;',result['distinct_type_paths'],'type paths;',len(out),'exact source-state rows')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('mod','assets','roster','map-summary','output'):p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args();verify(a.mod,a.assets,a.roster,a.map_summary,a.output)
