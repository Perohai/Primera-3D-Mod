# SPDX-License-Identifier: AGPL-3.0-only
"""Compile a deliberately narrow pinned GAGS proof catalogue, not a palette guess.

PrimEra 756b2da: code/datums/greyscale/config_types/greyscale_configs/greyscale_clothes.dm
and code/datums/greyscale/json_configs/<recipe>.json. Each reviewed recipe below
is an icon_state/ICON_MULTIPLY, opaque overlay stack. The actual native source
sheet must have the pinned byte SHA. A changed/missing/malformed source disables
proof, rather than silently assuming a similar-looking icon is the same outfit.
Other exact native art is still handled by compile_character_layers.
"""
import argparse
import hashlib
from pathlib import Path
from collections import defaultdict
import re

from PIL import Image
from asset_utils import default_assets_root, fingerprint
from compile_character_layers import family, tag
from compile_views import _sheet_description

SOURCE_ROOT = 'icons/mob/clothing/'
BODY_REFERENCE = 'icons/mob/human/bodyparts_greyscale.dmi'
BODY_REFERENCE_SHA = '407b905bf8616ce4b22c5c2a4a5797799294e468b5e9bd07ed7aa9158bee012f'
SHEETS = {
    'under/color.dmi': 'ab7f9d075ebe3dc2166f0ccead148cd16cd934cd9adeedbd1a8d1f86f141851d',
    'under/shorts_pants_shirts.dmi': '44bb8452c3e1feb9cd99aa26dcc767cb9ea8ac29c241e8fa550b68a538573111',
    'suits/jacket.dmi': '99145dfe59de9646a81200e6a673bb7f9c18bdf3d11ded139303d11dce287588',
    'suits/labcoat.dmi': '42194327f55d16ffea1cb2cbf833b7d8763fa23deb7d9322a9eae8dd0cefd874',
    'suits/costume.dmi': '5ab1dc88be6fcb2222ba0d41589452d802830000261fa8ef6ab732a2bdf5d370',
    'feet.dmi': 'f61620794376c4eae3a4f2763094e18951c0a97b5bf0651962886dbc61d566c9',
}
# Independent pinned audit of inherited GAGS registry configs, including
# direct overlay unions and layer subsets: unreviewed jester/trek/carnival
# recipe silhouettes collide with these current-view masks. They remain
# explicit negatives even if a static source alias is absent in a later scan.
DYNAMIC_VETO = {
    0x9446523092935389, 0x239977884c3ae145, # jumpsuit/buttondown: trek/jester/carnival
    0x540f585e1d303fa7, 0xeecace3a14cd7f87, # buttondown side: jester
    0x986d3f5cb90672d5, # slacks front/back: carnival formal subset
}
# Source, JSON name, output state, cut, Role numeric, (layer state, colour slot).
# Cut None denotes an explicitly considered negative competing family
# (digitigrade, skirt, formal suitjacket/armor alias, or unsupported shape).
RECIPES = (
    ('under/color.dmi', 'jumpsuit_worn', 'jumpsuit', 'Uniform', 3, (('jumpsuit', 1), ('jumpsuit_accessories', 0))),
    ('under/color.dmi', 'jumpsuit_worn', 'jumpsuit_d', 'None', 3, (('jumpsuit_d', 1),)),
    ('under/color.dmi', 'jumpsuit_worn', 'jumpskirt', 'None', 3, (('jumpskirt', 1), ('jumpskirt_accessories', 0))),
    ('under/color.dmi', 'jumpsuit_worn', 'jumpskirt_d', 'None', 3, (('jumpskirt_d', 1),)),
    ('under/color.dmi', 'jumpsuit_prison_worn', 'jumpsuit', 'Uniform', 3, (('jumpsuit', 1), ('jumpsuit_prison', 0))),
    ('under/color.dmi', 'jumpsuit_prison_worn', 'jumpsuit_d', 'None', 3, (('jumpsuit_d', 1), ('jumpsuit_d_prison', 0))),
    ('under/color.dmi', 'jumpsuit_prison_worn', 'jumpskirt', 'None', 3, (('jumpskirt', 1), ('jumpskirt_prison', 0))),
    ('under/color.dmi', 'jumpsuit_prison_worn', 'jumpskirt_d', 'None', 3, (('jumpskirt_d', 1), ('jumpskirt_d_prison', 0))),
    ('under/shorts_pants_shirts.dmi', 'jeans_worn', 'jeans', 'Trousers', 3, (('buckle', 1), ('belt', 2), ('jeans', 3))),
    ('under/shorts_pants_shirts.dmi', 'jeans_worn', 'jeans_d', 'None', 3, (('buckle', 1), ('belt_d', 2), ('jeans_d', 3))),
    ('under/shorts_pants_shirts.dmi', 'slacks_worn', 'slacks', 'Trousers', 3, (('buckle', 1), ('belt', 2), ('slacks', 3))),
    ('under/shorts_pants_shirts.dmi', 'slacks_worn', 'slacks_d', 'None', 3, (('buckle', 1), ('belt_d', 2), ('slacks_d', 3))),
    ('under/shorts_pants_shirts.dmi', 'shorts', 'shorts', 'Trousers', 3, (('buckle', 1), ('belt', 2), ('shorts', 3))),
    ('under/shorts_pants_shirts.dmi', 'jeanshorts', 'jeanshorts', 'Trousers', 3, (('buckle', 1), ('belt', 2), ('jeanshorts', 3))),
    ('under/shorts_pants_shirts.dmi', 'buttondown_slacks_worn', 'buttondown_slacks', 'Uniform', 3, (('buttondown', 1), ('buckle', 2), ('belt', 3), ('slacks', 4))),
    ('under/shorts_pants_shirts.dmi', 'buttondown_slacks_worn', 'buttondown_slacks_d', 'None', 3, (('buttondown_d', 1), ('buckle', 2), ('belt', 3), ('slacks', 4))),
    ('under/shorts_pants_shirts.dmi', 'buttondown_shorts_worn', 'buttondown_shorts', 'Uniform', 3, (('buttondown', 1), ('buckle', 2), ('belt', 3), ('shorts', 4))),
    ('under/shorts_pants_shirts.dmi', 'buttondown_shorts_worn', 'buttondown_shorts_d', 'None', 3, (('buttondown_d', 1), ('buckle', 2), ('belt', 3), ('shorts', 4))),
    ('under/shorts_pants_shirts.dmi', 'buttondown_skirt_worn', 'buttondown_skirt', 'None', 3, (('buttondown', 1), ('buckle', 2), ('belt', 3), ('skirt', 4))),
    ('under/shorts_pants_shirts.dmi', 'buttondown_skirt_worn', 'buttondown_skirt_d', 'None', 3, (('buttondown_d', 1), ('buckle', 2), ('belt', 3), ('skirt', 4))),
    ('suits/jacket.dmi', 'sweater', 'sweater', 'Jacket', 4, (('sweater', 1),)),
    ('suits/jacket.dmi', 'sweater', 'sweater_t', 'Jacket', 4, (('sweater_t', 1),)),
    ('suits/jacket.dmi', 'jacket_lawyer', 'jacket_lawyer', 'None', 4, (('suitjacket', 1),)),
    ('suits/jacket.dmi', 'jacket_lawyer', 'jacket_lawyer_t', 'None', 4, (('suitjacket_t', 1),)),
    ('suits/jacket.dmi', 'blazer', 'blazer', 'Jacket', 4, (('blazer', 1),)),
    ('suits/jacket.dmi', 'trenchcoat', 'trenchcoat', 'Labcoat', 4, (('trenchcoat', 1),)),
    ('suits/jacket.dmi', 'trenchcoat', 'trenchcoat_t', 'Labcoat', 4, (('trenchcoat_t', 1),)),
    ('suits/jacket.dmi', 'jacket_oversized', 'jacket_oversized', 'Jacket', 4, (('jacket_oversized', 1),)),
    ('suits/jacket.dmi', 'fancy_coat', 'fancy_coat', 'Labcoat', 4, (('fancy_fur', 1), ('fancy_coat', 2))),
    ('suits/labcoat.dmi', 'labcoat', 'labcoat_job', 'Labcoat', 4, (('labcoat_job', 1), ('sash', 2), ('shoulder', 3), ('back', 4))),
    ('suits/labcoat.dmi', 'labcoat', 'labcoat_job_t', 'Labcoat', 4, (('labcoat_job_t', 1), ('sash_t', 2), ('shoulder', 3), ('back_t', 4))),
    ('feet.dmi', 'sneakers', 'sneakers', 'Boots', 5, (('sneakers_back', 1), ('sneakers_front', 2))),
    ('feet.dmi', 'sneakers_orange', 'sneakers', 'Boots', 5, (('sneakers_back', 1), ('sneakers_front', 2))),
    ('feet.dmi', 'sneakers_orange', 'sneakers_chained', 'Boots', 5, (('sneakers_back', 1), ('sneakers_front', 2), ('sneakers_chained', 0))),
    ('feet.dmi', 'sneakers_marisa', 'sneakers', 'Boots', 5, (('sneakers_back', 1), ('sneakers_front', 2), ('sneakers_marisa', 0))),
    ('feet.dmi', 'glow_shoes', 'glow_shoes', 'None', 5, (('glow_shoes_back', 1), ('glow_shoes_front', 2))),
    ('feet.dmi', 'lizard_shoes', 'lizardboots', 'Boots', 5, (('lizardboots', 1), ('lizardboots_overlay', 0))),
    ('feet.dmi', 'jester_shoes', 'jester_map', 'None', 5, (('jester_a', 1), ('jester_b', 2), ('jester_bells', 0))),
    ('suits/costume.dmi', 'wellworn_shirt', 'wellworn_shirt', 'Tee', 4, (('worn_clean', 1),)),
    ('suits/costume.dmi', 'wellworn_shirt', 'wornout_shirt', 'Tee', 4, (('worn_out', 1),)),
    ('suits/costume.dmi', 'wellworn_shirt', 'messyworn_shirt', 'Tee', 4, (('worn_messy', 1),)),
    ('suits/costume.dmi', 'wellworn_shirt_skub', 'wellworn_shirt_pro_skub', 'Tee', 4, (('worn_out', 1), ('skub_overlay', 0))),
    ('suits/costume.dmi', 'wellworn_shirt_skub', 'wellworn_shirt_anti_skub', 'Tee', 4, (('worn_out', 1), ('anti_skub_overlay', 0))),
    ('suits/costume.dmi', 'wellworn_shirt_graphic', 'wellworn_shirt_gamer', 'Tee', 4, (('worn_clean', 1), ('nerd_overlay', 2), ('nerd_base', 0))),
    ('suits/costume.dmi', 'wellworn_shirt_graphic', 'wellworn_shirt_ian', 'Tee', 4, (('worn_clean', 1), ('ian_overlay', 2), ('ian_base', 0))),
    ('suits/costume.dmi', 'wornout_shirt_graphic', 'wornout_shirt_gamer', 'Tee', 4, (('worn_out', 1), ('nerd_overlay', 2), ('nerd_base', 0))),
    ('suits/costume.dmi', 'wornout_shirt_graphic', 'wornout_shirt_ian', 'Tee', 4, (('worn_out', 1), ('ian_overlay', 2), ('ian_base', 0))),
    ('suits/costume.dmi', 'messyworn_shirt_graphic', 'messyworn_shirt_gamer', 'Tee', 4, (('worn_messy', 1), ('nerd_overlay', 2), ('nerd_base', 0))),
    ('suits/costume.dmi', 'messyworn_shirt_graphic', 'messyworn_shirt_ian', 'Tee', 4, (('worn_messy', 1), ('ian_overlay', 2), ('ian_base', 0))),
    ('suits/costume.dmi', 'hawaiian_shirt', 'hawaiian_shirt', 'Shirt', 4, (('hawaiianbase', 1), ('hawaiianflowers', 2))),
    ('suits/costume.dmi', 'football_armor', 'football_armor', 'None', 4, (('football_armor', 1), ('football_number', 0))),
)


def fnv(raw):
    h = 14695981039346656037
    for b in raw:
        h = ((h ^ b) * 1099511628211) & 0xffffffffffffffff
    return h


def read_sheet(path):
    with Image.open(path) as im:
        meta = im.info.get('Description', '')
        w,h,cols,layout = _sheet_description(meta, im.size)
        sheet = im.convert('RGBA')
    if (w,h) != (32,32):
        raise ValueError(f'Unsupported preset dimensions: {path}')
    result = {}
    index = 0
    for block,(dirs,frames) in zip(re.split(r'^state\s*=', meta, flags=re.M)[1:],layout):
        state = block.splitlines()[0].strip().strip('"')
        raw=[]
        for j in range(dirs*frames):
            x,y=(index+j)%cols*32,(index+j)//cols*32
            raw.append(sheet.crop((x,y,x+32,y+32)).tobytes())
        index += dirs*frames
        if state in result:
            raise ValueError(f'Duplicate source state: {path}:{state}')
        result[state] = dirs,frames,raw
    return result


def compose(states, layers):
    """Symbolic topmost opaque pixel: (slot, native R,G,B). Slot zero is fixed."""
    symbols = [[None]*1024 for _ in range(4)]
    alpha = [bytearray(1024) for _ in range(4)]
    binary = True
    for state,slot in layers:
        dirs,frames,data=states[state]
        if dirs not in (1,4) or frames != 1 or not 0 <= slot <= 8:
            raise ValueError(f'Unsupported source state layout: {state}')
        for side in range(4):
            raw=data[side % dirs]
            for i in range(1024):
                r,g,b,a=raw[4*i:4*i+4]
                if not a: continue
                # For unsupported partial-alpha recipe our conservative
                # opacity silhouette is still a negative alias candidate.
                alpha[side][i]=255
                if a != 255: binary=False
                symbols[side][i]=(slot,r,g,b)
    return symbols,tuple(bytes(a) for a in alpha),binary


def hidden_slot_masks(states,layers):
    """Conservative silhouettes with one or more variable slots non-opaque.

    Binary final alpha does not itself prove every source colour was opaque:
    a hidden/transparent logo may lie entirely on an opaque shirt. For each
    proper subset, retain the native union of opaque source layers and fixed
    art as a negative. This also excludes a partial overlay entirely backed
    by other opaque layers. In particular a promoted recipe's own full mask
    can survive only when every palette slot contributes exclusive coverage.
    """
    slots=sorted({slot for _,slot in layers if slot})
    masks=set()
    for bits in range((1 << len(slots))-1):
        active={s for i,s in enumerate(slots) if bits & (1<<i)}
        _,alpha,_=compose(states,[(state,slot) for state,slot in layers if not slot or slot in active])
        masks.update(a for a in alpha if any(a))
    return masks


def collect(root):
    # Canonical garment UV fitting uses the exact regular human silhouette
    # reference in character_preset_reference.h. Never apply it for a changed
    # body source; the existing exact-native path remains available.
    body=root/BODY_REFERENCE
    if not body.is_file() or hashlib.sha256(body.read_bytes()).hexdigest() != BODY_REFERENCE_SHA:
        print('Preset proof disabled: missing/changed pinned source',BODY_REFERENCE)
        return [],set(),set(),{'source_guard': False}
    sheets={}
    for name,sha in SHEETS.items():
        path=root/SOURCE_ROOT/name
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != sha:
            print('Preset proof disabled: missing/changed pinned source',name)
            return [],set(),set(),{'source_guard': False}
        sheets[name]=read_sheet(path)
    groups=[]
    seen=set()
    veto_masks=set()
    hidden_masks=set()
    for sheet,config,state,cut,role,layers in RECIPES:
        try:
            symbols,alpha,binary=compose(sheets[sheet],layers)
            hidden_masks.update(hidden_slot_masks(sheets[sheet],layers))
        except (KeyError,ValueError) as e:
            # With unknown state layout we cannot exclude aliases with
            # another reviewed recipe. Refuse all dynamic proof.
            print('Preset proof disabled: unsupported reviewed configuration',config,state,e)
            return [],set(),set(),{'source_guard': False}
        if not binary or cut=='None':
            # A negative family can be known silhouette only: no promotion.
            veto_masks.update(a for a in alpha if any(a))
            continue
        key=(role,cut,tuple(tuple(s) for s in symbols))
        if key in seen: continue # exact duplicate config e.g. orange sneakers
        seen.add(key)
        expr=sorted({v for s in symbols for v in s if v is not None})
        if not expr or len(expr)>128 or not all(any(a) for a in alpha):
            veto_masks.update(a for a in alpha if any(a))
            continue
        ids={v:i for i,v in enumerate(expr)}
        frames=tuple(tuple((i,ids[v]) for i,v in enumerate(s) if v is not None) for s in symbols)
        groups.append((role,cut,expr,frames,alpha,f'{config}:{state}'))
    roles=defaultdict(set)
    for role,cut,expr,frames,alpha,label in groups:
        for a in alpha: roles[a].add(role)
    # All actual 32px native DMI frames are checked, not just clothing.
    # Cheap exact alpha shortlist first; fingerprint only matching frames.
    # A conflicting role/unknown source silhouette forbids that current
    # view even if a particular recolour could be fitted. An exact raw
    # native fingerprint never enters dynamic proof (native exact route
    # remains authoritative). Different-role candidate groups are also
    # vetoed, including shared silhouettes with unsupported templates.
    raw_veto=set()
    non_garment=set()
    paths=frames_count=hits=0
    role_names={3:'Uniform',4:'Outer',5:'Shoes',6:'Gloves'}
    for a,rset in roles.items():
        if len(rset)!=1: veto_masks.add(a)
    dynamic_veto={a for a in roles if fnv(a) in DYNAMIC_VETO}
    veto_masks.update(dynamic_veto)
    opacity_veto=hidden_masks.intersection(roles)
    veto_masks.update(opacity_veto)
    try:
        for folder in ('icons','modular_bandastation'):
            for path in sorted((root/folder).rglob('*.dmi')):
                with Image.open(path) as im:
                    meta=im.info.get('Description','')
                    # Check actual metadata for every sheet. Only 32x32
                    # frames can match; other dimensions do not collide.
                    w,h,cols,layout=_sheet_description(meta,im.size)
                    if (w,h)!=(32,32): continue
                    rgba=im.convert('RGBA')
                alpha_image=rgba.getchannel('A')
                source=path.relative_to(root).as_posix().lower()
                kind=family(source)
                paths+=1
                index=0
                for block,(dirs,count) in zip(re.split(r'^state\s*=',meta,flags=re.M)[1:],layout):
                    name=block.splitlines()[0].strip().strip('"')
                    label=tag(kind,name,source)
                    for j in range(dirs*count):
                        x,y=(index+j)%cols*32,(index+j)//cols*32
                        box=(x,y,x+32,y+32)
                        a=alpha_image.crop(box).tobytes()
                        frames_count+=1
                        if a not in roles: continue
                        hits+=1
                        raw_veto.add(fingerprint(rgba.crop(box)))
                        if not label or any(role_names[r]!=label[0] for r in roles[a]):
                            veto_masks.add(a)
                            non_garment.add(a)
                    index+=dirs*count
    except (OSError,ValueError) as exc:
        print('Preset proof disabled: incomplete global DMI alias scan:',exc)
        return [],set(),set(),{'source_guard':False}
    # Only candidate silhouettes matter; no dynamic source art outside
    # the pinned reviewed recipe roster is ever a positive entry.
    veto_masks.intersection_update(roles)
    stats={'source_guard':True,'groups':len(groups),'views':sum(len(a) for *_,a,_ in groups),
           'alpha_masks':len(roles),'veto_masks':len(veto_masks),'non_garment_masks':len(non_garment),
           'dynamic_veto_masks':len(dynamic_veto),
           'opacity_veto_masks':len(opacity_veto),
           'raw_veto':len(raw_veto),'scan_sheets':paths,'scan_frames':frames_count,'raw_hits':hits}
    return groups,raw_veto,{fnv(a) for a in veto_masks},stats



# Exact *authored*, deliberately finite pinned palette receipts. The alpha
# veto remains binding for all other raw art. The complete source inventory
# proof includes known competing GAGS recipes, partial palette alpha with
# IconForge's nearest rounding, nested/reference/animated alternatives,
# every native DMI exact RGBA alias and all four cardinal outputs. Matching
# hash alone is insufficient: the runtime independently renders and compares
# the actual visible source bytes before using this fixed source group.
EXACT_CORPUS = 'e49d1ca8a11a47b7e48e44b351e3e51a19c40a437fc54fbcb86f7b63b1695b70'
EXACT_CORPUS_COUNT = 2528
# The authored exception is tied to the audited *config namespace* too,
# not DMI bytes alone. Build from the verified text+asset source pin.
EXACT_CONFIG_ROOTS = (
    'code/datums/greyscale/config_types',
    'code/datums/greyscale/json_configs',
    'modular_bandastation/objects/code/greyscale/config_types',
)
EXACT_CONFIG_DEFINE = 'code/__DEFINES/species_clothing_paths.dm'
EXACT_CONFIG_COUNT = 258
EXACT_CONFIG_DIGEST = '69ceb82593b17c6e9177ae829ea3ce886479daa5adca86b3ee82efbca17d74f8'
EXACT_AUTHORED = (
    ('sneakers:sneakers',5,'Boots',('2d2d33','ffffff'),
     (0x2e242746f7ea62e5,0x5e604f90f393ef95,0xb6d9db4b6377771f,0x2306bccb5b4d5b07)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('b3b3b3',),
     (0xbc3443295838fd1a,0x2c4222ad1d547f43,0x0ee880d129d4bd75,0x8e311a133fadfe75)),
)


def exact_tree(root,paths,count,expected):
    # Commit metadata inventory proof: each Git-blob SHA1, byte size and
    # case-sensitive relative path. Failed/missing/changed reads never grant
    # an authored palette exception (the ordinary catalogue still works).
    files=sorted((p.relative_to(root).as_posix(),p) for p in paths)
    if len(files)!=count:return False
    digest=hashlib.sha256()
    try:
        for name,p in files:
            if not p.is_file() or p.is_symlink():return False
            raw=p.read_bytes()
            blob=hashlib.sha1(f'blob {len(raw)}\0'.encode()+raw).hexdigest()
            digest.update(name.encode()+b'\0'+f'{blob}:{len(raw)}'.encode()+b'\n')
    except OSError:return False
    return digest.hexdigest()==expected


def exact_corpus(root):
    # Case-insensitive suffix check catches additional DMI files even on
    # case-sensitive hosts. Complete text config roots/defines also pinned.
    paths=(p for folder in ('icons','modular_bandastation') for p in (root/folder).rglob('*')
           if p.suffix.lower()=='.dmi' and p.is_file())
    if not exact_tree(root,paths,EXACT_CORPUS_COUNT,EXACT_CORPUS):return False
    metadata=[p for folder in EXACT_CONFIG_ROOTS for p in (root/folder).rglob('*')
              if p.suffix.lower() in ('.dm','.json') and p.is_file()]
    metadata.append(root/EXACT_CONFIG_DEFINE)
    return exact_tree(root,metadata,EXACT_CONFIG_COUNT,EXACT_CONFIG_DIGEST)


def fixed_authored_palettes(root,groups,raw_veto):
    # Any changed/missing/added asset or config revokes the finite proof (ordinary
    # exact-source and symbolic paths are unchanged). Re-render the source
    # expressions and verify all four pinned RGBA fingerprints and raw
    # collision veto. No raw image or alternate sprite is persisted here.
    if not groups:return []
    if not exact_corpus(root):
        print('Authored palette proof disabled: exact pinned DMI and GAGS config inventories required')
        return []
    fixed=[]
    for label,role,cut,colors,keys in EXACT_AUTHORED:
        matches=[(i,g) for i,g in enumerate(groups,1)
                 if g[0]==role and g[1]==cut and g[-1]==label]
        if len(matches)!=1 or len(set(keys))!=4 or set(keys)&raw_veto:continue
        i,g=matches[0];expr,frames=g[2],g[3]
        palette=[bytes.fromhex(x) for x in colors]
        if any(slot>len(palette) for slot,*_ in expr):continue
        actual=[]
        for frame in frames:
            raw=bytearray(4096)
            for pos,e in frame:
                slot,r,gc,b=expr[e]
                rgb=(r,gc,b)
                if slot:rgb=tuple(x*c//255 for x,c in zip(rgb,palette[slot-1]))
                raw[4*pos:4*pos+4]=bytes((*rgb,255))
            actual.append(fnv(raw))
        if tuple(actual)!=keys:continue
        # RGB is packed like runtime source palette slots (R low byte).
        packed=[int.from_bytes(c,'little') for c in palette]
        fixed.append((i,tuple(keys),tuple(packed)))
    return fixed


def write_table(groups,raw_veto,alpha_veto,output,fixed=()):
    expr=[];pixels=[];gg=[];entries=[]
    for i,(role,cut,e,frames,alpha,label) in enumerate(groups,1):
        off=len(expr);expr.extend(e)
        ff=[]
        for side,(f,a) in enumerate(zip(frames,alpha)):
            ff.append((len(pixels),len(f)));pixels.extend(f)
            entries.append((fnv(a),i,side))
        gg.append((role,cut,off,len(e),ff,label))
    if len(expr)>=65535 or len(groups)>=65535 or len(pixels)>=2**32-1:
        raise ValueError('Preset catalogue exceeds compact C++ index limits')
    pending=output.with_suffix(output.suffix+'.tmp')
    with pending.open('w',encoding='ascii',newline='\n') as f:
        f.write('// Generated symbolic GAGS source proof; not a generated palette or hidden equipment.\n')
        f.write('inline constexpr Expr expressions[] = {{0,0,0,0},\n')
        for e in expr: f.write('{%d,%d,%d,%d},\n'%e)
        f.write('};\ninline constexpr Pixel pixels[] = {{0,0},\n')
        for p in pixels: f.write('{%d,%d},\n'%p)
        f.write('};\ninline constexpr Group groups[] = {{},\n')
        for role,cut,off,n,ff,label in gg:
            f.write(f'{{Cut::{cut},{role},{off+1},{n},{{')
            f.write(','.join('{%d,%d}'%(o+1,c) for o,c in ff))
            f.write('}}, // '+label+'\n')
        f.write('};\ninline constexpr Entry entries[] = {{0,0,0},\n')
        for h,i,d in sorted(entries): f.write(f'{{0x{h:016x}ull,{i},{d}}},\n')
        f.write('};\ninline constexpr uint64_t rawVeto[] = {0,\n')
        for h in sorted(raw_veto): f.write(f'0x{h:016x}ull,\n')
        f.write('};\ninline constexpr uint64_t alphaVeto[] = {0,\n')
        for h in sorted(alpha_veto): f.write(f'0x{h:016x}ull,\n')
        f.write('};\n')
        f.write('#define PRIMERA_FIXED_AUTHORED_PALETTES 1\n')
        f.write('inline constexpr FixedPalette fixedPalettes[] = {{},\n')
        for group,keys,colors in fixed:
            f.write(f'{{{group},{len(colors)},{{')
            f.write(','.join(f'0x{h:016x}ull' for h in keys))
            f.write('},{'+','.join(f'0x{c:06x}u' for c in colors)+'}},\n')
        f.write('};\n')
    pending.replace(output)


def compile_clothing_presets(root, output):
    groups,raw,alpha,stats=collect(root)
    fixed=fixed_authored_palettes(root,groups,raw)
    write_table(groups,raw,alpha,output,fixed)
    stats['fixed_authored_palettes']=len(fixed)
    stats['fixed_authored_keys']=4*len(fixed)
    print('Clothing preset proof:',stats,'->',output)
    return stats


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root',type=Path,default=default_assets_root(__file__))
    args=parser.parse_args()
    compile_clothing_presets(args.assets_root,Path(__file__).with_name('clothing_presets.generated.h'))
