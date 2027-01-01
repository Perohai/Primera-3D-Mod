# SPDX-License-Identifier: AGPL-3.0-only
"""Exact authored vent composites that must remain horizontal native plan art.

Some render pipelines can deliver a pre-composited 32px appearance rather
than the base/cap/pipe layers independently. These are *possible exact native
source compositions*, not a claim of captured live flattening. Only the
reviewed pinned source frames, same cardinal cap and default omni exposed
pipe (DM COLOR_VERY_LIGHT_GRAY #EEEEEE) are admitted. Arbitrary recolours,
shifted pipe layers, multi-port configurations and hidden pipes are not guessed.
"""
import hashlib
import re
from pathlib import Path
from collections import defaultdict
from PIL import Image,ImageChops
from asset_utils import fingerprint
from compile_views import _sheet_description
from vent_meshes import SQUARE,CIRCLE

VENT='icons/obj/machines/atmospherics/unary_devices.dmi'
PIPE='icons/obj/pipes_n_cables/pipe_underlays.dmi'
PIN={VENT:'d2e14b60bd48d4d5ded93646684dec9da1d7830ef63fb1fa7bbf0dd10342ab7d',
     PIPE:'f266c2a64b8ce3f393265d26c0bb9887a88f6a09177d67564b505ae3a4596468'}
FOLDERS=('icons','modular_bandastation')
NATIVE=(2,1,4,8) # BYOND S,N,E,W
OMNI=(238,238,238)
PIN_MIN_NATIVE_FRAMES=207813


def _source(path):
    """Native declared state frames in S,N,E,W order per animation phase."""
    with Image.open(path) as im:
        meta=im.info.get('Description','')
        w,h,cols,layout=_sheet_description(meta,im.size)
        if (w,h)!=(32,32):raise ValueError('Non-32px reviewed source')
        sheet=im.convert('RGBA')
    result={};index=0
    for block,(dirs,count) in zip(re.split(r'^state\s*=',meta,flags=re.M)[1:],layout):
        state=block.splitlines()[0].strip().strip('"')
        if state in result or dirs not in (1,4,8) or count<1:raise ValueError('Malformed source state')
        phases=[]
        for _ in range(count):
            group=[]
            for _ in range(dirs):
                x,y=(index%cols)*32,(index//cols)*32;index+=1
                group.append(sheet.crop((x,y,x+32,y+32)))
            phases.append(group)
        result[state]=phases
    return result


def _normalized(image):
    raw=bytearray(image.tobytes())
    for i in range(0,len(raw),4):
        if not raw[i+3]:raw[i:i+3]=b'\0\0\0'
    return bytes(raw)


def _omni(image):
    rgb=ImageChops.multiply(image.convert('RGB'),Image.new('RGB',image.size,OMNI))
    rgb.putalpha(image.getchannel('A'))
    return rgb


def candidates(root):
    """Exact hash -> normalized RGBA, source alpha mask for verified aliases."""
    for source,digest in PIN.items():
        path=root/source
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest()!=digest:return {}
    vents,pipes=_source(root/VENT),_source(root/PIPE)
    caps={name:vents[name] for name in ('vent_cap','scrub_cap')}
    if any(len(group)!=1 or len(group[0])!=4 for group in caps.values()):return {}
    default_pipes={}
    for d,native in enumerate(NATIVE):
        group=pipes[f'exposed_{native}_3']
        if len(group)!=1 or len(group[0])!=1:return {}
        default_pipes[d]=_omni(group[0][0])
    records={};bad=set()
    for state in sorted(SQUARE|CIRCLE):
        cap=caps['scrub_cap' if state in CIRCLE else 'vent_cap'][0]
        for group in vents[state]:
            if len(group)!=4:return {}
            for d,base in enumerate(group):
                if base.getchannel('A').getbbox()!=(6,6,25,25):return {}
                authored_cap=_omni(cap[d])
                # components_base adds only *actual* connected/exposed art;
                # this records the known possible presentation, never draws it.
                composed=Image.alpha_composite(base,authored_cap)
                exposed=Image.alpha_composite(Image.alpha_composite(default_pipes[d],base),authored_cap)
                for frame in (composed,exposed):
                    key=fingerprint(frame)
                    value=(_normalized(frame),frame.getchannel('A').tobytes())
                    if key in records and records[key]!=value:bad.add(key)
                    else:records[key]=value
    return {k:v for k,v in records.items() if k not in bad}


def unaliased(root,records,minimum=PIN_MIN_NATIVE_FRAMES):
    """Global raw 32px DMI proof, veto *any* raw source alias.

    A matching raw positive vent is already handled by the normal registry;
    no exemption is needed. A raw alias elsewhere might instead depict a
    completely unrelated upright object. Raw alpha masks speed the scan,
    never authorize a match. Missing roots or malformed sheets fail closed.
    """
    if not records or not all((root/folder).is_dir() for folder in FOLDERS):return set(),0
    alpha=defaultdict(set)
    for key,(_,mask) in records.items():alpha[mask].add(key)
    bad=set();scanned=0
    for folder in FOLDERS:
        for path in sorted((root/folder).rglob('*.dmi')):
            with Image.open(path) as im:
                meta=im.info.get('Description','')
                w,h,cols,layout=_sheet_description(meta,im.size)
                if (w,h)!=(32,32):continue
                sheet=im.convert('RGBA')
            mask=sheet.getchannel('A');count=sum(d*n for d,n in layout)
            scanned+=count
            for i in range(count):
                x,y=i%cols*32,i//cols*32;box=(x,y,x+32,y+32)
                possible=alpha.get(mask.crop(box).tobytes())
                if not possible:continue
                pic=sheet.crop(box);key=fingerprint(pic)
                if key in possible:bad.add(key)
    if scanned<minimum:return set(),scanned
    return set(records)-bad,scanned


def collect(root):
    """Return proven exact composite hashes for legacy floor kind17 only."""
    try:
        root=Path(root)
        records=candidates(root)
        hashes,scanned=unaliased(root,records)
        if hashes:print(f'{len(hashes)} exact vent plan composites, {scanned} global raw native frames checked')
        return hashes
    except (OSError,ValueError,KeyError,ZeroDivisionError):
        return set()

def plan_header(root):
    """Reproducible pinned metadata used only for exterior vent layer strips."""
    source=Path(root)/VENT
    if not source.is_file() or hashlib.sha256(source.read_bytes()).hexdigest()!=PIN[VENT]:
        raise ValueError("Unsupported vent source revision")
    frames=_source(source)
    keys=set()
    for state in SQUARE|CIRCLE:
        for group in frames[state]:
            if len(group)!=4:
                raise ValueError("Expected four exact native vent directions")
            for tile in group:
                if tile.getchannel('A').getbbox()!=(6,6,25,25):
                    raise ValueError("Unsupported floor vent bounds")
                keys.add(fingerprint(tile))
    lines=['// SPDX-License-Identifier: AGPL-3.0-only',
           '// Exact pinned native floor vent keys, generated by vent_composite_hints.plan_header.',
           '#pragma once','#include <algorithm>','#include <cstdint>','namespace VentPlan {',
           'inline constexpr uint64_t hashes[] = {']
    lines.extend(f'    0x{key:016x}ull,' for key in sorted(keys))
    lines.extend(['};','inline bool owns(uint64_t hash) {',
                  '    return std::binary_search(hashes, hashes + sizeof(hashes)/sizeof(*hashes), hash);',
                  '}','} // namespace VentPlan'])
    return '\n'.join(lines)+'\n'
