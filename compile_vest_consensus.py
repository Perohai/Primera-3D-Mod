# SPDX-License-Identifier: AGPL-3.0-only
"""Narrow directional consensus for a verified native vest alias.

PrimEra 756b2da: /obj/item/clothing/suit/armor/vest/alt and /alt/sec
share the *same* east-facing bitmap (armor vs armor_sec). The native
silhouettes are identical in every cardinal; only optional red/grey
accents on unseen sides differ. Never reuse the E silhouette as front.
The consensus selects only common source pixels or the unique colour
already present in this exact received vest palette, and must equal an
actual existing native frame. No new game pixel data is published.
"""
import hashlib
import re

from PIL import Image
from asset_utils import fingerprint
from compile_views import _sheet_description

SOURCE = 'icons/mob/clothing/suits/armor.dmi'
SOURCE_SHA256 = 'e2363610f2e3ad46a12d72ba07a1dce0952c14878ae88d48f2262513bbe074be'
STATES = ('armor', 'armor_sec')
RECEIVED = 0x1d443435701c1a04
UNKNOWN = 0xffffffffffffffff


def normalized(raw):
    raw=bytearray(raw)
    for i in range(0,len(raw),4):
        if not raw[i+3]:
            raw[i:i+3]=b'\0\0\0'
    return bytes(raw)


def derive_neutral(a,b,observed):
    """Return exact common alpha + consensus material or None.

    Both reviewed alternatives have the same alpha byte at each texel.
    When colour differs, require exactly one choice from the *received*
    visible RGB palette, never synthesize a hidden accent. The result
    must be one actually authored native frame for lossless resource
    reuse. Geometry is exact; omitted optional accent colour is not.
    """
    if any(len(raw)!=4096 for raw in (a,b,observed)):
        return None
    a,b,observed=map(normalized,(a,b,observed))
    palette={observed[i:i+3] for i in range(0,4096,4) if observed[i+3]==255}
    if not palette or any(observed[i] not in (0,255) for i in range(3,4096,4)):
        return None
    out=bytearray(4096)
    for i in range(0,4096,4):
        pa,pb=a[i:i+4],b[i:i+4]
        if pa[3]!=pb[3] or pa[3] not in (0,255):
            return None
        if not pa[3]:
            continue
        if pa==pb:
            out[i:i+4]=pa
        else:
            in_a,in_b=pa[:3] in palette,pb[:3] in palette
            if in_a==in_b:
                return None
            out[i:i+4]=pa if in_a else pb
    raw=bytes(out)
    return raw if raw in (a,b) else None


def read_states(path, wanted=STATES):
    with Image.open(path) as im:
        meta=im.info.get('Description','')
        w,h,cols,layout=_sheet_description(meta,im.size)
        sheet=im.convert('RGBA')
    if (w,h)!=(32,32):
        return {}
    states={}
    index=0
    for block,(dirs,count) in zip(re.split(r'^state\s*=',meta,flags=re.M)[1:],layout):
        name=block.splitlines()[0].strip().strip('"')
        if name in wanted:
            if name in states or dirs!=4 or count!=1:
                return {}
            raw=[]
            for j in range(4):
                x,y=(index+j)%cols*32,(index+j)//cols*32
                raw.append(normalized(sheet.crop((x,y,x+32,y+32)).tobytes()))
            states[name]=raw
        index+=dirs*count
    return states


def all_received_aliases(root,observed,received=RECEIVED):
    """Check the complete current DMI corpus, not only worn sources."""
    alpha=observed[3::4]
    actual=set()
    scanned=0
    for folder in ('icons','modular_bandastation'):
        for path in sorted((root/folder).rglob('*.dmi')):
            with Image.open(path) as im:
                meta=im.info.get('Description','')
                w,h,cols,layout=_sheet_description(meta,im.size)
                if (w,h)!=(32,32): continue
                sheet=im.convert('RGBA')
            a=sheet.getchannel('A')
            index=0
            source=path.relative_to(root).as_posix().lower()
            for block,(dirs,count) in zip(re.split(r'^state\s*=',meta,flags=re.M)[1:],layout):
                name=block.splitlines()[0].strip().strip('"')
                for j in range(dirs*count):
                    x,y=(index+j)%cols*32,(index+j)//cols*32
                    box=(x,y,x+32,y+32)
                    scanned+=1
                    if a.crop(box).tobytes()!=alpha: continue
                    raw=normalized(sheet.crop(box).tobytes())
                    if raw==observed or fingerprint(Image.frombytes('RGBA',(32,32),raw))==received:
                        actual.add((source,name,j%dirs,j//dirs))
                index+=dirs*count
    return actual,scanned


def collect_vest_consensus(root,table):
    """Return (received hash, four existing neutral-frame hashes) records.

    Original exact classification/group data is left untouched. The
    runtime may explicitly choose a consensus on ambiguous Outer alternate
    views, recording that alpha is proven but optional colours approximate.
    """
    if not (root/'icons').is_dir() or not (root/'modular_bandastation').is_dir():
        return () # incomplete corpus cannot establish global alias uniqueness
    path=root/SOURCE
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest()!=SOURCE_SHA256:
        return ()
    if table.get(RECEIVED)!=(('Outer','None'),4,(UNKNOWN,UNKNOWN,RECEIVED,UNKNOWN)):
        return ()
    try:
        states=read_states(path)
        if set(states)!=set(STATES):
            return ()
        a,b=(states[s] for s in STATES)
        e=a[2]
        if e!=b[2] or fingerprint(Image.frombytes('RGBA',(32,32),e))!=RECEIVED:
            return ()
        neutral=[]
        for side,(aa,bb) in enumerate(zip(a,b)):
            raw=derive_neutral(aa,bb,e)
            if raw is None: return ()
            h=fingerprint(Image.frombytes('RGBA',(32,32),raw))
            record=table.get(h)
            if not record or record[0]!=('Outer','None') or not (record[1] & (1<<side)):
                return ()
            neutral.append(h)
        aliases,count=all_received_aliases(root,e)
        if aliases!={(SOURCE,s,2,0) for s in STATES}:
            print('Vest neutral consensus declined: unverified source alias')
            return ()
        print('Vest neutral consensus: exact alpha, ambiguous accent only;',count,'32px native frames checked')
        return ((RECEIVED,tuple(neutral)),)
    except (OSError,ValueError):
        return ()


def write_vest_consensus(output,records=()):
    with output.open('a',encoding='ascii',newline='\n') as stream:
        stream.write('// Reviewed neutral vest consensus: exact alpha, unknown alternate accent omitted.\n')
        stream.write('inline constexpr uint64_t neutralVestViews[][5] = {{0,0,0,0,0},\n')
        for source,views in sorted(records):
            stream.write('{'+','.join(f'0x{h:016x}ull' for h in (source,*views))+'},\n')
        stream.write('};\n')


# Pinned ordinary insulated gloves and CE variant share N exact art; the
# inherited S native cardinal disambiguates ordinary yellow (separate
# exact cardinal table), but N does not. Only N takes this neutral path.
GLOVE_SOURCE = 'icons/mob/clothing/hands.dmi'
GLOVE_SHA256 = '385616de73284b6c6837a557161d0debcfcee072117f623c5ea895dbae8044d4'
GLOVE_STATES = ('yellow', 'ce_insuls')
GLOVE_RECEIVED = 0x7e7d3045ace43115


def derive_neutral_glove(a,b,observed):
    """Choose a whole authored pattern, never splice ambiguous texels.

    The yellow/CE alternatives differ in shading as well as optional grey
    markings. Where multiple choices share an observed yellow, a single
    texel cannot prove the pattern. Require exactly one whole candidate
    using only observed RGB at all differing positions; preserve common
    pixels and alpha, and refuse if both whole patterns are plausible.
    """
    if any(len(raw)!=4096 for raw in (a,b,observed)):
        return None
    a,b,observed=map(normalized,(a,b,observed))
    if a[3::4]!=b[3::4] or any(x not in (0,255) for x in a[3::4]+observed[3::4]):
        return None
    palette={observed[i:i+3] for i in range(0,4096,4) if observed[i+3]==255}
    if not palette:
        return None
    if a==b:
        return a
    choices=[]
    for candidate in (a,b):
        if all(candidate[i:i+3] in palette for i in range(0,4096,4)
               if a[i:i+4]!=b[i:i+4]):
            choices.append(candidate)
    return choices[0] if len(choices)==1 else None


def collect_glove_consensus(root,table):
    if not (root/'icons').is_dir() or not (root/'modular_bandastation').is_dir():
        return ()
    path=root/GLOVE_SOURCE
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest()!=GLOVE_SHA256:
        return ()
    if table.get(GLOVE_RECEIVED)!=(('Gloves','None'),3,(UNKNOWN,GLOVE_RECEIVED,UNKNOWN,UNKNOWN)):
        return ()
    try:
        states=read_states(path,GLOVE_STATES)
        if set(states)!=set(GLOVE_STATES): return ()
        a,b=(states[name] for name in GLOVE_STATES)
        observed=a[1]
        if (observed!=a[0] or observed!=b[1] or observed in (a[2],a[3],b[0],b[2],b[3])
                or fingerprint(Image.frombytes('RGBA',(32,32),observed))!=GLOVE_RECEIVED):
            return ()
        neutral=[]
        for side,(aa,bb) in enumerate(zip(a,b)):
            raw=derive_neutral_glove(aa,bb,observed)
            # Do not select independent guesses. Each neutral alternate
            # must be the same actually authored ordinary yellow frame.
            if raw!=aa: return ()
            h=fingerprint(Image.frombytes('RGBA',(32,32),raw))
            record=table.get(h)
            if not record or record[0]!=('Gloves','None') or not (record[1] & (1<<side)):
                return ()
            neutral.append(h)
        aliases,count=all_received_aliases(root,observed,GLOVE_RECEIVED)
        if aliases!={(GLOVE_SOURCE,'yellow',0,0),(GLOVE_SOURCE,'yellow',1,0),
                    (GLOVE_SOURCE,'ce_insuls',1,0)}:
            print('Glove neutral consensus declined: unverified source alias')
            return ()
        print('Glove neutral consensus: exact alpha, ambiguous accent only;',count,'32px native frames checked')
        return ((GLOVE_RECEIVED,1,tuple(neutral)),)
    except (OSError,ValueError):
        return ()


def write_glove_consensus(output,records=()):
    with output.open('a',encoding='ascii',newline='\n') as stream:
        stream.write('// Reviewed neutral glove consensus: native N only; exact alpha, unknown alternate accent omitted.\n')
        stream.write('inline constexpr uint64_t neutralGloveViews[][6] = {{0,0,0,0,0,0},\n')
        for source,side,views in sorted(records):
            stream.write('{'+','.join(f'0x{h:016x}ull' for h in (source,side,*views))+'},\n')
        stream.write('};\n')
