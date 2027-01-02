# SPDX-License-Identifier: AGPL-3.0-only
"""Audit actual opaque GAGS palette source profiles for material reachability.

This is independent of palette matching, D3D9 and gameplay. Every approved or
deferred PILOT source is composed with pinned real DM bindings, JSON order and
DMI frames; actual female crop is enumerated only for applicable items.
Missing UV reach is NOT equivalent to measured raster loss. The separate
off-native-body and completely omitted-component counts help triage shapes.
"""
import argparse
from collections import Counter, defaultdict
import csv
import os
from pathlib import Path
import subprocess
import tempfile

from compile_clothing_presets import fit_source_guard
from gags_source_recipes import (PILOT, REGISTRY_PIN, RIVAL_STATES, item_fit, load_sources)
import gags_source_recipes
from prepare_assistant_stage_qa import fitted_frames, static_frames
from prepare_gags_qa import Sources
from prepare_mannequin_qa import base

HERE=Path(__file__).resolve().parent
CUTS={'Tee':1, 'Shirt':2, 'Jacket':3, 'Labcoat':4, 'Trousers':5, 'Gloves':6,
      'Boots':7, 'Uniform':8, 'Skirt':9, 'OversizedShoes':10, 'BalloonUniform':11, 'LinkedFootwear':12, 'DrapedCoat':13}
# Distinct known visible pigments for the audit; profile geometry uses alpha,
# not this palette. No runtime authority comes from the selected colors.
PALETTES=('#65b8e5','#b3b3b4','#d59235','#452d81','#cfdd98','#793d51','#a17f42','#2d5391')


def component_count(opaque, missing):
    pending=set(opaque)
    lost=0
    while pending:
        start=pending.pop()
        stack=[start]
        component={start}
        while stack:
            i=stack.pop()
            neighbors=[]
            if i%32: neighbors.append(i-1)
            if i%32<31: neighbors.append(i+1)
            if i>=32: neighbors.append(i-32)
            if i<992: neighbors.append(i+32)
            for u in neighbors:
                if u in pending:
                    pending.remove(u)
                    component.add(u)
                    stack.append(u)
        lost+=component<=missing
    return lost


def read_tsv(path):
    with path.open(encoding='utf-8',newline='') as stream:
        return list(csv.DictReader(stream,delimiter='\t'))


def source_cases(assets):
    registry,payload,digest=load_sources(assets)
    if digest!=REGISTRY_PIN or not fit_source_guard(assets):
        raise ValueError('Pinned complete source configuration or fit proof unavailable')
    src=Sources(assets,assets)
    reviewed={key:(v,'pilot') for key,v in PILOT.items()}
    deferred=getattr(gags_source_recipes,'DEFERRED_ITEMS',{})
    reviewed.update({key:(v,'deferred') for key,v in deferred.items()})
    reviewed.update({key:(PILOT[value],'rival-only') for key,value in RIVAL_STATES.items()})
    cases={}
    for (config,state),(spec,policy) in sorted(reviewed.items()):
        role,cut,item=spec
        sheet,json_path=registry[config]
        nodes=payload[json_path][state]
        n=max((i for node in nodes for i in node.get('color_ids',[])),default=0)
        if not 1<=n<=len(PALETTES):
            raise ValueError(f'Outside opaque palette audit: {config}:{state}')
        native,_=src.compose(sheet,Path(json_path).stem,state,''.join(PALETTES[:n]))
        fit=item_fit(assets,item) if role==3 else 'native'
        variants={'native':native}
        if fit!='native':
            actual='female_top' if 'skirt' in state else 'female_full'
            if fit!=actual:
                raise ValueError(f'Need independent crop composer for {fit}')
            variants[fit]=fitted_frames(src,native,state)[0]
        owners=[{} for _ in range(4)]
        for node in nodes:
            name=node['icon_state']
            slot=(node.get('color_ids') or [0])[0]
            for d in range(4):
                tile,_=src.tile(sheet,name,d)
                for i,alpha in enumerate(tile.tobytes()[3::4]):
                    if alpha: owners[d][i]=(name,slot)
        for fitting,frames in variants.items():
            key=f'{config}:{state}:{fitting}'
            if any(len(f)!=4096 or any(a not in (0,255) for a in f[3::4]) for f in frames):
                raise ValueError(f'Unexpected size or non-binary alpha in {key}')
            cases[key]=(role,cut,policy,frames,owners)
    bodies={sex:[set() for _ in range(4)] for sex in ('m','f')}
    for sex in bodies:
        for icon,state,_ in base(sex):
            if 'eyes' in icon: continue
            for d,frame in enumerate(static_frames(src,icon,state)[0]):
                bodies[sex][d].update(i for i,alpha in enumerate(frame[3::4]) if alpha)
    return cases,bodies


def run(assets,output):
    cases,bodies=source_cases(assets)
    with tempfile.TemporaryDirectory() as temporary:
        tmp=Path(temporary)
        source=tmp/'source.bin'
        labels=tmp/'labels.tsv'
        misses=tmp/'missed.tsv'
        geometry=tmp/'geometry.tsv'
        source.write_bytes(b''.join(b''.join(c[3]) for c in cases.values()))
        labels.write_text(''.join(f'{key}\t{c[0]}\t{CUTS[c[1]]}\t0\t0\n'
                                  for key,c in cases.items()),encoding='ascii')
        exe=tmp/('profile.exe' if os.name=='nt' else 'profile')
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-O2','-I'+str(HERE),
                        str(HERE/'tests/check_garment_profile_sources.cpp'),'-o',str(exe)],check=True)
        geometry.write_text(subprocess.check_output([str(exe),str(labels),str(source),str(misses)],
                                                     text=True),encoding='utf-8')
        rows=read_tsv(geometry)
        absent=defaultdict(lambda:defaultdict(set))
        for row in read_tsv(misses):
            absent[row['id']][int(row['direction'])].add(int(row['x'])+32*int(row['y']))
    if {r['id'] for r in rows}!=set(cases) or len(rows)!=len(cases):
        raise ValueError('Incomplete exact-ID geometry audit')
    for row in rows:
        key=row['id']
        role,cut,policy,frames,owner=cases[key]
        outside=edge=unique=lost=fixed=0
        ink=Counter()
        for d,frame in enumerate(frames):
            opaque={i for i,a in enumerate(frame[3::4]) if a}
            missing=absent[key][d]
            if not missing<=opaque: raise ValueError(f'Non-source UV miss in {key}')
            colors={frame[4*i:4*i+3] for i in opaque-missing}
            for i in missing:
                x,y=i%32,i//32
                outside+=i not in bodies['m'][d] and i not in bodies['f'][d]
                on_row=[j%32 for j in opaque if j//32==y]
                edge+=x in (min(on_row),max(on_row))
                unique+=frame[4*i:4*i+3] not in colors
                name,slot=owner[d][i]
                fixed+=slot==0
                ink[(name,slot)]+=1
            lost+=component_count(opaque,missing)
        row.update(policy=policy,cut=cut,outside_both_bodies=outside,outer_row_extremes=edge,
                   missing_only_pixels_of_rgb=unique,omitted_components=lost,missing_fixed_ink=fixed,
                   missing_source_owners=';'.join(f'{name}:{slot}={n}' for (name,slot),n in ink.most_common()))
        if policy=='pilot' and (row['profile']!='1' or row['requested_cut']!=row['actual_cut']
                                or not int(row['faces']) or int(row['bad_uv']) or int(row['degenerate'])):
            raise ValueError(f'Approved source missing sound profile: {key}')
    with output.open('w',encoding='utf-8',newline='') as stream:
        writer=csv.DictWriter(stream,fieldnames=list(rows[0]),delimiter='\t',lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)
    print(f'{len(rows)} source/fit turnarounds ({len(rows)*4} frames), '
          f'{sum(r["policy"]=="deferred" for r in rows)} deferred geometry. See {output}.')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('assets',type=Path)
    p.add_argument('--output',type=Path,required=True)
    args=p.parse_args()
    run(args.assets.resolve(),args.output)
