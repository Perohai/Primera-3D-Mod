# SPDX-License-Identifier: AGPL-3.0-only
"""Independent pinned GAGS source-art fixtures for the offscreen mannequin.

Only simple IconForge-compatible opaque icon_state / multiply / overlay
recipes are supported here. Generated source art is private local QA input,
not a server capture. Direct integer compositing is cross-checked against
Pillow's independent multiply/overlay implementation. No BYOND process,
remote game, or mod renderer is used to generate these input pixels.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess

from PIL import Image, ImageChops

from asset_utils import fingerprint
from compile_structures import read_sheet
from prepare_mannequin_qa import base, layer_order, semantic, DIRECTIONS, safe_name, WHITE

PIN = '756b2da5568a2cc42aa68a8c1c3b505f83e68a93'
JSON_ROOT = 'code/datums/greyscale/json_configs/'
BODY = 'icons/mob/human/bodyparts_greyscale.dmi'
UNDER = 'icons/mob/clothing/under/shorts_pants_shirts.dmi'
JACKET = 'icons/mob/clothing/suits/jacket.dmi'


def palette(value):
    if not isinstance(value,str) or not re.fullmatch(r'(#[0-9a-fA-F]{6})+',value):
        raise ValueError('Expected one or more exact #RRGGBB color IDs')
    return [tuple(bytes.fromhex(c[1:])) for c in re.findall(r'#[0-9a-fA-F]{6}',value)]


def git_bytes(repo,path):
    if not isinstance(path,str) or not path or '..' in Path(path).parts:
        raise ValueError('Invalid pinned git path')
    return subprocess.check_output(['git','-C',str(repo),'show',f'{PIN}:{path}'])


def norm(raw):
    b=bytearray(raw)
    for i in range(0,len(b),4):
        if b[i+3]==0:b[i:i+3]=b'\0\0\0'
    return bytes(b)


def direct_opaque(layers,colors):
    """Rust-g 7.0.0 / IconForge 1.0.3: integer floor product / 255;
    for binary alpha source-over, an opaque later pixel replaces earlier."""
    output=bytearray(4096)
    for rgba,color_id in layers:
        colour=(255,255,255) if color_id is None else colors[color_id-1]
        for p in range(0,4096,4):
            if not rgba[p+3]:continue
            if rgba[p+3]!=255:raise ValueError('Source uses fractional alpha; unsupported simple fixture')
            output[p:p+4]=bytes([rgba[p+c]*colour[c]//255 for c in range(3)]+[255])
    return bytes(output)


def pillow_opaque(layers,colors):
    output=Image.new('RGBA',(32,32))
    for raw,color_id in layers:
        src=Image.frombytes('RGBA',(32,32),raw)
        if color_id is not None:
            rgb=ImageChops.multiply(src.convert('RGB'),Image.new('RGB',(32,32),colors[color_id-1]))
            rgb.putalpha(src.getchannel('A'));src=rgb
        output=Image.alpha_composite(output,src)
    return norm(output.tobytes())


class Sources:
    def __init__(self,root,repo):
        self.root=root.resolve();self.repo=repo.resolve();self.sheets={};self.configs={}
        if subprocess.check_output(['git','-C',str(repo),'rev-parse',PIN],text=True).strip()!=PIN:
            raise ValueError('Pinned Primera commit unavailable')
    def sheet(self,icon):
        path=(self.root/icon).resolve()
        if not path.is_relative_to(self.root) or path.suffix.lower()!='.dmi':raise ValueError(icon)
        if icon not in self.sheets:
            raw=path.read_bytes()
            pinned=git_bytes(self.repo,icon)
            if hashlib.sha256(raw).digest()!=hashlib.sha256(pinned).digest():
                raise ValueError(f'Local DMI differs from pinned git: {icon}')
            image,states=read_sheet(path)
            self.sheets[icon]=(image,states,hashlib.sha256(raw).hexdigest())
        return self.sheets[icon]
    def config(self,name):
        path=JSON_ROOT+name+'.json'
        if name not in self.configs:
            raw=git_bytes(self.repo,path)
            self.configs[name]=(json.loads(raw),hashlib.sha256(raw).hexdigest(),path)
        return self.configs[name]
    def tile(self,icon,state,side):
        image,states,digest=self.sheet(icon)
        frames=states.get(state)
        if not frames:raise ValueError(f'{icon}::{state}')
        if len(frames) not in (1,4) or [d for d,r in frames] not in ([0],[1,2,3,4]):
            raise ValueError(f'Animated/noncardinal layer outside simple QA scope: {icon}::{state}')
        return image.crop(frames[side if len(frames)==4 else 0][1]),digest
    def recipe(self,icon,config,state):
        data,digest,path=self.config(config)
        rows=data.get(state)
        if not isinstance(rows,list) or not rows:raise ValueError(f'No config state {config}::{state}')
        layers=[]; ids=set()
        for row in rows:
            if (not isinstance(row,dict) or row.get('type')!='icon_state' or row.get('blend_mode')!='overlay'
                or set(row)-{'type','icon_state','blend_mode','color_ids'}):
                raise ValueError(f'Complex GAGS recipe outside exact opaque proof: {config}::{state}')
            color_ids=row.get('color_ids',[])
            if len(color_ids)>1 or any(not isinstance(n,int) or n<1 for n in color_ids):
                raise ValueError(f'Unsupported color_ids: {config}::{state}')
            cid=color_ids[0] if color_ids else None
            if cid:ids.add(cid)
            source_state=row['icon_state']
            # Read all directions; a truly blank layer in one direction is
            # deliberately absent, not permission to invent its hidden art.
            tile_rows=[];sheet_hash=''
            for side in range(4):
                art,sheet_hash=self.tile(icon,source_state,side)
                if art.size!=(32,32):raise ValueError(f'Expected 32x32 {icon}::{source_state}')
                tile_rows.append(norm(art.tobytes()))
            layers.append((source_state,cid,tile_rows,sheet_hash))
        return layers,max(ids,default=0),path,digest
    def compose(self,icon,config,state,colours):
        source,n,path,digest=self.recipe(icon,config,state)
        color_list=palette(colours)
        if len(color_list)!=n:raise ValueError(f'{config}::{state} expects {n} palette colors')
        rendered=[]
        for side in range(4):
            rows=[(entry[2][side],entry[1]) for entry in source]
            exact=direct_opaque(rows,color_list)
            if exact!=pillow_opaque(rows,color_list):
                raise ValueError('Independent GAGS implementations disagree')
            rendered.append(exact)
        return rendered,{'icon':icon,'state':state,'config':path,'config_sha256':digest,
                         'source_dmi_sha256':source[0][3],'palette':colours,
                         'source_layers':[{'state':x[0],'color_id':x[1]} for x in source]}


def dm_palette(source,reference,colours):
    if not reference:return
    # Reference is exact pinned DM path, not a claim of server-composed pixels.
    text=git_bytes(source.repo,reference).decode('utf-8',errors='replace')
    if colours.lower() not in text.lower():raise ValueError(f'Color literal not in pinned {reference}: {colours}')


def distinct_hash(raw):
    return fingerprint(Image.frombytes('RGBA',(32,32),raw))


def palette_equivalent(template,received):
    """Independent, stricter proof oracle used only for fixture auditing."""
    if len(template)!=4096 or len(received)!=4096:return None
    forward={};reverse={}
    for p in range(0,4096,4):
        if template[p+3]!=received[p+3]:return None
        if not template[p+3]:continue
        a=tuple(template[p:p+3]);b=tuple(received[p:p+3])
        if a in forward and forward[a]!=b or b in reverse and reverse[b]!=a:return None
        forward[a]=b;reverse[b]=a
    return forward


def all_alternates(template,observed,side):
    """Color map must account for every exact visible color on all sides."""
    mapping=palette_equivalent(template[side],observed[side])
    if mapping is None:return False
    for cardinal in range(4):
        raw=template[cardinal]
        if any(raw[p+3] and tuple(raw[p:p+3]) not in mapping for p in range(0,4096,4)):
            return False
    # Check truly generated other-cardinal pixels against recovered colors.
    for cardinal in range(4):
        a,b=template[cardinal],observed[cardinal]
        for p in range(0,4096,4):
            if a[p+3]!=b[p+3] or a[p+3] and mapping[tuple(a[p:p+3])]!=tuple(b[p:p+3]):
                return False
    return True


def mutation(raw,kind):
    b=bytearray(raw);visible=[i for i in range(0,4096,4) if b[i+3]]
    if not visible:raise ValueError('Empty mutation source')
    if kind=='hole':
        i=visible[len(visible)//2];b[i:i+4]=b'\0'*4
    elif kind=='split':
        counts=Counter(tuple(b[i:i+3]) for i in visible)
        i=next(i for i in visible if counts[tuple(b[i:i+3])]>1)
        color=next(x for x in ((1,247,19),(17,19,251),(251,1,231)) if x not in counts)
        b[i:i+3]=bytes(color)
    elif kind=='fractional':
        i=visible[len(visible)//2];b[i+3]=128
    else:raise ValueError(kind)
    return bytes(b)


def prepare(root:Path,repo:Path,output:Path,plan:Path):
    if output.exists():raise FileExistsError(f'Fresh output required: {output}')
    catalog=json.loads(plan.read_text(encoding='utf-8'))
    if not isinstance(catalog,list) or not catalog:raise ValueError('Empty plan')
    src=Sources(root,repo)
    payload=bytearray();cases=[];audit=[]
    def add(name,side,raw,meta,expect,tint=WHITE,mode='normal',mutation_name=None,other=None):
        expected=bool(expect)
        layers=[]
        # Current generic presets reuse human mannequin but never classify
        # an inventory picture, ghost, or unknown nonhuman as human.
        if mode=='ghost':
            body_rows=[('icons/mob/human/species/ghost.dmi','ghost_chest',WHITE)]
        else:
            body_rows=sorted(base(missing="l" if mode=="missing" else None),key=layer_order)
        for icon,state,color in body_rows:
            art,digest=src.tile(icon,state,side)
            if not art.getchannel('A').getbbox():continue
            pixels=norm(art.tobytes());w,h=art.size
            layers.append((pixels,w,h,color,{'icon':icon,'state':state,'role':semantic(icon,state)[0],
                                          'hash':f'{fingerprint(art):016x}','sha256':digest,
                                          'phase':0,'direction':side},layer_order((icon,state,color)),False))
        # The submitted recolor is already the server-side recipe result;
        # native layer tint is separate and applied again only if requested.
        a=Image.frombytes('RGBA',(32,32),raw)
        role=meta['role']
        record={**meta,'role':role,'hash':f'{fingerprint(a):016x}','phase':0,'direction':side}
        # Native uniform is below auxiliary hands; worn coat, shoes/gloves
        # are later. Preserve actual received source composition order.
        order={'Uniform':30,'Gloves':50,'Shoes':60,'Outer':70,'Overlay':80}.get(role,85)
        layers.append((raw,32,32,tint,record,100 if mode=='ghost' else order,True))
        if other is not None:
            other_raw,other_meta=other
            layers.append((other_raw,32,32,WHITE,{**other_meta,'hash':f'{distinct_hash(other_raw):016x}','phase':0,'direction':side},order,False))
        layers.sort(key=lambda x:x[5])
        target_index=next(i for i,x in enumerate(layers) if x[6])
        case_id=f'{name}-l{target_index:02d}-{DIRECTIONS[side]}'
        label=case_id.encode('ascii')
        assert len(label)<=90 and len(layers)<=96
        payload.extend(struct.pack('<HBBBB',len(label),side,1,int(expected),len(layers)))
        payload.extend(label)
        for pixels,w,h,color,record,_,_ in layers:
            art=Image.frombytes('RGBA',(w,h),pixels)
            payload.extend(struct.pack('<HHIQ',w,h,color,fingerprint(art)));payload.extend(pixels)
            record['tint']=f'{color:08x}'
        cases.append({'id':case_id,'fixture':name,'native_direction':DIRECTIONS[side],
                      'elevations':1,'require_model':expected,'policy':'gags',
                      'target_index':target_index,'expected_model':expected,'expected_role':role,
                      'expected_cut':meta['cut'] if expected else 'None',
                      'known_exact':bool(meta.get('known_exact')),'gags_mode':mode,
                      'tinted_hashes':meta.get('tinted_hashes',meta.get('alternate_hashes')),
                      'mutation':mutation_name,'layers':[x[4] for x in layers],'omitted_blank':[]})
    # Pin the source of the old adversarial/tint/facing controls. Extending
    # coverage earlier in the list must not replace their actual pixel inputs.
    chosen=[(r['key'],item['name'],item['fixture_controls_side']) for r in catalog
            for item in r['palettes'] if 'fixture_controls_side' in item]
    if len(chosen)>1 or any(type(x[2]) is not int or not 0<=x[2]<4 for x in chosen):
        raise ValueError('Expected at most one valid native control source')
    first=None
    for recipe in catalog:
        icon,config,state,role,cut=(recipe[x] for x in ('icon','config','state','role','cut'))
        key=safe_name(recipe['key'])
        if not key:raise ValueError('Empty key')
        ref=recipe.get('reference_palette')
        template,reference_meta=src.compose(icon,config,state,ref) if ref else (None,None)
        for item in recipe['palettes']:
            colours=item['colors'];name=safe_name(item['name'])
            dm_palette(src,item.get('dm_source'),colours)
            rendered,meta=src.compose(icon,config,state,colours)
            meta.update(role=role,cut=cut,palette_origin=item.get('dm_source') or 'explicit player-colorable palette',
                        known_exact=item.get('known_exact',False),
                        alternate_hashes=[f'{distinct_hash(x):016x}' for x in rendered])
            expected_spec=item.get('expect',False)
            if 'required_native_sides' in item:
                sides=item['required_native_sides']
                if (not isinstance(expected_spec,list) or len(expected_spec)!=4 or
                    not isinstance(sides,list) or not sides or sides!=[d for d in range(4) if expected_spec[d]]):
                    raise ValueError(f'Partial native-side specification differs from the plan: {key}:{name}')
                meta['required_native_sides']=sides
            row={'key':key,'variant':name,**meta,'expected_model':expected_spec,
                 'independent_reference_equivalence':[bool(template and all_alternates(template,rendered,d)) for d in range(4)]}
            audit.append(row)
            for side in range(4):
                expected=expected_spec[side] if isinstance(expected_spec,list) else expected_spec
                known=item.get('known_exact',False)
                known=known[side] if isinstance(known,list) else known
                cuts=item.get('expected_cuts',[cut]*4)
                side_meta={**meta,'known_exact':bool(known),'cut':cuts[side],
                           'proof_status':item.get('proof_status',['unspecified']*4)[side]}
                if not any(rendered[side][3::4]):continue
                bench='-bench' if item.get('bench_side')==side else ''
                add(f'gags-{role.lower()}-{key}-{name}{bench}',side,rendered[side],side_meta,expected)
                selected=not chosen or chosen[0]==(recipe['key'],item['name'],side)
                if selected and expected and first is None and not known and cuts[side]!='None' and side_meta['proof_status']!='authored-fixed':
                    first=(role,key,rendered,dict(side_meta),side)
    # Reproducible non-source mutations are explicitly robustness-only,
    # while ordinary palette variants above are actual pinned source recipes.
    if chosen and first is None:raise ValueError('Pinned adversarial control is not a positive native source')
    if first:
        role,key,rendered,meta,side=first
        for bad in ('hole','split','fractional'):
            add(f'gags-{role.lower()}-negative-{bad}',side,mutation(rendered[side],bad),dict(meta),False,
                mutation_name=bad)
        add(f'gags-{role.lower()}-negative-tint-alpha',side,rendered[side],dict(meta),False,tint=0x80ffffff,
            mutation_name='native layer alpha')
        add(f'gags-{role.lower()}-negative-ghost',side,rendered[side],dict(meta),False,mode='ghost')
        add(f'gags-{role.lower()}-negative-missing-arm',side,rendered[side],dict(meta),False,mode='missing')
        add(f'gags-{role.lower()}-negative-shift',side,rendered[side],dict(meta),False,mode='shift')
        tint=0xffb4d0e0
        def with_tint(raw):
            return norm(bytes((v*((tint>>(8*(i%4)))&255)+127)//255 for i,v in enumerate(raw)))
        tinted_meta={**meta,'tinted_hashes':[f'{distinct_hash(with_tint(r)):016x}' for r in rendered]}
        add(f'gags-{role.lower()}-positive-live-tint',side,rendered[side],tinted_meta,True,tint=tint,mode='tint')
        wrong=next((d for d in range(4) if d!=side and rendered[d]!=rendered[side]),None)
        if wrong is not None:
            add(f'gags-{role.lower()}-negative-facing',wrong,rendered[side],dict(meta),False,mode='facing',
                mutation_name='received garment facing differs from proven body')
    if not cases:raise ValueError('No rendered cases')
    data=struct.pack('<4sI',b'MNQ1',len(cases))+payload
    manifest={'schema':1,'description':'Independently composed actual pinned native GAGS source recipes; not server captures',
              'cases':cases,'view_count':len(cases)*8,'input_sha256':hashlib.sha256(data).hexdigest(),
              'gags_audit':audit,'profile_audit':[],'profile_counts':{}}
    output.mkdir(parents=True,exist_ok=False)
    (output/'mannequin-input.bin').write_bytes(data)
    (output/'mannequin-input.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    print(f'{len(cases)} native GAGS mannequin cases, {len(cases)*8} viewpoints, input {len(data):,} bytes')
    return manifest

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('assets_root',type=Path);parser.add_argument('pinned_git_repo',type=Path)
    parser.add_argument('output',type=Path);parser.add_argument('--plan',type=Path,required=True)
    a=parser.parse_args();prepare(a.assets_root,a.pinned_git_repo,a.output,a.plan)
