# SPDX-License-Identifier: AGPL-3.0-only
"""Narrow eye-cover proof for seven reviewed ambiguous native hair profiles.

A received lateral raw hair frame can be identical in two actual styles,
while the front DMI art differs. We do NOT choose alternate hairstyle art.
Instead prove every source alias at the received native cardinal and record
where either candidate could cover the real eye centre and neighbouring
3x3 native texels. An all-zero centre is safe; any nonzero alpha in any
candidate stays conservatively occluded. Runtime must additionally verify
aligned exact pose/role/alpha matrix. No new iris colour or hidden inventory.
"""
import hashlib
import re
from pathlib import Path
from collections import defaultdict
from PIL import Image
from asset_utils import fingerprint
from compile_views import _sheet_description

STOCK='icons/mob/human/human_face.dmi'
MODULAR='modular_bandastation/customization/icons/sprite_accessories/hair.dmi'
PIN={STOCK:'cd1aec4e3fb080a53c8b2faaea452aa0c1ff98edc0acf7523d11800f27a16e40',
     MODULAR:'f7424d87fccf5ff790288cb68e56e090549c5db484c740cb91712e06f1f01fb5'}
HELD_LEFT='icons/mob/inhands/items/devices_lefthand.dmi'
HELD_RIGHT='icons/mob/inhands/items/devices_righthand.dmi'
HELD_PIN={HELD_LEFT:'e4a04daecfd0205ff38792ba32b26e817d1177896876c395dbabe6464db08274',
          HELD_RIGHT:'4ba309dd46c3ee3a4917b3ea890b565174c0a173dde432fa372b1a26e6bad199'}
# Identical native flashlight S/N frames occur in opposite hands. Both
# actual source groups remain below the head in every direction; no hand
# identity or alternate artwork is selected by this clearance proof.
HELD_ROSTER={
    0x8dfa50aea6aceaf6:((HELD_LEFT,0),(HELD_RIGHT,1)),
    0x69811ce7d0645a9a:((HELD_LEFT,1),(HELD_RIGHT,0)),
}
# (native raw hash, received cardinal, source, exact competing state names)
ROSTER=(
    (0x3a9f3ee71c89b313,3,STOCK,('hair_longest','hair_longest2')),
    (0x8b2e9d1eff2b67e6,2,STOCK,('hair_bunhead2_a1','hair_bunhead2_a1o')),
    (0x5e51124b28a5a93e,3,STOCK,('hair_bunhead2_a1','hair_bunhead2_a1o')),
    (0x6497c7559373ea8a,2,MODULAR,('ponytail_alt','ponytail_alt_over_eye')),
    (0x575bc44425f84aa9,3,MODULAR,('longest','longest_over_eye')),
    (0xbc1fc9b8bd4a98c1,2,MODULAR,('bedhead_floor_rear','bedhead_floor_rear2')),
    (0xed8714e294ac19a2,2,MODULAR,('bedhead_long_rear','bedhead_long_rear2')),
)
FOLDERS=('icons','modular_bandastation')
UNKNOWN=0xffffffffffffffff
PIN_MIN_FRAMES=207813
# Native anatomy: S left x14, S right x16, E left x18, W right x13; y6.
# N never has an eye and the other anatomical profile eye is unobserved.
EYE_VIEWS={0:(14,16),2:(18,None),3:(None,13)}
# Exact native region conservative union for synthetic base-face features.
# Unobserved/possibly covered feature stays suppressed; no hair texture choice.
FACE_ZONES={0:((15,6,17,8),(14,8,17,10)),
            2:((18,7,20,8),(18,8,20,10)),
            3:((12,7,14,8),(12,8,14,10))}
CENTER=1<<4


def _normalized(image):
    raw=bytearray(image.tobytes())
    for i in range(0,len(raw),4):
        if not raw[i+3]:raw[i:i+3]=b'\0\0\0'
    return bytes(raw)


def _selected(path,names):
    with Image.open(path) as im:
        meta=im.info.get('Description','')
        w,h,cols,layout=_sheet_description(meta,im.size)
        if (w,h)!=(32,32):raise ValueError('Non-native hair source')
        sheet=im.convert('RGBA')
    result={};index=0
    for block,(dirs,count) in zip(re.split(r'^state\s*=',meta,flags=re.M)[1:],layout):
        state=block.splitlines()[0].strip().strip('"')
        if state in names:
            if state in result or dirs!=4 or count!=1:return {}
            group=[]
            for i in range(4):
                x,y=(index+i)%cols*32,(index+i)//cols*32
                group.append(sheet.crop((x,y,x+32,y+32)))
            result[state]=group
        index+=dirs*count
    return result if set(result)==set(names) else {}


def opacity_union(groups,side,x):
    """Nine conservative occupancy bits; bit4 is exact native iris centre.

    Nonzero (even fractional) authored alpha in *any* candidate counts as
    potentially covering. We do not reproduce its unknown RGB or choose a
    style. Bit layout row-major y=5..7 and x=center-1..center+1.
    """
    if not groups or side not in (0,1,2,3) or x<1 or x>30:raise ValueError('Bad eye proof input')
    result=0
    for y in range(5,8):
        for dx in range(-1,2):
            if any(group[side].getpixel((x+dx,y))[3] for group in groups):
                result|=1<<((y-5)*3+dx+1)
    return result


def face_union(groups,side):
    """Nose bit1, mouth bit2, any nonzero alpha in any candidate."""
    result=0
    for i,(l,t,r,b) in enumerate(FACE_ZONES[side]):
        if any(group[side].getpixel((x,y))[3] for group in groups for y in range(t,b) for x in range(l,r)):
            result|=1<<i
    return result


def candidates(root,table):
    """Reviewed exact raw key -> (record, alpha mask, received RGBA, roster)."""
    for source,digest in PIN.items():
        path=root/source
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest()!=digest:return {}
    selected={}
    for source in PIN:
        names={state for _,_,path,names in ROSTER if path==source for state in names}
        selected[source]=_selected(root/source,names)
        if set(selected[source])!=names:return {}
    proof={}
    for key,native,source,names in ROSTER:
        entry=table.get(key)
        if (not entry or entry[0]!=('Detail','None') or entry[1]!=(1<<native) or
                entry[2][native]!=key or entry[2][0]!=UNKNOWN):
            continue # never promote unknown/role collision/ordinary exact art
        groups=[selected[source][name] for name in names]
        raw=_normalized(groups[0][native]);alpha=groups[0][native].getchannel('A').tobytes()
        if any(fingerprint(g[native])!=key or _normalized(g[native])!=raw for g in groups):continue
        rows=[]
        for side,(left,right) in EYE_VIEWS.items():
            masks=(opacity_union(groups,side,left) if left is not None else 0,
                   opacity_union(groups,side,right) if right is not None else 0)
            rows.append((key,native,side,*masks,face_union(groups,side)))
        # All seven reviewed cases have clear near centre from the front;
        # far centre may remain uncertain. Do not broaden to a hidden near iris.
        if rows[0][3 if native==2 else 4]&CENTER:continue
        expected={(source,name,0,native,4,1) for name in names}
        proof[key]=(tuple(rows),alpha,raw,expected)
    return proof


def held_head_clear(group):
    return all(im.crop((7,3,25,11)).getchannel('A').getbbox() is None for im in group)


def held_candidates(root,table):
    """Only the two exact unshifted flashlight aliases; no generic Overlay grant."""
    selected={}
    for source,digest in HELD_PIN.items():
        path=root/source
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest()!=digest:return {}
        group=_selected(path,{'flashlight'}).get('flashlight')
        if not group or not held_head_clear(group):return {}
        selected[source]=group
    proof={}
    for key,aliases in HELD_ROSTER.items():
        entry=table.get(key)
        if not entry or entry[0]!=('Overlay','None') or entry[1]!=3:continue
        images=[selected[source][native] for source,native in aliases]
        raw=_normalized(images[0]);alpha=images[0].getchannel('A').tobytes()
        if any(fingerprint(im)!=key or _normalized(im)!=raw for im in images):continue
        expected={(source,'flashlight',0,native,4,1) for source,native in aliases}
        proof[key]=(((key,),),alpha,raw,expected)
    return proof


def exclusive(root,proof,minimum=PIN_MIN_FRAMES):
    """Global actual 32px DMI identity, normalized RGBA and exact roster."""
    if not proof or not all((root/folder).is_dir() for folder in FOLDERS):return (),0
    alpha=defaultdict(set)
    for key,(_,mask,_,_) in proof.items():alpha[mask].add(key)
    observed=defaultdict(set);bad=set();scanned=0
    for folder in FOLDERS:
        for path in sorted((root/folder).rglob('*.dmi')):
            source=path.relative_to(root).as_posix().lower()
            with Image.open(path) as im:
                meta=im.info.get('Description','')
                w,h,cols,layout=_sheet_description(meta,im.size)
                if (w,h)!=(32,32):continue
                sheet=im.convert('RGBA')
            mask=sheet.getchannel('A');index=0
            for block,(dirs,count) in zip(re.split(r'^state\s*=',meta,flags=re.M)[1:],layout):
                state=block.splitlines()[0].strip().strip('"')
                for j in range(dirs*count):
                    x,y=index%cols*32,index//cols*32;index+=1;scanned+=1
                    box=(x,y,x+32,y+32);shortlist=alpha.get(mask.crop(box).tobytes())
                    if not shortlist:continue
                    pic=sheet.crop(box);key=fingerprint(pic)
                    if key not in shortlist:continue
                    if _normalized(pic)!=proof[key][2]:bad.add(key)
                    else:observed[key].add((source,state,j//dirs,j%dirs,dirs,count))
    if scanned<minimum:return (),scanned
    return tuple(row for k in sorted(proof) if k not in bad and observed[k]==proof[k][3] for row in proof[k][0]),scanned


def collect_face_cover_proofs(root,table):
    try:
        root=Path(root)
        # One global actual source scan proves both narrow rosters.
        rows,scanned=exclusive(root,{**candidates(root,table),**held_candidates(root,table)})
        hair=tuple(r for r in rows if len(r)==6)
        held=tuple(r[0] for r in rows if len(r)==1)
        if rows:print(f'{len(hair)} exact ambiguous-hair face-cover rows, {len(held)} exact clear flashlight aliases; {scanned} native raw frames globally checked')
        return hair,held
    except (OSError,ValueError,KeyError,ZeroDivisionError):
        return (),()


def collect_hair_eye_cover(root,table):
    return collect_face_cover_proofs(root,table)[0]


def write_hair_eye_cover(output,records=(),held=()):
    """Separate generated metadata: no ordinary character view rewrite."""
    pending=output.with_suffix(output.suffix+'.tmp')
    with pending.open('w',encoding='ascii',newline='\n') as stream:
        stream.write('// Generated pinned same-cardinal hair alias face-cover proof. Eye union centre bit4; nose1/mouth2.\n')
        stream.write('namespace HairEyeCover::Catalog {\ninline constexpr uint64_t rows[][6] = {{0,0,0,0,0,0},\n')
        for key,native,target,left,right,face in sorted(records):
            stream.write('{'+','.join([f'0x{key:016x}ull',str(native),str(target),str(left),str(right),str(face)])+'},\n')
        stream.write('};\ninline constexpr uint64_t heldFaceClear[] = {0,')
        for key in sorted(held):stream.write(f'0x{key:016x}ull,')
        stream.write('};\n}\n')
    pending.replace(output)
