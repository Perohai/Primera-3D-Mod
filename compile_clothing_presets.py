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
    ('suits/jacket.dmi', 'trenchcoat', 'trenchcoat', 'DrapedCoat', 4, (('trenchcoat', 1),)),
    ('suits/jacket.dmi', 'trenchcoat', 'trenchcoat_t', 'DrapedCoat', 4, (('trenchcoat_t', 1),)),
    ('suits/jacket.dmi', 'jacket_oversized', 'jacket_oversized', 'Jacket', 4, (('jacket_oversized', 1),)),
    ('suits/jacket.dmi', 'fancy_coat', 'fancy_coat', 'Labcoat', 4, (('fancy_fur', 1), ('fancy_coat', 2))),
    ('suits/labcoat.dmi', 'labcoat', 'labcoat_job', 'Labcoat', 4, (('labcoat_job', 1), ('sash', 2), ('shoulder', 3), ('back', 4))),
    ('suits/labcoat.dmi', 'labcoat', 'labcoat_job_t', 'Labcoat', 4, (('labcoat_job_t', 1), ('sash_t', 2), ('shoulder', 3), ('back_t', 4))),
    ('feet.dmi', 'sneakers', 'sneakers', 'Boots', 5, (('sneakers_back', 1), ('sneakers_front', 2))),
    ('feet.dmi', 'sneakers_orange', 'sneakers', 'Boots', 5, (('sneakers_back', 1), ('sneakers_front', 2))),
    ('feet.dmi', 'sneakers_orange', 'sneakers_chained', 'LinkedFootwear', 5, (('sneakers_back', 1), ('sneakers_front', 2), ('sneakers_chained', 0))),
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
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('3f3f3f',),
     (0x591c39dfc90014bd,0x02da81bed4ce10cc,0x74a7812cc623eecc,0x7aebd5bc065e0c44)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('52aecc',),
     (0xc0773edc4c85092e,0x2261cce1f36f5429,0xfe6f016ed660ebc1,0xd3393498579b4df5)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('a17229',),
     (0x35f8996b1b5ba0f4,0x7bc9421190fe6941,0xa24e84ae1bf663f5,0x7940a20c6d1cd099)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('3285ba',),
     (0x15b4f97d650d6998,0x371203a70630e7f4,0x5d35df9e3940f364,0x5cff6ec27427c9f4)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('6fbc22',),
     (0xb2b22600008e8cc7,0x91cc17970d3db61f,0xd95accc01291e4df,0x2089ecc6a0d16bdb)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('9ed63a',),
     (0x8014309d27afa831,0xd89b6c7b41bbd1aa,0x8b82b14cc332c682,0x697b3b62ac3710b2)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('b3b3b3',),
     (0x1df828e5ff2e3991,0xf96b5cc6f7c44917,0xf3663d1bf3254fb7,0x3d07093be49a27ef)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('c59431',),
     (0x50247d45e14dc6f3,0x5b3dd8606947c37f,0xa2990e6388787723,0x2755d28919f629df)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('9f70cc',),
     (0x8e1773acbea6b3bb,0xa68fd14441dba538,0x107a3b6075ee2cd0,0xea3823736331aea0)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('cc295f',),
     (0x91ee2567d233b3fe,0xc16327b4588b945e,0x2f5b5622a2d0c4ee,0x357f498ceec789be)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('ff8c19',),
     (0x33d3c32b7756105e,0xb7a4d02f50f43740,0x5aaf20cde6f8b1d0,0x83baed0e43388780)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('ffa69b',),
     (0xdbe79c855a782e58,0xb08208651e78534b,0xd1808ae8e0f48937,0x69fe8f4f9b517587)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('eb0c07',),
     (0x1aee3aa0573b2214,0x42fffe3f048fd4b5,0x9c682b950490bf4d,0x98180bc9e56ae43d)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('77f3b7',),
     (0xc9fa6382ec983247,0x5e005e2f2f8bc70c,0x0043006ca57403b8,0x7119c58444a4dcd4)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('ffffff',),
     (0xaa54e7d6472fefa7,0x97e75536538b09bb,0x829b2ab8bffd940f,0xa8cbca6f5b22ab13)),
    ('jumpsuit_worn:jumpskirt',3,'Skirt',('ffe14d',),
     (0x65bf44ccc9fb1aa5,0x83151852e8eba724,0xe0484c3f1813db94,0x30e4039024a243a4)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('3f3f3f',),
     (0xc5a333841c91f245,0x029a1754bd5ea234,0x8c893d49be0cbfe4,0xafd0fcc79a94182c)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('52aecc',),
     (0xb021361b5638cfc9,0xaafeb2bb8a271b98,0x5b6a0b836eb780ae,0xa82b624ba40fbdea)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('a17229',),
     (0x81562542db640133,0x7ad3e8392ea6b202,0x5a2597c2fa9ff0eb,0x59dc0dbfe2ae5f27)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('3285ba',),
     (0xe9d93b2a8132075b,0xeecbef95051d7fb2,0x87e0ea8dfdf61ce7,0xb7475713d49b530f)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('6fbc22',),
     (0x7259fae59791d43e,0xe4114940305dd42b,0x2fd8a445f186abb4,0xfe4fab7741f9c0b0)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('9ed63a',),
     (0xa258623b3e074734,0x3fbcd820f2bf0785,0x7bb0f592de623e53,0xb9c8c2399ad4e983)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('c59431',),
     (0x22fa14b22ccecb7b,0xa23de94b0e0820ea,0xef324e942fb7f584,0x260e50a16dfb1a00)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('9f70cc',),
     (0xef73c7ff89f657c3,0xfea12d070356cac6,0xaab071bcffc82612,0xcda49e8610203182)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('cc295f',),
     (0x43f9bf3b914f9a6e,0x2b1f242a2083288b,0x3996aa3eef9caf21,0xf9a8c89359e7c509)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('ff8c19',),
     (0x5e084f763d7e6d52,0x1378ff9af81e63db,0x72613703ec19ce63,0x302712f2cf5c5c63)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('ffa69b',),
     (0xa43aae8b3cd86065,0x7ecabd3fd0b31298,0x03a8591f0a6fd302,0xc52c0a886c54d36a)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('eb0c07',),
     (0x09d885a68fcf5ba9,0x8af173d3195d9990,0x154581dbb3758c66,0x64fe87677abe6ebe)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('77f3b7',),
     (0xfcaaa9b07d857201,0x88e5dfc94ef526bc,0x0166393e2cb37b63,0xfdc0c33bf22aae6f)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('ffffff',),
     (0xab438cf6419cbbce,0x013a5f1db2b8e2b7,0x40bd31bb8503cca3,0x99b85e99beff7eb7)),
    ('jumpsuit_worn:jumpsuit',3,'Uniform',('ffe14d',),
     (0xd9ffe3b10a57c3b5,0xc879011768cfa148,0x1d8021d0a1a5ae53,0x33d83657dbeff973)),
)


# Exact received keys plus conservative corresponding-direction alternate
# alpha unions for 32 authored source palettes and two static rainbow cuts.
# Proof: known pinned female mask namespace, 25 orientations, all 136
# observed aliases same role/cut/source, zero cross-source/complex conflict.
# The actual current RGBA remains exact; this is NOT exact hidden opacity.
FIT_SOURCE_FILES = (
    'code/__DEFINES/inventory.dm',
    'code/modules/clothing/under/_under.dm',
    'code/modules/clothing/under/color.dm',
    'code/modules/mob/living/carbon/human/human_update_icons.dm',
    'modular_bandastation/datums/female_uniform_datum.dm',
    'modular_bandastation/objects/code/items/clothing/under/under.dm',
)
FIT_SOURCE_DIGEST='08eba58ff12af8e397cff512f19ffc3629f7f30eef67cc5f502890079e44a4d8'
FIT_MASK_FILES = (
    ('icons/mob/clothing/under/masking_helpers.dmi',('female_full','female_top','female_no_breasts','female_top_no_breasts')),
    ('modular_bandastation/mobs/icons/clothing/masking_helpers.dmi',('female_turtleneck','female_rus_army')),
)
FIT_RECEIPTS = (
    ('jumpsuit_worn:jumpskirt','3285ba',(
        ((0xd5c6f9225d0a0f40,0x05ef501a45cb422c,0x08e6cd168b3f5f1f,0x87a9429e6b6714db),12),
        ((0xd5c6f9225d0a0f40,0x05ef501a45cb422c,0x08e6cd168b3f5f1f,0x87a9429e6b6714db),12),
        ((0xd5c6f9225d0a0f40,0x05ef501a45cb422c,0x27562ec93d6f5c48,0xc06afff54ecd3e88),3),
        ((0xd5c6f9225d0a0f40,0x05ef501a45cb422c,0x27562ec93d6f5c48,0xc06afff54ecd3e88),3),
    )),
    ('jumpsuit_worn:jumpskirt','3f3f3f',(
        ((0x1a723bec87316f55,0xf0863e8a78553e6c,0xde1f318193f1a458,0xd779838df125f97c),12),
        ((0x1a723bec87316f55,0xf0863e8a78553e6c,0xde1f318193f1a458,0xd779838df125f97c),12),
        ((0x1a723bec87316f55,0xf0863e8a78553e6c,0x43a0e3d2523cfb84,0x53be90bce45c429c),3),
        ((0x1a723bec87316f55,0xf0863e8a78553e6c,0x43a0e3d2523cfb84,0x53be90bce45c429c),3),
    )),
    ('jumpsuit_worn:jumpskirt','52aecc',(
        ((0x030598d9d08df7ae,0x7e627d85df5b4b29,0xecd761d71323b242,0x5203a55b2a068dbe),12),
        ((0x030598d9d08df7ae,0x7e627d85df5b4b29,0xecd761d71323b242,0x5203a55b2a068dbe),12),
        ((0x030598d9d08df7ae,0x7e627d85df5b4b29,0x797dedc42e21140d,0xf9f021cf20b3a651),3),
        ((0x030598d9d08df7ae,0x7e627d85df5b4b29,0x797dedc42e21140d,0xf9f021cf20b3a651),3),
    )),
    ('jumpsuit_worn:jumpskirt','6fbc22',(
        ((0x2bc7c29e085a4f03,0x23ee1499885b4697,0xd440b402209d2a84,0x7e944ec4fe65e430),12),
        ((0x2bc7c29e085a4f03,0x23ee1499885b4697,0xd440b402209d2a84,0x7e944ec4fe65e430),12),
        ((0x2bc7c29e085a4f03,0x23ee1499885b4697,0x5154689e5ae3756f,0xf082957217fe5753),3),
        ((0x2bc7c29e085a4f03,0x23ee1499885b4697,0x5154689e5ae3756f,0xf082957217fe5753),3),
    )),
    ('jumpsuit_worn:jumpskirt','77f3b7',(
        ((0x1631ee19d1338583,0xc0ed48748db42630,0x4162862775a5c22b,0xcef7d834070d368b),12),
        ((0x1631ee19d1338583,0xc0ed48748db42630,0x4162862775a5c22b,0xcef7d834070d368b),12),
        ((0x1631ee19d1338583,0xc0ed48748db42630,0x85c4cbbf4b082710,0xc3de0068f68a5ad8),3),
        ((0x1631ee19d1338583,0xc0ed48748db42630,0x85c4cbbf4b082710,0xc3de0068f68a5ad8),3),
    )),
    ('jumpsuit_worn:jumpskirt','9ed63a',(
        ((0x911c309fe95b449d,0x9a72e45f9344539e,0x259ee8f1733d8283,0x7f9870dc9f7f681f),12),
        ((0x911c309fe95b449d,0x9a72e45f9344539e,0x259ee8f1733d8283,0x7f9870dc9f7f681f),12),
        ((0x911c309fe95b449d,0x9a72e45f9344539e,0xb831ed318a216c3a,0xff0b07501b6f471a),3),
        ((0x911c309fe95b449d,0x9a72e45f9344539e,0xb831ed318a216c3a,0xff0b07501b6f471a),3),
    )),
    ('jumpsuit_worn:jumpskirt','9f70cc',(
        ((0x7da1bff4e5a268f3,0x96b46dbe3d5e8934,0x8ec402dfa0e8ea46,0xe898aaad39d2ae36),12),
        ((0x7da1bff4e5a268f3,0x96b46dbe3d5e8934,0x8ec402dfa0e8ea46,0xe898aaad39d2ae36),12),
        ((0x7da1bff4e5a268f3,0x96b46dbe3d5e8934,0xf087508bae421a50,0x432d80c2a397ebe0),3),
        ((0x7da1bff4e5a268f3,0x96b46dbe3d5e8934,0xf087508bae421a50,0x432d80c2a397ebe0),3),
    )),
    ('jumpsuit_worn:jumpskirt','a17229',(
        ((0xa861ee606041032c,0x15f456090a22af35,0xc9f07994719a7ca7,0xc17a5fa797885427),12),
        ((0xa861ee606041032c,0x15f456090a22af35,0xc9f07994719a7ca7,0xc17a5fa797885427),12),
        ((0xa861ee606041032c,0x15f456090a22af35,0xcda1a37de423f2a9,0xf3bb5fb68434f73d),3),
        ((0xa861ee606041032c,0x15f456090a22af35,0xcda1a37de423f2a9,0xf3bb5fb68434f73d),3),
    )),
    ('jumpsuit_worn:jumpskirt','b3b3b3',(
        ((0xc3a492d858e40e31,0xd4132ea9f89f0a27,0xc6c5f4d83b710c85,0x19dde13237e6d6a5),12),
        ((0xc3a492d858e40e31,0xd4132ea9f89f0a27,0xc6c5f4d83b710c85,0x19dde13237e6d6a5),12),
        ((0xc3a492d858e40e31,0xd4132ea9f89f0a27,0xc302cffe1a4d622f,0xac5456017916d753),3),
        ((0xc3a492d858e40e31,0xd4132ea9f89f0a27,0xc302cffe1a4d622f,0xac5456017916d753),3),
    )),
    ('jumpsuit_worn:jumpskirt','c59431',(
        ((0x93224454d8761a47,0xf9c7d89b84a52a0b,0x676ec60bbd63bb40,0x40d843439d7944f0),12),
        ((0x93224454d8761a47,0xf9c7d89b84a52a0b,0x676ec60bbd63bb40,0x40d843439d7944f0),12),
        ((0x93224454d8761a47,0xf9c7d89b84a52a0b,0xfb6a158cb222d37f,0xd18a2a41da1edccb),3),
        ((0x93224454d8761a47,0xf9c7d89b84a52a0b,0xfb6a158cb222d37f,0xd18a2a41da1edccb),3),
    )),
    ('jumpsuit_worn:jumpskirt','cc295f',(
        ((0x890bde6fb0884a36,0xe26c8f68c9fd852a,0x02bf82af9a3be6ed,0x42ba1f5acc227335),12),
        ((0x890bde6fb0884a36,0xe26c8f68c9fd852a,0x02bf82af9a3be6ed,0x42ba1f5acc227335),12),
        ((0x890bde6fb0884a36,0xe26c8f68c9fd852a,0x1b93d098337a7056,0x71d3b793dc3f63ba),3),
        ((0x890bde6fb0884a36,0xe26c8f68c9fd852a,0x1b93d098337a7056,0x71d3b793dc3f63ba),3),
    )),
    ('jumpsuit_worn:jumpskirt','eb0c07',(
        ((0xdcb9c093ea19b544,0x766bd1c6db415f0d,0xf528a203ae94c78a,0x04599ea34aff615a),12),
        ((0xdcb9c093ea19b544,0x766bd1c6db415f0d,0xf528a203ae94c78a,0x04599ea34aff615a),12),
        ((0xdcb9c093ea19b544,0x766bd1c6db415f0d,0x2217d7475e8672c9,0x74d939b563728189),3),
        ((0xdcb9c093ea19b544,0x766bd1c6db415f0d,0x2217d7475e8672c9,0x74d939b563728189),3),
    )),
    ('jumpsuit_worn:jumpskirt','ff8c19',(
        ((0x1e83a07fe5cce13e,0x42d0a22a31f04ce4,0x6efc323d34a981af,0x9d5345bb8f6e717f),12),
        ((0x1e83a07fe5cce13e,0x42d0a22a31f04ce4,0x6efc323d34a981af,0x9d5345bb8f6e717f),12),
        ((0x1e83a07fe5cce13e,0x42d0a22a31f04ce4,0x5839d7bcc8c0e9a0,0x0eaf559b8c4612e4),3),
        ((0x1e83a07fe5cce13e,0x42d0a22a31f04ce4,0x5839d7bcc8c0e9a0,0x0eaf559b8c4612e4),3),
    )),
    ('jumpsuit_worn:jumpskirt','ffa69b',(
        ((0x42cc3151aea61a98,0x52bdea210842475b,0x4de666969c4f1dfe,0x26f319d20dad646a),12),
        ((0x42cc3151aea61a98,0x52bdea210842475b,0x4de666969c4f1dfe,0x26f319d20dad646a),12),
        ((0x42cc3151aea61a98,0x52bdea210842475b,0xfd26d806feb0f057,0x9c196afa68e27f33),3),
        ((0x42cc3151aea61a98,0x52bdea210842475b,0xfd26d806feb0f057,0x9c196afa68e27f33),3),
    )),
    ('jumpsuit_worn:jumpskirt','ffe14d',(
        ((0x416d8920c573a069,0xa5e89338ecb4820c,0x55cc7bf081566bab,0x1dd05c270fdff4f3),12),
        ((0x416d8920c573a069,0xa5e89338ecb4820c,0x55cc7bf081566bab,0x1dd05c270fdff4f3),12),
        ((0x416d8920c573a069,0xa5e89338ecb4820c,0xad5c0c2d7e7ff6cc,0xf59b8ef020589534),3),
        ((0x416d8920c573a069,0xa5e89338ecb4820c,0xad5c0c2d7e7ff6cc,0xf59b8ef020589534),3),
    )),
    ('jumpsuit_worn:jumpskirt','ffffff',(
        ((0x46a8d835879361eb,0xbd5c9b8c6b87930f,0xe2ed32c742f1b1db,0x5710669d1ba17e93),12),
        ((0x46a8d835879361eb,0xbd5c9b8c6b87930f,0xe2ed32c742f1b1db,0x5710669d1ba17e93),12),
        ((0x46a8d835879361eb,0xbd5c9b8c6b87930f,0x83fa100785b3793f,0x7f6bdb8e06995117),3),
        ((0x46a8d835879361eb,0xbd5c9b8c6b87930f,0x83fa100785b3793f,0x7f6bdb8e06995117),3),
    )),
    ('jumpsuit_worn:jumpsuit','3285ba',(
        ((0x2f067ea25d1040f4,0xb05fd10aca3598b1,0xc9b639db5d4e79c3,0xde532186bdfd5487),12),
        ((0x2f067ea25d1040f4,0xb05fd10aca3598b1,0xc9b639db5d4e79c3,0xde532186bdfd5487),12),
        ((0xb761715e00c76df3,0x431571fcc4990c8a,0x3445c2d29a0badc3,0xedbd37d3185e67a3),3),
        ((0xb761715e00c76df3,0x431571fcc4990c8a,0x3445c2d29a0badc3,0xedbd37d3185e67a3),3),
    )),
    ('jumpsuit_worn:jumpsuit','3f3f3f',(
        ((0x2b1035e62fab44b5,0xbf3019d1938ed33c,0xe08960f943778ca8,0x3d476226654055bc),12),
        ((0x2b1035e62fab44b5,0xbf3019d1938ed33c,0xe08960f943778ca8,0x3d476226654055bc),12),
        ((0x1cdd1790437e12cd,0xe4d4a4cd400323d4,0xfd64c99c218cf20c,0x93f5c6c867801414),3),
        ((0x1cdd1790437e12cd,0xe4d4a4cd400323d4,0xfd64c99c218cf20c,0x93f5c6c867801414),3),
    )),
    ('jumpsuit_worn:jumpsuit','52aecc',(
        ((0xd6d338bf861ea4ea,0x3f0be5a890d52973,0xdb419f6728950f32,0x938f153c2f044666),12),
        ((0xd6d338bf861ea4ea,0x3f0be5a890d52973,0xdb419f6728950f32,0x938f153c2f044666),12),
        ((0xb47e1d620b3f7c49,0x06ff635f76131298,0x61b028662f862962,0x71604a7b40ca2b8e),3),
        ((0xb47e1d620b3f7c49,0x06ff635f76131298,0x61b028662f862962,0x71604a7b40ca2b8e),3),
    )),
    ('jumpsuit_worn:jumpsuit','6fbc22',(
        ((0x94201b8b7973a729,0x632a03f0732c2ca4,0x8e87a55648a63e24,0xbcf10084e1c52cf4),12),
        ((0x94201b8b7973a729,0x632a03f0732c2ca4,0x8e87a55648a63e24,0xbcf10084e1c52cf4),12),
        ((0x68491df3ffa19ffa,0xa053bfef839a7293,0x8b14297130729d04,0x4cc26528cb93bb20),3),
        ((0x68491df3ffa19ffa,0xa053bfef839a7293,0x8b14297130729d04,0x4cc26528cb93bb20),3),
    )),
    ('jumpsuit_worn:jumpsuit','77f3b7',(
        ((0x4f6607aafc3c06aa,0x61d29522d256cdd7,0xcb62af355c35843b,0x0f1ba3e9960027df),12),
        ((0x4f6607aafc3c06aa,0x61d29522d256cdd7,0xcb62af355c35843b,0x0f1ba3e9960027df),12),
        ((0x08d9a804f671238d,0x9f0726d44165eae8,0x3420524bad30d38b,0xb76cc9859bd7ef83),3),
        ((0x08d9a804f671238d,0x9f0726d44165eae8,0x3420524bad30d38b,0xb76cc9859bd7ef83),3),
    )),
    ('jumpsuit_worn:jumpsuit','9ed63a',(
        ((0xd5e47b5cd941ebf1,0x31434c17e3a574f0,0xa4a797616f8e904f,0x7d0775f99f5f39a3),12),
        ((0xd5e47b5cd941ebf1,0x31434c17e3a574f0,0xa4a797616f8e904f,0x7d0775f99f5f39a3),12),
        ((0x2b716e9d2d6aeef0,0x2d82ec27f282a431,0x45afb6c3312fe47b,0x288f4b01cc42253b),3),
        ((0x2b716e9d2d6aeef0,0x2d82ec27f282a431,0x45afb6c3312fe47b,0x288f4b01cc42253b),3),
    )),
    ('jumpsuit_worn:jumpsuit','9f70cc',(
        ((0xdc5ec79e9837b2bd,0x5a4b1baa81abc710,0xb95ecf7989243626,0xfff08ff366f677c6),12),
        ((0xdc5ec79e9837b2bd,0x5a4b1baa81abc710,0xb95ecf7989243626,0xfff08ff366f677c6),12),
        ((0x68593c08d18c16bb,0x7944df457f45e0da,0x69a432d378155e92,0xfb676b5fe731e72a),3),
        ((0x68593c08d18c16bb,0x7944df457f45e0da,0x69a432d378155e92,0xfb676b5fe731e72a),3),
    )),
    ('jumpsuit_worn:jumpsuit','a17229',(
        ((0xf1a361bb1f497a01,0xfa9ce31343d2bad8,0x88e1d3978f33afcf,0x619ff92f0c563a57),12),
        ((0xf1a361bb1f497a01,0xfa9ce31343d2bad8,0x88e1d3978f33afcf,0x619ff92f0c563a57),12),
        ((0xae85c77ca77248cb,0x5d0b1d168e37937e,0x9e011a362b0f9c5f,0xbe08e4a8b883d873),3),
        ((0xae85c77ca77248cb,0x5d0b1d168e37937e,0x9e011a362b0f9c5f,0xbe08e4a8b883d873),3),
    )),
    ('jumpsuit_worn:jumpsuit','b3b3b3',(
        ((0xb65bf1500aa8298c,0x41add2f5fae7a735,0x983d7396d3b4257d,0xf2eebdfd2a4fe619),12),
        ((0xb65bf1500aa8298c,0x41add2f5fae7a735,0x983d7396d3b4257d,0xf2eebdfd2a4fe619),12),
        ((0x6bf78c8b89abfdfa,0xb070e11f1effe893,0xec0c68554b4362dd,0x97940526916401f1),3),
        ((0x6bf78c8b89abfdfa,0xb070e11f1effe893,0xec0c68554b4362dd,0x97940526916401f1),3),
    )),
    ('jumpsuit_worn:jumpsuit','c59431',(
        ((0xe6cdfea03e60ff3c,0xdaa7b3c9c07c560d,0xcd876b278c851860,0xe7fd04f5d1e9ee8c),12),
        ((0xe6cdfea03e60ff3c,0xdaa7b3c9c07c560d,0xcd876b278c851860,0xe7fd04f5d1e9ee8c),12),
        ((0x56393f21535abeaf,0xcb2f6f7d3b0eabae,0x210fbc14c59fd1c8,0x673ad3ef5889a9e4),3),
        ((0x56393f21535abeaf,0xcb2f6f7d3b0eabae,0x210fbc14c59fd1c8,0x673ad3ef5889a9e4),3),
    )),
    ('jumpsuit_worn:jumpsuit','cc295f',(
        ((0x30e4c3898aaa9911,0xe116c5bd9b82dc24,0x8c161d31883c4925,0x0a292aabd6ed703d),12),
        ((0x30e4c3898aaa9911,0xe116c5bd9b82dc24,0x8c161d31883c4925,0x0a292aabd6ed703d),12),
        ((0x630de8a3b2a1a966,0x935a997bca74b1ff,0xab798a0f53e3ad09,0xd244efabd7fa9e5d),3),
        ((0x630de8a3b2a1a966,0x935a997bca74b1ff,0xab798a0f53e3ad09,0xd244efabd7fa9e5d),3),
    )),
    ('jumpsuit_worn:jumpsuit','eb0c07',(
        ((0x956bfe50eb5500ee,0x67e9fdde9b872a57,0xbd9ef52c0927582a,0x729e8abdff7cd82e),12),
        ((0x956bfe50eb5500ee,0x67e9fdde9b872a57,0xbd9ef52c0927582a,0x729e8abdff7cd82e),12),
        ((0xcd14a5d9e80d62b9,0xfc057f2b058f09f8,0xefdc812198e9aff2,0x21d0d19695ab3272),3),
        ((0xcd14a5d9e80d62b9,0xfc057f2b058f09f8,0xefdc812198e9aff2,0x21d0d19695ab3272),3),
    )),
    ('jumpsuit_worn:jumpsuit','ff8c19',(
        ((0x83745f7c287b0d91,0x7a7fde1010fc833c,0xd3e088c4c510598f,0xc9056d0e700bb5d7),12),
        ((0x83745f7c287b0d91,0x7a7fde1010fc833c,0xd3e088c4c510598f,0xc9056d0e700bb5d7),12),
        ((0xe230fd76f3e8f9b2,0x1de21ff1595bed17,0xd0ad2c4da83cab93,0x36509fe80d10a047),3),
        ((0xe230fd76f3e8f9b2,0x1de21ff1595bed17,0xd0ad2c4da83cab93,0x36509fe80d10a047),3),
    )),
    ('jumpsuit_worn:jumpsuit','ffa69b',(
        ((0x14a3fa889c37a93c,0x45a3bb6e09ff7a81,0x26a3fd896b792ab2,0x37738c33c529bbbe),12),
        ((0x14a3fa889c37a93c,0x45a3bb6e09ff7a81,0x26a3fd896b792ab2,0x37738c33c529bbbe),12),
        ((0xd5253691fb7173a5,0xcd3a06d958db5848,0xad7a7a9c7aa11ca2,0xe22dbe066358af6e),3),
        ((0xd5253691fb7173a5,0xcd3a06d958db5848,0xad7a7a9c7aa11ca2,0xe22dbe066358af6e),3),
    )),
    ('jumpsuit_worn:jumpsuit','ffe14d',(
        ((0x0252b1c29abf3aaa,0x8cfd3489c3fcacbb,0x90d20c5ba4bed743,0xb111f5f1511cd03b),12),
        ((0x0252b1c29abf3aaa,0x8cfd3489c3fcacbb,0x90d20c5ba4bed743,0xb111f5f1511cd03b),12),
        ((0xaacb56e214df0d49,0x67e9d235005912c0,0x02c10d52d354f1fb,0xd683c5ab2e1a7663),3),
        ((0xaacb56e214df0d49,0x67e9d235005912c0,0x02c10d52d354f1fb,0xd683c5ab2e1a7663),3),
    )),
    ('jumpsuit_worn:jumpsuit','ffffff',(
        ((0x0bebcab792f71302,0x83975de506f2a38f,0x7d4c7e9c0e292443,0xd58e534bd8763e27),12),
        ((0x0bebcab792f71302,0x83975de506f2a38f,0x7d4c7e9c0e292443,0xd58e534bd8763e27),12),
        ((0x0a24491c1eb0d6fa,0xd4c5ea0b8422c7cb,0x08bf2ee6435e8c73,0x539e822efb33a87b),3),
        ((0x0a24491c1eb0d6fa,0xd4c5ea0b8422c7cb,0x08bf2ee6435e8c73,0x539e822efb33a87b),3),
    )),
    ('static:rainbow','',(
        ((0x6f1077e9d40c588a,0x3b13ff52097f5c7d,0x5b894f1ed5ad347d,0x84e736e68fb82c71),12),
        ((0x6f1077e9d40c588a,0x3b13ff52097f5c7d,0x5b894f1ed5ad347d,0x84e736e68fb82c71),12),
        ((0xf193e568ad712df3,0x096b1ed029a9cabc,0xd46d9b26954cb1a9,0x3bf7eb4e47519711),3),
        ((0xf193e568ad712df3,0x096b1ed029a9cabc,0xd46d9b26954cb1a9,0x3bf7eb4e47519711),3),
    )),
    ('static:rainbow_skirt','',(
        ((0x63d814f038e42456,0xc711ee5ffc257646,0x396dbead68f70c66,0xed4cf38c681c3af6),12),
        ((0x63d814f038e42456,0xc711ee5ffc257646,0x396dbead68f70c66,0xed4cf38c681c3af6),12),
        ((0x63d814f038e42456,0xc711ee5ffc257646,0x5f74314f855ec695,0xbe3ed2d5b70efc25),3),
        ((0x63d814f038e42456,0xc711ee5ffc257646,0x5f74314f855ec695,0xbe3ed2d5b70efc25),3),
    )),
)

# Seven actual authored static balloon uniform variants; the exact
# mask-generation metadata for this source family is independently pinned.
CLOWN_FIT_SOURCE='code/modules/clothing/under/jobs/civilian/clown_mime.dm'
CLOWN_FIT_SOURCE_DIGEST='41666195ce2e0fdc10c0044a5a9cb33cd72db2444e8406e04e54a8eeccbd3f98'
CLOWN_FIT_RECEIPTS = (
    ('blueclown',(
        ((0xb0d95cf166506668,0x90181da065af3076,0x26ab0195baa5ed8a,0xf913cdbfe8caece6),12),
        ((0xb0d95cf166506668,0x90181da065af3076,0x26ab0195baa5ed8a,0xf913cdbfe8caece6),12),
        ((0xb0d95cf166506668,0x90181da065af3076,0xc9281da99f8616da,0xa8fcce15e6001182),3),
        ((0xb0d95cf166506668,0x90181da065af3076,0xc9281da99f8616da,0xa8fcce15e6001182),3),
    )),
    ('clown',(
        ((0x60a13842886b1b32,0x0c404b07c36422ab,0xe5f4333a4a39fd43,0xf07329514f553ccb),12),
        ((0x60a13842886b1b32,0x0c404b07c36422ab,0xe5f4333a4a39fd43,0xf07329514f553ccb),12),
        ((0x60a13842886b1b32,0x0c404b07c36422ab,0xb5d11342a9fe05e5,0x30848e8423e89b51),3),
        ((0x60a13842886b1b32,0x0c404b07c36422ab,0xb5d11342a9fe05e5,0x30848e8423e89b51),3),
    )),
    ('greenclown',(
        ((0x92ff8e06512bfe57,0x7e6194e6b7052718,0x6d03f6f142d9543d,0xd388beee720cb09d),12),
        ((0x92ff8e06512bfe57,0x7e6194e6b7052718,0x6d03f6f142d9543d,0xd388beee720cb09d),12),
        ((0x92ff8e06512bfe57,0x7e6194e6b7052718,0x7d4976579d5dafcd,0x5874b90bc8a62999),3),
        ((0x92ff8e06512bfe57,0x7e6194e6b7052718,0x7d4976579d5dafcd,0x5874b90bc8a62999),3),
    )),
    ('orangeclown',(
        ((0x22a3b8561061d73e,0x3942158a13fca897,0x70e84aa8f50d8bac,0x4722432cf96151b4),12),
        ((0x22a3b8561061d73e,0x3942158a13fca897,0x70e84aa8f50d8bac,0x4722432cf96151b4),12),
        ((0x22a3b8561061d73e,0x3942158a13fca897,0x15212000fbb67c25,0x3a9e76dc88176e15),3),
        ((0x22a3b8561061d73e,0x3942158a13fca897,0x15212000fbb67c25,0x3a9e76dc88176e15),3),
    )),
    ('purpleclown',(
        ((0x68c54d473e9662cd,0x8c9f11b809669a14,0xcf7ae54c490e5d29,0x9b0ea27b76279d71),12),
        ((0x68c54d473e9662cd,0x8c9f11b809669a14,0xcf7ae54c490e5d29,0x9b0ea27b76279d71),12),
        ((0x68c54d473e9662cd,0x8c9f11b809669a14,0xa2586f2cc6eeefa9,0x78549fb51f7771e9),3),
        ((0x68c54d473e9662cd,0x8c9f11b809669a14,0xa2586f2cc6eeefa9,0x78549fb51f7771e9),3),
    )),
    ('rainbowclown',(
        ((0x17d85e2821b6b442,0xdef2d0097f5715a3,0x95f904d918ab9c83,0xdc39e5f3ccef092f),12),
        ((0x17d85e2821b6b442,0xdef2d0097f5715a3,0x95f904d918ab9c83,0xdc39e5f3ccef092f),12),
        ((0x17d85e2821b6b442,0xdef2d0097f5715a3,0x56e7a2085ffa34b6,0x6e184e0e56e18d02),3),
        ((0x17d85e2821b6b442,0xdef2d0097f5715a3,0x56e7a2085ffa34b6,0x6e184e0e56e18d02),3),
    )),
    ('yellowclown',(
        ((0x2946a07e45135b57,0xe731423996c7c273,0xeddf0eac474ad507,0x6b6c7e0db20404ef),12),
        ((0x2946a07e45135b57,0xe731423996c7c273,0xeddf0eac474ad507,0x6b6c7e0db20404ef),12),
        ((0x2946a07e45135b57,0xe731423996c7c273,0x1673c502de4cd406,0x23343f9a2511d6e6),3),
        ((0x2946a07e45135b57,0xe731423996c7c273,0x1673c502de4cd406,0x23343f9a2511d6e6),3),
    )),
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


def exact_skirt_group(root):
    # The normal recipe remains an explicit generic negative. Only the
    # authored finite receipt route can use this extra source group. No
    # alpha entries from it are added to the symbolic preset solver.
    recipes=[x for x in RECIPES if x[0]=='under/color.dmi' and x[1]=='jumpsuit_worn'
             and x[2]=='jumpskirt' and x[3]=='None' and x[4]==3]
    if len(recipes)!=1:return None
    recipe=recipes[0]
    states=read_sheet(root/SOURCE_ROOT/recipe[0])
    symbols,alpha,binary=compose(states,recipe[-1])
    expr=sorted({v for rows in symbols for v in rows if v is not None})
    if not binary or not expr or len(expr)>128 or not all(any(v) for v in alpha):return None
    ids={v:i for i,v in enumerate(expr)}
    frames=tuple(tuple((i,ids[v]) for i,v in enumerate(row) if v is not None) for row in symbols)
    return (3,'Skirt',expr,frames,alpha,'jumpsuit_worn:jumpskirt')


def authored_catalog(root,groups,raw_veto):
    # Changed/missing/added asset or config revokes the finite proof
    # (ordinary exact-source and symbolic paths unchanged).
    if not groups:return groups,[],()
    if not exact_corpus(root):
        print('Authored palette proof disabled: exact pinned DMI and GAGS config inventories required')
        return groups,[],()
    skirt=exact_skirt_group(root)
    group_list=list(groups)+([skirt] if skirt else [])
    extra_ids=(len(group_list),) if skirt else ()
    fixed=[]
    for label,role,cut,colors,keys in EXACT_AUTHORED:
        matches=[(i,g) for i,g in enumerate(group_list,1)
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
        packed=[int.from_bytes(c,'little') for c in palette]
        fixed.append((i,tuple(keys),tuple(packed)))
    # No different finite receipt may claim the same observed raw key.
    # This guard fails both palettes closed even if a future table edit
    # accidentally introduces a duplicate.
    occurrences=defaultdict(int)
    for _,keys,_ in fixed:
        for h in keys:occurrences[h]+=1
    fixed=[r for r in fixed if all(occurrences[h]==1 for h in r[1])]
    if extra_ids and not any(i in extra_ids for i,_,_ in fixed):
        group_list=list(groups);extra_ids=()
    return group_list,fixed,extra_ids


def fixed_authored_palettes(root,groups,raw_veto):
    return authored_catalog(root,groups,raw_veto)[1]


def fit_source_guard(root):
    return exact_tree(root,[root/p for p in FIT_SOURCE_FILES],len(FIT_SOURCE_FILES),FIT_SOURCE_DIGEST)


def source_rgba(group,colors):
    """Expand the already certified source recipe, not a hidden palette."""
    raw_frames=[]
    for frame in group[3]:
        raw=bytearray(4096)
        for pos,e in frame:
            slot,r,g,b=group[2][e]
            rgb=(r,g,b)
            if slot:
                if slot>len(colors):raise ValueError('Missing authored palette slot')
                c=colors[slot-1]
                rgb=tuple(x*y//255 for x,y in zip(rgb,c.to_bytes(3,'little')))
            raw[4*pos:4*pos+4]=bytes((*rgb,255))
        raw_frames.append(bytes(raw))
    return raw_frames


def literal_fit_group(root,state,cut,sheet='under/color.dmi',prefix='static:'):
    states=read_sheet(root/SOURCE_ROOT/sheet)
    symbols,alpha,binary=compose(states,((state,0),))
    expr=sorted({v for rows in symbols for v in rows if v is not None})
    if not binary or not expr or len(expr)>192:raise ValueError('Unsupported static fitted source expression roster')
    ids={v:i for i,v in enumerate(expr)}
    frames=tuple(tuple((i,ids[v]) for i,v in enumerate(row) if v is not None) for row in symbols)
    return (3,cut,expr,frames,alpha,prefix+state)


def fit_masks(root):
    masks={}
    for path,names in FIT_MASK_FILES:
        states=read_sheet(root/path)
        for name in names:
            dirs,count,frames=states[name]
            if dirs!=4 or count!=1 or any(any(c not in (0,255) for c in raw) for raw in frames):
                raise ValueError('Unsupported fitted mask source: '+name)
            masks[name]=frames
    return masks


def apply_fit_mask(raw,mask):
    # Binary RGB/alpha endpoints of the exact female mask: no rounding
    # ambiguity in ICON_MULTIPLY. Reject any added/altered opaque pigment.
    dst=bytearray(4096)
    for i in range(0,4096,4):
        if raw[i+3] and mask[i+3]:
            px=bytes(raw[i+c]*mask[i+c]//255 for c in range(4))
            if px!=raw[i:i+4]:raise ValueError('Non-identical opaque fitted pigment')
            dst[i:i+4]=px
    return bytes(dst)


def mask_rows(raw):
    return tuple(sum(1<<x for x in range(32) if raw[4*(32*y+x)+3]) for y in range(32))


def bounded_fit_catalog(root,groups,fixed,fixed_only,raw_veto):
    # This separate source path is optional. Never disable the previous
    # exact authored or symbolic positives if extra fit metadata is absent.
    empty=(groups,fixed_only,[],[])
    if len(fixed)!=len(EXACT_AUTHORED) or not fit_source_guard(root):
        print('Bounded fitted proof disabled: exact authored and six pinned fit metadata inputs required')
        return empty
    try:
        masks=fit_masks(root)
        gg=list(groups)
        extra=[]
        for state,cut in (('rainbow','Uniform'),('rainbow_skirt','Skirt')):
            gg.append(literal_fit_group(root,state,cut))
            extra.append(len(gg))
        fitted=[];keep=[];ids={}
        old_keys={h for _,keys,_ in fixed for h in keys}
        observed=set()
        for label,color,expected in FIT_RECEIPTS:
            is_static=label.startswith('static:')
            cut='Skirt' if 'skirt' in label else 'Uniform'
            matches=[(i,g) for i,g in enumerate(gg,1) if g[0]==3 and g[1]==cut and g[-1]==label]
            if len(matches)!=1:raise ValueError('Ambiguous fitted source group')
            idx,group=matches[0]
            colors=() if is_static else (int.from_bytes(bytes.fromhex(color),'little'),)
            if not is_static and not any(i==idx and slots==colors for i,_,slots in fixed):
                raise ValueError('Missing approved base palette')
            raw=source_rgba(group,colors)
            base_mask='female_top' if cut=='Skirt' else 'female_full'
            for native,(keys,approx) in enumerate(expected):
                # All source-compatible mask hypotheses proven by the
                # pinned registry, including the two custom female data.
                # Only corresponding cardinal masks define hidden cycles.
                if native<2:
                    options=('female_top','female_top_no_breasts','female_turtleneck','female_rus_army') if cut=='Skirt' else ('female_full','female_no_breasts')
                else:
                    options=('female_full','female_top')
                actual=apply_fit_mask(raw[native],masks[base_mask][native])
                output=[];rows=[];flags=0
                for side,src in enumerate(raw):
                    if side==native:
                        out=actual
                    else:
                        alts=[apply_fit_mask(src,masks[m][side]) for m in options]
                        union=bytearray(4096)
                        for p in range(0,4096,4):
                            if any(a[p+3] for a in alts):union[p:p+4]=src[p:p+4]
                        out=bytes(union)
                        if len(set(alts))>1:flags|=1<<side
                    # The actual side may remove a native waist edge
                    # texel. Hidden mask-family disagreement can also
                    # remove one lower source texel. Keep exact received
                    # and conservative hidden alpha, but require the same
                    # contiguous seven-row short-skirt geometry envelope.
                    rr=mask_rows(out)
                    if cut=='Skirt':
                        for word in rr[18:25]:
                            n=word.bit_count()
                            if n<5 or n>16 or word!=((1<<n)-1)<<(int.bit_length(word&-word)-1):
                                raise ValueError('Fitted skirt lost the continuous lower profile')
                    output.append(fnv(out));rows.append(rr)
                if tuple(output)!=keys or flags!=approx or not flags or flags&(1<<native):
                    raise ValueError('Bounded fitted receipt changed')
                key=keys[native]
                if key in observed or key in old_keys or key in raw_veto:
                    raise ValueError('Conflicting bounded fitted raw receipt')
                observed.add(key)
                rows=tuple(rows)
                if rows not in ids:
                    keep.append(rows);ids[rows]=len(keep)
                fitted.append((idx,ids[rows],native,flags,keys,colors))
        if len(fitted)!=136:raise ValueError('Incomplete fitted receipt proof')
    except (OSError,ValueError,KeyError) as exc:
        print('Bounded fitted proof disabled:',exc)
        return empty
    return gg,tuple(fixed_only)+tuple(extra),keep,fitted


def bounded_clown_catalog(root,groups,fixed,fixed_only,keep,fitted,raw_veto):
    # Do not bind the previous Assistant palette proof to an unrelated
    # clothing item declaration. This optional known-source lane is
    # enabled only with its own exact additional DM file.
    empty=(groups,fixed_only,keep,fitted)
    if len(fitted)!=136 or not exact_tree(root,[root/CLOWN_FIT_SOURCE],1,CLOWN_FIT_SOURCE_DIGEST):
        print('Bounded balloon source proof disabled: exact fitted and clown declaration inputs required')
        return empty
    try:
        masks=fit_masks(root);gg=list(groups);ff=list(fitted);kk=list(keep)
        ids={rows:i+1 for i,rows in enumerate(kk)};extra=[]
        observed={keys[side] for _,_,side,_,keys,_ in fitted}
        observed.update(h for _,keys,_ in fixed for h in keys)
        for state,expected in CLOWN_FIT_RECEIPTS:
            g=literal_fit_group(root,state,'BalloonUniform','under/civilian.dmi','clown:')
            gg.append(g);idx=len(gg);extra.append(idx);raw=source_rgba(g,())
            for native,(keys,approx) in enumerate(expected):
                opts=('female_top','female_top_no_breasts','female_turtleneck','female_rus_army') if native<2 else ('female_full','female_top')
                actual=apply_fit_mask(raw[native],masks['female_top'][native])
                output=[];rows=[];flags=0
                for side,src in enumerate(raw):
                    if side==native:out=actual
                    else:
                        alts=[apply_fit_mask(src,masks[m][side]) for m in opts]
                        union=bytearray(4096)
                        for pos in range(0,4096,4):
                            if any(x[pos+3] for x in alts):union[pos:pos+4]=src[pos:pos+4]
                        out=bytes(union)
                        if len(set(alts))>1:flags|=1<<side
                    rr=mask_rows(out)
                    # Same evidenced continuous inflated pants, then two
                    # visible cuffs. A damaged/holed lower shape is never
                    # generalized into this distinctive source cut.
                    for word in rr[18:28]:
                        n=word.bit_count()
                        if n<5 or n>20 or word!=((1<<n)-1)<<((word&-word).bit_length()-1):
                            raise ValueError('Balloon source lost lower contour')
                    if side<2 and (rr[28]&(1<<15) or not(rr[28]&0x7fff) or not(rr[28]&0xffff0000)):
                        raise ValueError('Balloon source lost separate cuffs')
                    rows.append(rr);output.append(fnv(out))
                if tuple(output)!=keys or flags!=approx or not flags or flags&(1<<native):
                    raise ValueError('Fitted balloon receipt changed')
                key=keys[native]
                if key in observed or key in raw_veto:raise ValueError('Conflicting fitted balloon current receipt')
                observed.add(key);rows=tuple(rows)
                if rows not in ids:kk.append(rows);ids[rows]=len(kk)
                ff.append((idx,ids[rows],native,flags,keys,()))
        if len(ff)!=164:raise ValueError('Incomplete balloon source proof')
    except (OSError,ValueError,KeyError) as exc:
        print('Bounded balloon source proof disabled:',exc)
        return empty
    return gg,tuple(fixed_only)+tuple(extra),kk,ff


def write_table(groups,raw_veto,alpha_veto,output,fixed=(),fixed_only=(),fit_keep=(),fitted=(),color_tables=None):
    expr=[];pixels=[];gg=[];entries=[]
    for i,(role,cut,e,frames,alpha,label) in enumerate(groups,1):
        off=len(expr);expr.extend(e)
        ff=[]
        for side,(f,a) in enumerate(zip(frames,alpha)):
            ff.append((len(pixels),len(f)));pixels.extend(f)
            if i not in fixed_only:entries.append((fnv(a),i,side))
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
        if color_tables is not None:
            by_alpha,guards,hard,raw,*rivals=color_tables
            f.write('#define PRIMERA_COLOR_RECIPES 1\n')
            for name,rows in [('colorEntries',by_alpha),('colorGuards',guards)]:
                f.write(f'inline constexpr Entry {name}[] = {{{{0,0,0}},\n')
                for h,i,d in rows:f.write(f'{{0x{h:016x}ull,{i},{d}}},\n')
                f.write('};\n')
            if rivals:
                f.write('#define PRIMERA_COLOR_RIVALS 1\n')
                f.write('inline constexpr Entry colorRivals[] = {{0,0,0},\n')
                for h,i,d in rivals[0]:f.write(f'{{0x{h:016x}ull,{i},{d}}},\n')
                f.write('};\n')
            if len(rivals)>1:
                pixels=[];records=[]
                for h,g,side,base,top,rows in rivals[1]:
                    records.append((h,g,side,base,top,len(pixels)+1,len(rows)))
                    pixels.extend(rows)
                if len(pixels)>=2**32-1:raise ValueError('Mixed guard table exceeds compact index limits')
                f.write('#define PRIMERA_COLOR_MIXED_GUARDS 1\n')
                f.write('inline constexpr MixedPixel colorMixedPixels[] = {{},\n')
                for row in pixels:f.write('{%d,%d,%d,%d,%d,%d,%d},\n'%row)
                f.write('};\ninline constexpr MixedGuard colorMixedGuards[] = {{},\n')
                for h,g,d,base,top,off,n in records:
                    f.write(f'{{0x{h:016x}ull,{g},{d},{base},{top},{off},{n}}},\n')
                f.write('};\n')
            for name,keys in [('colorAlphaVeto',hard),('colorRawVeto',raw)]:
                f.write(f'inline constexpr uint64_t {name}[] = {{0,\n')
                for h in sorted(keys):f.write(f'0x{h:016x}ull,\n')
                f.write('};\n')
        f.write('#define PRIMERA_FIXED_AUTHORED_PALETTES 1\n')
        f.write('inline constexpr FixedPalette fixedPalettes[] = {{},\n')
        for group,keys,colors in fixed:
            f.write(f'{{{group},{len(colors)},{{')
            f.write(','.join(f'0x{h:016x}ull' for h in keys))
            f.write('},{'+','.join(f'0x{c:06x}u' for c in colors)+'}},\n')
        f.write('};\n')
        f.write('#define PRIMERA_BOUNDED_FIT_PALETTES 1\n')
        f.write('inline constexpr FitMask fitMasks[] = {{},\n')
        for dirs in fit_keep:
            f.write('{{'+','.join('{'+','.join(f'0x{r:08x}u' for r in rows)+'}' for rows in dirs)+'}},\n')
        f.write('};\ninline constexpr BoundedPalette boundedPalettes[] = {{},\n')
        for group,mask,native,approx,keys,colors in fitted:
            f.write(f'{{{group},{mask},{native},{approx},{len(colors)},{{')
            f.write(','.join(f'0x{h:016x}ull' for h in keys))
            f.write('},{'+','.join(f'0x{c:06x}u' for c in colors)+'}},\n')
        f.write('};\n')
    pending.replace(output)


def compile_clothing_presets(root, output, coverage_output=None):
    groups,raw,alpha,stats=collect(root)
    output_groups,fixed,fixed_only=authored_catalog(root,groups,raw)
    output_groups,fixed_only,fit_keep,fitted=bounded_fit_catalog(root,output_groups,fixed,fixed_only,raw)
    output_groups,fixed_only,fit_keep,fitted=bounded_clown_catalog(root,output_groups,fixed,fixed_only,fit_keep,fitted,raw)
    from gags_source_recipes import collect_color
    try:
        new,positive,guards,hard,aliases,report,rivals,mixed=collect_color(root,output_groups,
            inventory_ok=len(fixed)==len(EXACT_AUTHORED))
    except (ValueError,KeyError,OSError,UnicodeError) as e:
        print('GAGS source proof disabled:',e)
        new,positive,guards,hard,aliases,report,rivals,mixed=[],[],[],set(),set(),{'color_source_guard':False},[],[]
    stats.update(report)
    extra=tuple(range(1+len(output_groups),1+len(output_groups)+len(new)))
    write_table(list(output_groups)+new,raw,alpha,output,fixed,tuple(fixed_only)+extra,fit_keep,fitted,
                (positive,guards,hard,aliases,rivals,mixed) if report['color_source_guard'] else None)
    stats['fixed_only_groups']=len(fixed_only)
    stats['bounded_fitted_keys']=len(fitted)
    stats['bounded_fit_masks']=len(fit_keep)
    stats['fixed_authored_palettes']=len(fixed)
    stats['fixed_authored_keys']=4*len(fixed)
    if coverage_output is not None:
        from gags_source_recipes import write_coverage_report
        report=write_coverage_report(root,coverage_output,inventory_ok=stats.get('color_source_guard',False))
        stats['coverage_state_recipes']=report['unique_state_recipes']
        stats['coverage_status_counts']=report['status_counts']

    print('Clothing preset proof:',stats,'->',output)
    return stats


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root',type=Path,default=default_assets_root(__file__))
    parser.add_argument('--coverage-report',type=Path,help='Write pinned source-only GAGS coverage backlog JSON')
    args=parser.parse_args()
    compile_clothing_presets(args.assets_root,Path(__file__).with_name('clothing_presets.generated.h'),args.coverage_report)
