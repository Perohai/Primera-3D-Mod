# SPDX-License-Identifier: AGPL-3.0-only
"""Source- and raster-constrained triage for diagonal hair seams.

This uses actual saved offscreen D3D9 mannequin frames, not synthetic geometry
or a live player's camera. Hair and skin diagnostic tint, projected head
bounds and cardinal source coverage are explicit. A score is a REVIEW
candidate, not a confirmed geometry defect. Deliberate source transparency,
separate low locks and unknown/missing source receipts are not auto-fixed.
"""
import argparse
from collections import Counter,deque
import csv
import json
import math
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
from prepare_gags_qa import Sources
from prepare_mannequin_qa import BODY
from mannequin_qa import NATIVE_ORDER,rendered_sheet

DIRECTIONS='snew'
# World observer +X of an actor facing south sees its anatomical left;
# the authored incoming DMI W column is sampled on that side.
RELATIVE=('s',None,'w',None,'n',None,'e',None)
HAIR_TINT=(232,188,72)
BG=(35,50,62)


def is_hair(rgb):
    r,g,b=rgb
    return r>=30 and g>=.48*r and g<=1.10*r and b<.49*r


def is_skin(rgb):
    r,g,b=rgb
    return r>=30 and g>=.55*r and g<=1.12*r and .49*r<=b<=.79*r


def components(points):
    remaining=set(points);largest=parts=0
    while remaining:
        queue=deque([remaining.pop()]);n=1
        while queue:
            x,y=queue.popleft()
            for dx in (-1,0,1):
                for dy in (-1,0,1):
                    p=x+dx,y+dy
                    if p in remaining:remaining.remove(p);queue.append(p);n+=1
        largest=max(largest,n);parts+=1
    return parts,largest


def source_metrics(src,icon,state):
    rows={}
    for d,side in enumerate(DIRECTIONS):
        hair,_=src.tile(icon,state,d);head,_=src.tile(BODY,'human_head_m',d)
        alpha=head.getchannel('A');top=alpha.getbbox()[1]
        crown={(x,y) for y in range(top,top+4) for x in range(32) if alpha.getpixel((x,y))>8}
        covered={p for p in crown if hair.getpixel(p)[3]>8}
        parts,largest=components(covered)
        visible=[hair.getpixel((x,y)) for y in range(top-2,top+4) for x in range(32) if y>=0 and hair.getpixel((x,y))[3]>8]
        detect=0
        for px in visible:
            tint=tuple((px[i]*HAIR_TINT[i]+127)//255 for i in range(3));detect+=is_hair(tint)
        # The upper dyed cap can project above the head even when bangs
        # intentionally leave the forehead open. Demand connected upper cap
        # evidence in both true source sides before scoring a new sky slit.
        top_points={(x,y) for y in range(0,top+2) for x in range(32) if hair.getpixel((x,y))[3]>8}
        top_parts,top_largest=components(top_points);top_holes=top_span=0
        for y in range(top+2):
            xx=[x for x in range(32) if (x,y) in top_points]
            if len(xx)>=2:
                top_span+=max(xx)-min(xx)+1
                top_holes+=sum((x,y) not in top_points for x in range(min(xx)+1,max(xx)))
        rows[side]={'source_top_connected':top_largest/max(1,len(top_points)),'source_top_holes':top_holes/max(1,top_span),'source_top_pixels':len(top_points),
            'source_crown':len(covered)/max(1,len(crown)),
            'source_connected':largest/max(1,len(covered)),'source_components':parts,
            'tint_detectability':detect/max(1,len(visible)),'source_pixels':len(covered)}
    return rows


def raster_metrics(cell,head_w,head_h,elevation=0,radius=62.):
    # Production fixture: 480x420 render, radius 62, target z16, sampled
    # crop x130..350/y70..350 into *exact* archived 160x204 cells.
    eye_z=(16,39,6)[elevation];pitch=math.atan2(16-eye_z,radius);focal=240/math.tan(.829031394)
    dz=30-eye_z;cy=dz*math.cos(pitch)-radius*math.sin(pitch);cz=radius*math.cos(pitch)+dz*math.sin(pitch)
    ytop=(209.5-cy*focal/cz-70)*204/280;w=head_w*160/220;h=head_h*204/280
    # Exclude below-head ponytails and side locks. The actual diagnostic
    # colors are in image space; no invented UV or geometric face index.
    core_x0=max(0,math.floor(79.65-w*.42));core_x1=min(160,math.ceil(79.65+w*.42))
    core_y0=max(0,math.floor(ytop+1));core_y1=min(204,math.ceil(ytop+h*.43))
    xa=max(0,math.floor(79.65-w*.9));xb=min(160,math.ceil(79.65+w*.9))
    ya=max(0,math.floor(ytop-12));yb=min(204,math.ceil(ytop+h*.43))
    core_hair=set();core_skin=set();crown_hair=set();crown_skin=set()
    for y in range(ya,yb):
        for x in range(xa,xb):
            rgb=cell.getpixel((x,y));hair=is_hair(rgb);skin=is_skin(rgb)
            if hair:crown_hair.add((x,y))
            elif skin:crown_skin.add((x,y))
            if core_x0<=x<core_x1 and core_y0<=y<core_y1:
                if hair:core_hair.add((x,y))
                elif skin:core_skin.add((x,y))
    support=len(core_hair)+len(core_skin);intrusions=set()
    # True interior skin hole between actual blonde hair marks, rather than
    # a bald edge, background, eyebrow, or a detached lower accessory.
    for y in range(core_y0,core_y1):
        hair_x=[x for x in range(core_x0,core_x1) if (x,y) in core_hair]
        if len(hair_x)<2:continue
        for x in range(min(hair_x)+1,max(hair_x)):
            if (x,y) in core_skin:intrusions.add((x,y))
    top_y=min(yb,math.ceil(ytop+h*.18));sky_holes=top_span=0
    for y in range(ya,top_y):
        xx=[x for x in range(xa,xb) if (x,y) in crown_hair]
        if len(xx)>=2:
            top_span+=max(xx)-min(xx)+1
            sky_holes+=sum(cell.getpixel((x,y))==BG for x in range(min(xx)+1,max(xx)))
    parts,largest=components(crown_hair)
    return {'hair_fraction':len(core_hair)/max(1,support),'core_hair_pixels':len(core_hair),'core_skin_pixels':len(core_skin),
            'core_pixels':support,'skin_intrusion_pixels':len(intrusions),'intrusion_fraction':len(intrusions)/max(1,support),
            'crown_components':parts,'crown_connected':largest/max(1,len(crown_hair)),
            'crown_hair_pixels':len(crown_hair),'sky_gap_pixels':sky_holes,'sky_gap_fraction':sky_holes/max(1,top_span),'crop':[xa,ya,xb,yb]}


def inspect(inputs,results,assets,repo,output,radius=62.):
    source=Sources(assets,repo);plan=json.loads((inputs/'audit-plan.json').read_text(encoding='utf-8'));cache={};rows=[];counts=Counter()
    for item in plan['batches']:
        batch=item['directory'];folder=results if len(plan['batches'])==1 and (results/'eye-raster.tsv').is_file() else results/batch
        desc=json.loads((inputs/batch/'mannequin-input.json').read_text(encoding='utf-8'))
        raster={}
        with (folder/'eye-raster.tsv').open(newline='',encoding='utf-8') as f:
            for r in csv.DictReader(f,delimiter='\t'):
                key=(r['case'],int(r['elevation']),int(r['octant']));assert key not in raster;raster[key]=(float(r['head_w']),float(r['head_h']))
        for case in desc['cases']:
            counts['native_cases']+=1;name=case['id'];native=case['native_direction'];front=NATIVE_ORDER[native]
            key=case['hair_icon'],case['hair_state']
            if key not in cache:cache[key]=source_metrics(source,*key)
            src=cache[key]
            path=rendered_sheet(folder,name)
            with Image.open(path) as im:pic=im.convert('RGB')
            assert pic.size==(1280,204*case['elevations'])
            received=any(l['icon']==key[0] and l['state']==key[1] for l in case['layers'])
            for e in range(case['elevations']):
                m=[]
                for angle in range(8):
                    w,h=raster[name,e,angle];m.append(raster_metrics(pic.crop((angle*160,e*204,angle*160+160,e*204+204)),w,h,e,radius))
                counts['observer_views']+=8
                for rel in (1,3,5,7):
                    at=(front+rel)%8;b=(at-1)%8;c=(at+1)%8
                    sa,sb=src[RELATIVE[(rel-1)%8]],src[RELATIVE[(rel+1)%8]]
                    di,ca,cb=m[at],m[b],m[c]
                    counts['diagonal_views']+=1
                    # Both adjacent native crown sides must have actual
                    # connected source coverage and a tint that our raster
                    # measurement can classify. Otherwise report uncertainty.
                    supported=(received and min(sa['source_crown'],sb['source_crown'])>=.42 and
                       min(sa['source_connected'],sb['source_connected'])>=.74 and min(sa['tint_detectability'],sb['tint_detectability'])>=.72 and
                       min(ca['core_pixels'],cb['core_pixels'],di['core_pixels'])>=18 and
                       min(ca['core_hair_pixels'],cb['core_hair_pixels'])>=8)
                    loss=min(ca['hair_fraction'],cb['hair_fraction'])-di['hair_fraction']
                    intrusion=di['intrusion_fraction']-max(ca['intrusion_fraction'],cb['intrusion_fraction'])
                    split=min(ca['crown_connected'],cb['crown_connected'])-di['crown_connected']
                    sky=di['sky_gap_fraction']-max(ca['sky_gap_fraction'],cb['sky_gap_fraction'])
                    top_supported=(received and min(sa['source_top_pixels'],sb['source_top_pixels'])>=5 and
                        min(sa['source_top_connected'],sb['source_top_connected'])>=.8 and max(sa['source_top_holes'],sb['source_top_holes'])<=.08 and
                        min(sa['tint_detectability'],sb['tint_detectability'])>=.72 and min(ca['crown_hair_pixels'],cb['crown_hair_pixels'])>=12)
                    reasons=[]
                    if supported:
                        counts['source_supported_diagonals']+=1
                        if loss>=.14 and di['core_skin_pixels']>=4:reasons.append('relative_crown_loss')
                        if intrusion>=.07 and di['skin_intrusion_pixels']>=3:reasons.append('interior_skin_gap')
                        if split>=.18 and di['crown_components']>=2 and min(ca['crown_connected'],cb['crown_connected'])>=.75:reasons.append('disconnected_crown')
                    if top_supported:
                        counts['source_supported_upper_caps']+=1
                        if sky>=.07 and di['sky_gap_pixels']>=3:reasons.append('new_sky_slit_between_crown_panels')
                        if split>=.15 and di['crown_components']>=2 and min(ca['crown_connected'],cb['crown_connected'])>=.78 and 'disconnected_crown' not in reasons:reasons.append('disconnected_upper_cap')
                    counts['review_candidate_views']+=bool(reasons)
                    score=round((max(0,loss)*2+max(0,intrusion)*3+max(0,split)*1.5+max(0,sky)*3),4) if reasons else 0
                    rows.append({'case':name,'batch':batch,'icon':key[0],'state':key[1],'native':native,'elevation':e,'octant':at,'relative_octant':rel,'source_a':RELATIVE[(rel-1)%8],'source_b':RELATIVE[(rel+1)%8],
                       'source_supported':int(supported),'upper_cap_supported':int(top_supported),'source_min_coverage':round(min(sa['source_crown'],sb['source_crown']),4),
                       'cardinal_min_hair_fraction':round(min(ca['hair_fraction'],cb['hair_fraction']),4),'diagonal_hair_fraction':round(di['hair_fraction'],4),
                       'crown_loss':round(loss,4),'diagonal_skin_gap_pixels':di['skin_intrusion_pixels'],'interior_gap_delta':round(intrusion,4),'crown_component_delta':round(split,4),'sky_gap_delta':round(sky,4),'diagonal_sky_gap_pixels':di['sky_gap_pixels'],'diagonal_components':di['crown_components'],'score':score,'reasons':';'.join(reasons)})
    output.mkdir(parents=True,exist_ok=False)
    with (output/'hair-seams.csv').open('w',newline='',encoding='utf-8') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0].keys());writer.writeheader();writer.writerows(rows)
    candidates=sorted((x for x in rows if x['reasons']),key=lambda x:-x['score']);counts['source_states']=len(cache)
    counts['candidate_states']=len({(c['icon'],c['state']) for c in candidates})
    report={'counts':dict(counts),'capture_kind':'Actual fixed camera offscreen images, decoded and source constrained; review candidates only',
        'highest_ranked':candidates[:50]}
    (output/'hair-seams-summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(report['counts'],indent=2));return rows,candidates

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('inputs',type=Path);p.add_argument('results',type=Path);p.add_argument('assets',type=Path);p.add_argument('repo',type=Path);p.add_argument('output',type=Path);p.add_argument('--radius',type=float,default=62.0)
    a=p.parse_args();inspect(a.inputs,a.results,a.assets,a.repo,a.output,a.radius)
