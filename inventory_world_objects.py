# SPDX-License-Identifier: AGPL-3.0-only
"""Pinned station map placement proxy. Counts map tiles, not raw image frames.

Reads only an identified Git revision using git show. No DM compilation, map
changes, runtime inspection or claims about played-map frequency. Eight
selectable configs and two separately tagged historical/variant maps.
"""
import argparse
import collections
import json
import re
import subprocess
from pathlib import Path

PIN='756b2da5568a2cc42aa68a8c1c3b505f83e68a93'
CONFIGS=('cyberiad','deltastation','icebox','kilostation','metastation',
         'nebulastation','tramstation','wawastation')
EXTRA=('CatwalkStation/CatwalkStation_2023.dmm','CyberiadOvermap/CyberiadOvermap.dmm')

def blob(repo,pin,path):
    result=subprocess.check_output(['git','-C',str(repo),'show',pin+':'+path])
    return result.decode('utf-8-sig')

def atom_parts(body):
    """Split top-level commas, not quoted/variable-list content."""
    out=[]; start=0; curly=rounds=square=0; quote=None; escape=False
    for i,c in enumerate(body):
        if quote:
            if escape:escape=False
            elif c=='\\':escape=True
            elif c==quote:quote=None
            continue
        if c in "'\"":quote=c
        elif c=='{':curly+=1
        elif c=='}':curly-=1
        elif c=='(':rounds+=1
        elif c==')':rounds-=1
        elif c=='[':square+=1
        elif c==']':square-=1
        elif c==',' and curly==rounds==square==0:
            out.append(body[start:i].strip());start=i+1
    if quote or curly or rounds or square:raise ValueError('Unbalanced map atom definition')
    out.append(body[start:].strip())
    return out

def map_count(source):
    start=re.search(r'^\(\d+,\d+,\d+\)\s*=\s*\{"',source,re.M)
    if not start:raise ValueError('No TGM/DMM grid')
    defs,grid=source[:start.start()],source[start.start():]
    keys=list(re.finditer(r'^"([A-Za-z]+)"\s*=\s*\(',defs,re.M))
    if not keys:raise ValueError('No DMM dictionary')
    width=len(keys[0][1]); registry={}
    for i,k in enumerate(keys):
        if len(k[1])!=width or k[1] in registry:raise ValueError('Invalid dictionary keys')
        value=defs[k.end():keys[i+1].start() if i+1<len(keys) else len(defs)].strip()
        if not value.endswith(')'):raise ValueError('Unclosed dictionary entry '+k[1])
        objects=[]
        for atom in atom_parts(value[:-1]):
            p=re.match(r'^(/obj(?:/[\w-]+)+)\s*(?:\{|$)',atom)
            if not p:continue
            icon=re.search(r"\bicon\s*=\s*'([^']+)'",atom)
            state=re.search(r'\bicon_state\s*=\s*"([^"]*)"',atom)
            objects.append((p[1],icon[1] if icon else '',state[1] if state else None))
        registry[k[1]]=objects
    tiles=collections.Counter()
    end=0
    for block in re.finditer(r'^\(\d+,\d+,\d+\)\s*=\s*\{"(.*?)"\}',grid,re.M|re.S):
        if grid[end:block.start()].strip() or not block[1].strip():
            raise ValueError('Unexpected or empty grid block')
        end=block.end()
        for line in block[1].strip().splitlines():
            line=line.strip()
            if not line or len(line)%width:raise ValueError('Incomplete map tile key')
            for i in range(0,len(line),width):tiles[line[i:i+width]]+=1
    if grid[end:].strip():raise ValueError('Unparsed map grid suffix')
    if not tiles or set(tiles)-set(registry):raise ValueError('Unresolved map tile keys')
    placements=collections.Counter()
    for key,count in tiles.items():
        for item in registry[key]:placements[item]+=count
    return placements,sum(tiles.values()),len(registry)

def run(repo,pin,output):
    if pin!=PIN:raise ValueError('Only the reviewed Primera commit is supported')
    if output.exists():raise FileExistsError(output)
    paths=[]
    for cfg in CONFIGS:
        data=json.loads(blob(repo,pin,'_maps/map_jsons/'+cfg+'.json'))
        files=data['map_file'];files=[files] if isinstance(files,str) else files
        if len(files)!=1:raise ValueError('Expected one pinned file per station: '+cfg)
        paths.append((cfg,'_maps/'+data['map_path']+'/'+files[0],True))
    for f in EXTRA:paths.append((Path(f).stem,'_maps/map_files/'+f,False))
    if len({p for _,p,_ in paths})!=len(paths):raise ValueError('Duplicate map path')
    result={}; aggregate=collections.defaultdict(lambda:[0,0,0,0,0])
    categories=collections.Counter();scoped=collections.Counter()
    for name,path,selected in paths:
        items,tiles,defs=map_count(blob(repo,pin,path))
        metadata={'path':path,'selectable_config':selected,'tiles':tiles,'dictionary_entries':defs,
                  'objects':sum(items.values()),'items':[[*k,n] for k,n in sorted(items.items(),key=lambda r:(r[0][0],r[0][1],str(r[0][2])))]}
        result[name]=metadata; per=collections.Counter()
        for (dm,icon,state),count in items.items():
            cat=dm.split('/')[2]
            categories[cat]+=count
            if selected:scoped[cat]+=count
            per[dm]+=count
            if icon or state is not None:aggregate[dm][4]+=count
        for dm,count in per.items():
            aggregate[dm][0]+=count;aggregate[dm][1]+=1
            if selected:aggregate[dm][2]+=count;aggregate[dm][3]+=1
        print(name,'selectable' if selected else 'extra variant',tiles,metadata['objects'],len(per),flush=True)
    output.mkdir(parents=True)
    (output/'map-placements.json').write_text(json.dumps({'pin':pin,'maps':result,'all_categories':dict(categories),'selectable_categories':dict(scoped)},indent=1)+'\n',encoding='utf8')
    rows=[{'dm_path':dm,'placed_10':n[0],'maps_10':n[1],'placed_selectable_8':n[2],
           'maps_selectable_8':n[3],'explicit_visual_override_10':n[4]}
          for dm,n in sorted(aggregate.items(),key=lambda r:(-r[1][2],-r[1][0],r[0]))]
    (output/'map-type-counts.json').write_text(json.dumps({'pin':pin,'map_set':list(result),'rows':rows},indent=1)+'\n',encoding='utf8')
    print('All categories',dict(categories),'selectable',dict(scoped), 'distinct paths',len(rows),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--repo',type=Path,required=True)
    p.add_argument('--pin',default=PIN)
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args();run(a.repo,a.pin,a.output)
