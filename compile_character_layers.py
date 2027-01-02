# SPDX-License-Identifier: AGPL-3.0-only
"""Index only source-identifiable, 32px on-mob art, never inventory sprites or hidden equipment.

No source pixels are emitted. Hashes use exactly the normalization in volume.cpp. A key reused
by different semantic classes is discarded. A key with unambiguous semantics but different
possible views (e.g. human_head_m/f from the front) keeps only the common alternate views.
"""
import argparse
import hashlib
from functools import lru_cache
from pathlib import Path
import re

from PIL import Image

from asset_utils import default_assets_root, fingerprint
from compile_views import _sheet_description
from compile_vest_consensus import (collect_vest_consensus, write_vest_consensus,
                                    collect_glove_consensus, write_glove_consensus)
from hair_eye_cover import collect_face_cover_proofs, write_hair_eye_cover


UNKNOWN_VIEW = 0xFFFFFFFFFFFFFFFF
SIZE = 32
# default_human_* is the detached limb's initial icon, not its worn appearance.
_BODY = re.compile(r'human_(head|chest|[lr]_(?:arm|hand|leg))(?:_[mf])?$')
_REGIONS = {'head': 'Head', 'chest': 'Chest',
            'l_arm': 'LeftArm', 'r_arm': 'RightArm',
            'l_hand': 'LeftArm', 'r_hand': 'RightArm',
            'l_leg': 'LeftLeg', 'r_leg': 'RightLeg'}
_BODIES = {'icons/mob/human/bodyparts.dmi', 'icons/mob/human/bodyparts_greyscale.dmi'}
_FACE = 'icons/mob/human/human_face.dmi'
_HAIR = 'modular_bandastation/customization/icons/sprite_accessories/hair.dmi'
_EYES = {'icons/mob/human/human_eyes.dmi',
         'modular_bandastation/augmentation_preferences/icons/human_face.dmi'}
_FACE_ROLES = {'Detail', 'Hair', 'FacialHair', 'Eyes', 'Lips'}
# Specific stock hairstyles with detached ribbon/strand geometry in the
# oblique CPU visual fixture. Keep these visible as flat native art until
# a real separate-strand mesh exists. Include that state's colour overlays,
# not every hairstyle with 'braid'/'dread' in its name.
_FLAT_STOCK_HAIR = re.compile(r'hair_(?:dreads|braid|braid2|shortbraid)(?:_a\d+o?)?$')
_EFFECTS = {'icons/mob/human/emote_visuals.dmi', 'icons/mob/effects/talk.dmi'}
_DETAIL_SHEETS = {
    'icons/mob/human/bandage.dmi',
    'modular_bandastation/aesthetics/radio/icons/mob/ears.dmi',
    'modular_bandastation/martial_arts/icons/mob/belt.dmi',
    'modular_bandastation/explorers/icons/accessories_worn.dmi',
}
_WORN_BLOOD = {
    'itemblood', 'handblood', 'uniformblood', 'armorblood', 'helmetblood',
    'suitblood', 'maskblood', 'shoeblood', 'coatblood', 'gloveblood',
    'bloodyhands_right', 'bloodyhands_left',
}
_WORN_EXACT = {
    'modular_bandastation/aesthetics/bedsheet/icons/mob/bedsheet.dmi': 'Outer',
    'modular_bandastation/explorers/icons/gloves_worn.dmi': 'Gloves',
    'modular_bandastation/explorers/icons/head_worn.dmi': 'Headwear',
    'modular_bandastation/explorers/icons/shoes_worn.dmi': 'Shoes',
    'modular_bandastation/explorers/icons/suits_worn.dmi': 'Outer',
    'modular_bandastation/explorers/icons/uniforms_worn.dmi': 'Uniform',
    'modular_bandastation/prime_only/icons/mob/midnight_cloak.dmi': 'Outer',
    # Keep bulky on-body equipment as the actual native overlay; it is not
    # part of the humanoid's anatomy nor inferred from an inventory slot.
    'modular_bandastation/weapon/icons/guncases_worn.dmi': 'Overlay',
    'modular_bandastation/weapon/icons/melee/sheath_onmob.dmi': 'Overlay',
    'modular_bandastation/weapon/icons/melee/sword_onmob.dmi': 'Overlay',
    'modular_bandastation/weapon/icons/melee/wornicon/worn_electrostaff.dmi': 'Overlay',
    'modular_bandastation/xenoarchaeology/icons/resonator_worn.dmi': 'Overlay',
    'icons/obj/antags/ninja/katana_worn.dmi': 'Overlay',
    'icons/obj/weapons/guns/ninemmsmg/napad_worn.dmi': 'Overlay',
    'icons/mob/clothing/modsuit/mod_modules.dmi': 'Overlay',
    'icons/mob/human/species/misc/bodypart_overlay_augmentations.dmi': 'Overlay',
}
_MOD_SHEETS = {
    'icons/mob/clothing/modsuit/mod_clothing.dmi',
    'modular_bandastation/objects/icons/mob/clothing/modsuit/mod_clothing.dmi',
    'modular_bandastation/explorers/icons/mod_worn.dmi',
    'modular_bandastation/overmap/icons/corsair_worn.dmi',
    'modular_bandastation/prime_only/icons/mob/mod_midnight.dmi',
    'icons/obj/antags/ninja/mod_worn.dmi',
}
_MOD_PART = re.compile(r'.+-(helmet|chestplate|gauntlets|boots|control)(?:-(?:sealed|visor|unsealed))?$')
_MOD_ROLES = {'helmet':'Headwear', 'chestplate':'Outer', 'gauntlets':'Gloves',
              'boots':'Shoes', 'control':'Overlay'}
# New individual control geometry must have a pinned source and mannequin QA.
# Other controls retain their pre-existing native Overlay treatment.
_MODELED_MOD_CONTROL = {
    ('icons/mob/clothing/modsuit/mod_clothing.dmi', 'security-control'),
    ('icons/mob/clothing/modsuit/mod_clothing.dmi', 'security-control-sealed'),
}


def family(name):
    """Classify the source, not the actor's inventory. Unknown states can veto shared art."""
    if name in _BODIES:
        return 'body-sheet'
    if name == _FACE:
        return 'face-sheet'
    if name == _HAIR:
        return 'hair-sheet'
    if name in _EYES:
        return 'eyes-sheet'
    if name in _DETAIL_SHEETS:
        return 'Detail'
    if name == 'icons/mob/effects/dam_mob.dmi':
        return 'damage-sheet'
    if name == 'icons/effects/blood.dmi':
        return 'blood-sheet'
    if name in _MOD_SHEETS:
        return 'mod-sheet'
    if name == 'modular_bandastation/explorers/icons/gear_worn.dmi':
        return 'explorer-gear'
    if name == 'modular_bandastation/overmap/icons/comet_clothing_worn.dmi':
        return 'comet-wear'
    if name == 'modular_bandastation/overmap/icons/diner_clothing_worn.dmi':
        return 'diner-wear'
    if name == 'modular_bandastation/overmap/icons/diner_enviro_worn.dmi':
        return 'diner-enviro'
    if name in _WORN_EXACT:
        return _WORN_EXACT[name]
    if '/large-worn-icons/' in name:
        return 'veto'
    if name in ('icons/mob/human/hair_masks.dmi', 'icons/mob/human/species/hair_gradients.dmi'):
        # Alpha/cutout masks are not worn hair art. Their matching pixels cannot
        # establish a hair mesh; veto the key if also used in a positive source.
        return 'veto'
    if name in _EFFECTS or '/inhands/' in name:
        return 'Overlay'
    if name.startswith('modular_bandastation/objects/icons/onbody/'):
        return 'Detail' if name.rsplit('/', 1)[-1] in ('id.dmi', 'webbings.dmi') else None
    if '/mob/clothing/' not in name:
        return None
    f = name.split('/mob/clothing/', 1)[1]
    # Pet/robot artwork, masks used for procedural recolouring, and mixed species/role sheets
    # are not a reliable positive match; index them only to disqualify competing labels.
    if any(s in f for s in ('pets_', 'pai_head', 'masking_helpers', 'template_', 'tail_suit_mask')):
        return 'veto'
    if f.startswith('under/'):
        return 'Uniform'
    if f.startswith(('suits/', 'cloaks/')) or f == 'cloaks.dmi':
        return 'Outer'
    if f.startswith('head/') and f.rsplit('/', 1)[-1] != 'masks.dmi':
        return 'Headwear'
    if f.startswith('gloves/') or f in ('hands.dmi', 'gloves.dmi'):
        return 'Gloves'
    if f in ('feet.dmi', 'shoes.dmi'):
        return 'Shoes'
    if (f in ('underwear.dmi', 'accessories.dmi', 'belt.dmi', 'belt_mirror.dmi', 'ears.dmi',
              'eyes.dmi', 'mask.dmi', 'neck.dmi', 'id.dmi', 'back.dmi', 'head/masks.dmi')
            or f.startswith(('back/', 'mask/'))):
        return 'Detail'
    return 'veto'


def tag(kind, state, source=None):
    if kind == 'body-sheet':
        match = _BODY.fullmatch(state)
        return ('Body', _REGIONS[match[1]]) if match else None
    if kind == 'face-sheet':
        if state.startswith('hair_'):
            if _FLAT_STOCK_HAIR.fullmatch(state):
                return ('Detail', 'None')
            return ('Hair', 'None')
        if state.startswith('facial_'):
            return ('FacialHair', 'None')
        if state.startswith('lips_'):
            return ('Lips', 'None')
        return ('Detail', 'None')
    if kind == 'hair-sheet':
        # The actual hardware D3D9 45-degree capture of this specific modular
        # state had a detached floating rear crescent. It remains visible as
        # native flat detail until a separate strand geometry is validated.
        if state == 'hair_rockstar':
            return ('Detail', 'None')
        return ('Hair', 'None') if state and state != 'bald' else ('Detail', 'None')
    if kind == 'eyes-sheet':
        return ('Eyes', 'None') if state else ('Detail', 'None')
    if kind == 'damage-sheet':
        # Human/carbon limb overlays only, not unrelated creature artwork.
        return ('Detail', 'None') if re.fullmatch(
            r'(?:human|synth)_(?:head|chest|[lr]_(?:arm|leg))_\d\d(?:_overlay)?', state) else None
    if kind == 'blood-sheet':
        # Never promote floor splatter, gib, footprints or spilled liquid.
        return ('Detail', 'None') if state in _WORN_BLOOD else None
    if kind == 'mod-sheet':
        match = _MOD_PART.fullmatch(state)
        if match and match[1] == 'control' and (source, state) in _MODELED_MOD_CONTROL:
            return ('Control', 'None')
        return (_MOD_ROLES[match[1]], 'None') if match else None
    if kind == 'explorer-gear':
        role = {'bio_anom':'Outer', 'bio_anom_hood':'Headwear', 'pilot_headphones':'Detail'}.get(state)
        return (role, 'None') if role else None
    if kind == 'comet-wear':
        role = {'comet_driver':'Uniform', 'comet_engineer':'Uniform', 'comet_cap':'Headwear'}.get(state)
        return (role, 'None') if role else None
    if kind == 'diner-wear':
        if state.startswith('diner_chef_coat'):
            return ('Outer', 'None')
        if state == 'diner_chef_hat':
            return ('Headwear', 'None')
        return ('Uniform', 'None') if re.fullmatch(
            r'diner_(?:manager|chef|waiter|musician|janitor)(?:_d)?', state) else None
    if kind == 'diner-enviro':
        if re.fullmatch(r'diner_enviro_(?:manager|chef|waiter|musician|janitor)', state):
            return ('Uniform', 'None')
        if state in ('diner_envirohelm','diner_envirohelm-light','envisor','envirohelm_smile'):
            return ('Headwear', 'None')
        return None
    return (kind, 'None') if kind and kind != 'veto' else None


_PROP = {k: re.compile(r'^\s*'+k+r'\s*=\s*(\d+)\s*$', re.M)
         for k in ('width', 'height', 'dirs', 'frames')}


def prop(block, field, default):
    m = _PROP[field].search(block)
    return int(m[1]) if m else default


@lru_cache(maxsize=2048)
def pixel_key(raw):
    return fingerprint(Image.frombytes('RGBA', (SIZE, SIZE), raw))


def frames(path):
    with Image.open(path) as im:
        meta = im.info.get('Description', '')
        if not meta or prop(meta, 'width', SIZE) != SIZE or prop(meta, 'height', SIZE) != SIZE:
            return
        sheet = im.convert('RGBA')
    cols, rows = sheet.width // SIZE, sheet.height // SIZE
    if not cols or not rows:
        return
    index = 0
    for state in re.split(r'^state\s*=', meta, flags=re.M)[1:]:
        name = state.splitlines()[0].strip().strip('"')
        dirs, count = prop(state, 'dirs', 1), prop(state, 'frames', 1)
        if dirs not in (1, 4, 8) or count < 1 or index + dirs * count > rows * cols:
            raise ValueError(f'Malformed 32px DMI state in {path}: {name}')
        for _ in range(count):
            hashes = []
            for _ in range(dirs):
                x, y = index % cols * SIZE, index // cols * SIZE
                tile = sheet.crop((x, y, x+SIZE, y+SIZE))
                hashes.append(pixel_key(tile.tobytes()) if tile.getchannel('A').getbbox() else 0)
                index += 1
            yield name, hashes


def merge(table, key, label, mask, views):
    # None is a permanent veto. Do not re-enable an ambiguous key by visiting another file.
    if key not in table:
        table[key] = (label, mask, views) if label is not None else None
        return
    prev = table[key]
    if prev is None or label is None:
        table[key] = None
        return
    if prev[0] != label:
        if prev[0][0] in _FACE_ROLES and label[0] in _FACE_ROLES:
            # A mark shared by hair and a face/accessory is still valid visible
            # artwork, but cannot identify a 3D hair shell. Keep it flat.
            label = ('Detail', 'None')
        elif {prev[0], label} == {('Control', 'None'), ('Overlay', 'None')}:
            # The exact same visible frame was already accepted as a native
            # overlay before the dedicated control profile. Do not invent the
            # new geometry from an ambiguous front/side image.
            label = ('Overlay', 'None')
        else:
            table[key] = None
            return
    complete = tuple(a if a == b else UNKNOWN_VIEW for a, b in zip(prev[2], views))
    table[key] = (label, prev[1] | mask, complete)



# The stock security helmet's side frames do not show the optional attached
# flashlight. The normal and -flight states share E/W exactly, whereas S/N
# differ by three *additive* flashlight pixels. In that precise alias the
# base helmet frame is the common visible material--no visor state or hidden
# color has to be guessed. Do not apply this to the genuinely ambiguous rear
# open/closed visor alias, SWAT, or any other superficially similar gear.
_GUARD_HELMET_SOURCE = 'icons/mob/clothing/head/helmet.dmi'
_GUARD_HELMET_SHA256 = 'd838363777ec45e36d322bbb9ea4b70cb21cb3c6d5e47e0dd6a22868bf2e4332'


def additive_guard_pair(base, attached):
    """Proof: exact visible base material, only optional additive S/N art.

    The caller separately establishes the exact pinned state identities and
    exclusive same-current-frame provenance. Here no visible base pixel can
    change, including its visor/iris cover. No lateral pixel can be added.
    """
    if len(base) != 4 or len(attached) != 4:
        return False
    additions = []
    for original, variant in zip(base, attached):
        if original.size != (32,32) or variant.size != (32,32):
            return False
        a, b = original.convert('RGBA').tobytes(), variant.convert('RGBA').tobytes()
        added = []
        for i in range(0, len(a), 4):
            if a[i+3] not in (0,255) or b[i+3] not in (0,255):
                return False
            if a[i+3]:
                if a[i:i+4] != b[i:i+4]:
                    return False
            elif b[i+3]:
                added.append(((i//4)%SIZE,(i//4)//SIZE))
        additions.append(added)
    # Current pinned family: exactly three opaque optional pixels outside
    # the canonical head/iris on front/back, neither lateral. Never broaden
    # to arbitrary aliases or a different lamp that overlaps visible skin.
    return additions == [[(10,4),(10,5),(10,6)],[(20,4),(20,5),(20,6)],[],[]]


def guard_helmet_tiles(root):
    """Read only the four exact reviewed pinned source states."""
    path = root / _GUARD_HELMET_SOURCE
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != _GUARD_HELMET_SHA256:
        return {}
    with Image.open(path) as im:
        meta = im.info.get('Description','')
        if not meta or prop(meta,'width',SIZE)!=SIZE or prop(meta,'height',SIZE)!=SIZE:
            return {}
        sheet = im.convert('RGBA')
    names = {'helmet','helmet-flight','helmet-novisor','helmet-novisor-flight'}
    tiles = {}
    cols = sheet.width // SIZE
    index = 0
    for block in re.split(r'^state\s*=',meta,flags=re.M)[1:]:
        state = block.splitlines()[0].strip().strip('"')
        dirs,count=prop(block,'dirs',1),prop(block,'frames',1)
        if state in names:
            if dirs != 4 or count != 1 or state in tiles:
                return {}
            tiles[state]=[sheet.crop(((index+i)%cols*SIZE,(index+i)//cols*SIZE,
                (index+i)%cols*SIZE+SIZE,(index+i)//cols*SIZE+SIZE)) for i in range(4)]
        index+=dirs*count
    return tiles if set(tiles)==names else {}


def guard_helmet_consensus(root, *, tiles=None):
    """Return narrow lateral key -> (common base views, exact alias roster)."""
    tiles = guard_helmet_tiles(root) if tiles is None else tiles
    if not tiles:
        return {}
    proof={}
    for state in ('helmet','helmet-novisor'):
        attachment=state+'-flight'
        base,attached=tiles[state],tiles[attachment]
        if not additive_guard_pair(base,attached):
            return {}
        base_views=tuple(fingerprint(a) for a in base)
        attached_views=tuple(fingerprint(a) for a in attached)
        if len(set(base_views))!=4 or len(set(attached_views))!=4:
            return {}
        for side in (2,3):
            key=base_views[side]
            if key!=attached_views[side] or key in proof:
                return {}
            # Full exact provenance rather than filename proximity: a
            # third source alias of this key must invalidate the proof.
            roster={
                (_GUARD_HELMET_SOURCE,state,4,1<<side,base_views),
                (_GUARD_HELMET_SOURCE,attachment,4,1<<side,attached_views),
            }
            proof[key]=(base_views,roster)
    return proof



def guard_global_aliases(root,tiles,proof):
    """Verify exclusive provenance over every declared 32px DMI source.

    Existing classifier intentionally ignores non-worn sheets. The guard
    exception is narrower: a third identical source (even in a sheet the
    classifier ignores) or malformed 32px parsing disables this exception.
    Prefilter the four exact alpha masks, not every frame's RGB hash.
    """
    if not proof or not all((root/folder).is_dir() for folder in ('icons','modular_bandastation')):
        return {}
    def normalized(tile):
        data=bytearray(tile.tobytes())
        for i in range(0,len(data),4):
            if not data[i+3]:
                data[i:i+3]=b'\0\0\0'
        return bytes(data)
    target={}
    alpha_keys={}
    for state in ('helmet','helmet-novisor'):
        for side in (2,3):
            tile=tiles[state][side]
            key=fingerprint(tile)
            if key not in proof:continue
            target[key]=normalized(tile)
            alpha_keys.setdefault(tile.getchannel('A').tobytes(),set()).add(key)
    observed={key:set() for key in proof}
    bad=set()
    try:
        for folder in ('icons','modular_bandastation'):
            for path in sorted((root/folder).rglob('*.dmi')):
                source=path.relative_to(root).as_posix().lower()
                with Image.open(path) as im:
                    meta=im.info.get('Description','')
                    w,h,cols,layout=_sheet_description(meta,im.size)
                    if (w,h)!=(SIZE,SIZE):
                        continue
                    sheet=im.convert('RGBA')
                alpha=sheet.getchannel('A')
                index=0
                for block,(dirs,count) in zip(re.split(r'^state\s*=',meta,flags=re.M)[1:],layout):
                    state=block.splitlines()[0].strip().strip('"')
                    for i in range(dirs*count):
                        x,y=(index%cols)*SIZE,(index//cols)*SIZE
                        box=(x,y,x+SIZE,y+SIZE)
                        index+=1
                        candidates=alpha_keys.get(alpha.crop(box).tobytes())
                        if not candidates:
                            continue
                        frame=sheet.crop(box)
                        key=fingerprint(frame)
                        if key not in candidates:
                            continue
                        if normalized(frame)!=target[key]:
                            bad.add(key)
                        else:
                            observed[key].add((source,state,i//dirs,i%dirs,dirs,count))
    except (OSError,ValueError,ZeroDivisionError):
        return {}
    result={}
    for key,entry in proof.items():
        roster=entry[1]
        expected={(source,state,0,mask.bit_length()-1,dirs,1)
                  for source,state,dirs,mask,_ in roster}
        if key not in bad and observed[key]==expected:
            result[key]=entry
    return result

def apply_guard_helmet_consensus(table,proof,occurrences):
    for key,(base_views,roster) in proof.items():
        if occurrences.get(key)!=roster:
            continue
        entry=table.get(key)
        if not entry or entry[0]!=('Headwear','None') or entry[1] not in (4,8):
            continue
        # Only replace the expected ambiguous S/N pair. Retain the exact
        # received E/W fingerprint and require both lateral views invariant.
        if (entry[2][:2] != (UNKNOWN_VIEW,UNKNOWN_VIEW) or
                entry[2][2:]!=base_views[2:]):
            continue
        table[key]=(entry[0],entry[1],base_views)

def collect(root, *, with_native_only=False):
    table = {}
    modeled_control_keys = set()
    guard_tiles = guard_helmet_tiles(root)
    guard_proof = guard_global_aliases(root,guard_tiles,guard_helmet_consensus(root,tiles=guard_tiles))
    guard_occurrences = {key:set() for key in guard_proof}
    for folder in ('icons', 'modular_bandastation'):
        for path in sorted((root / folder).rglob('*.dmi')):
            source = path.relative_to(root).as_posix().lower()
            kind = family(source)
            if not kind:
                continue
            for state, group in frames(path):
                label = tag(kind, state, source)
                if label == ('Control', 'None'):
                    modeled_control_keys.update(set(group) - {0})
                # Single-direction artwork neither establishes nor contradicts the body's facing.
                views = tuple(group[:4]) if len(group) > 1 else tuple(group * 4)
                for key in set(group) - {0}:
                    mask = sum(1 << d for d, h in enumerate(group) if key == h) if len(group) != 1 else 255
                    if key in guard_occurrences:
                        guard_occurrences[key].add((source,state,len(group),mask,views))
                    merge(table, key, label, mask, views)
    apply_guard_helmet_consensus(table,guard_proof,guard_occurrences)
    pixel_key.cache_clear()
    # Same live image can be shared by several hairstyles (with incompatible
    # opposite sides). Promote an entire set of *matching* cardinal views or
    # none of them, so ordinary turns cannot switch that cut between separate
    # geometry and flat art. A genuinely blank view is valid; an unresolvable
    # or semantically conflicting view is not. Diagonal hashes also carry this
    # same cardinal group, and never license arbitrary side pixels.
    def whole_hair_group(entry):
        group = entry[2]
        if UNKNOWN_VIEW in group:
            return False
        for h in group:
            if not h:
                continue
            other = table.get(h)
            if not other or other[0] != ('Hair', 'None') or other[2] != group:
                return False
        return True
    def keep_safe(entry):
        if entry[0][0] == 'Hair' and not whole_hair_group(entry):
            return (('Detail', 'None'), entry[1], entry[2])
        if entry[0][0] == 'Control' and (UNKNOWN_VIEW in entry[2] or not entry[2][1]):
            # Back volume needs actual back artwork. A shared front frame
            # may belong to open/sealed variants with different backpacks.
            return (('Overlay', 'None'), entry[1], entry[2])
        return entry
    result = {key: keep_safe(entry) for key, entry in table.items() if entry is not None}
    # A demoted control may share a front pixel with another garment family.
    # Preserve that received frame as an overlay without selecting an arbitrary alternate.
    native_only = sorted(key for key in modeled_control_keys
                         if key in result and result[key][0] == ('Overlay', 'None'))
    return (result, native_only) if with_native_only else result


def write_table(table, output, native_only=()):
    groups = sorted({g for _, _, g in table.values()})
    ids = {g: i + 1 for i, g in enumerate(groups)}
    with output.open('w', encoding='ascii', newline='\n') as stream:
        stream.write('// Generated metadata only; no game pixels. S, N, E, W. Group 0 is invalid.\n')
        stream.write('inline constexpr uint64_t viewHashes[][4] = {\n{0,0,0,0},\n')
        for g in groups:
            stream.write('{' + ','.join(f'0x{k:016x}ull' for k in g) + '},\n')
        stream.write('};\ninline constexpr Entry entries[] = {\n')
        # A sentinel makes an intentionally empty catalogue valid standard C++; a blank frame never matches it.
        stream.write('{0,{}},\n')
        for key, ((role, region), mask, group) in sorted(table.items()):
            stream.write(f'{{0x{key:016x}ull,{{Role::{role},Region::{region},{mask},{ids[group]}}}}},\n')
        stream.write('};\n')
        stream.write('// Ambiguous modeled-control art: native overlay only.\n')
        stream.write('inline constexpr uint64_t nativeOnlyOverlay[] = {0,\n')
        for h in sorted(set(native_only) - {0}):
            stream.write(f'0x{h:016x}ull,\n')
        stream.write('};\n')


def collect_large_overlays(root):
    """Exactly matched oversized 64px *held* art is kept in the native overlay pass.

    Do not infer oversized body parts/garments. A shared key from another known
    on-mob family is rejected. Width and height are explicitly part of the table.
    """
    table = {}
    for folder in ('icons', 'modular_bandastation'):
        for path in sorted((root / folder).rglob('*.dmi')):
            relative = path.relative_to(root).as_posix().lower()
            kind = family(relative)
            if not kind:
                continue
            with Image.open(path) as im:
                meta = im.info.get('Description', '')
                if not meta or prop(meta, 'width', SIZE) != 64 or prop(meta, 'height', SIZE) != 64:
                    continue
                sheet = im.convert('RGBA')
            cols, rows = sheet.width // 64, sheet.height // 64
            if not cols or not rows:
                continue
            cursor = 0
            for block in re.split(r'^state\s*=', meta, flags=re.M)[1:]:
                name = block.splitlines()[0].strip().strip('"')
                dirs, count = prop(block, 'dirs', 1), prop(block, 'frames', 1)
                if dirs not in (1, 4, 8) or count < 1 or cursor + dirs * count > rows * cols:
                    raise ValueError(f'Malformed 64px DMI state in {path}: {name}')
                approved = kind == 'Overlay' and '/inhands/' in relative
                for _ in range(dirs * count):
                    x,y = cursor % cols * 64, cursor // cols * 64
                    cursor += 1
                    tile = sheet.crop((x,y,x+64,y+64))
                    if not tile.getchannel('A').getbbox():
                        continue
                    h = fingerprint(tile)
                    table[h] = table.get(h, True) and approved
    return sorted(h for h, known in table.items() if known)


def write_large_overlays(output, hashes):
    with output.open('a', encoding='ascii', newline='\n') as stream:
        stream.write('// 64x64 exact native held overlay fingerprints. No other dimensions.\n')
        stream.write('inline constexpr uint64_t largeOverlay64[] = {0,\n')
        for h in hashes:
            stream.write(f'0x{h:016x}ull,\n')
        stream.write('};\n')


# Standard worn base mutable_appearance inherits the actor's dir (the pinned
# human_update_icons.dm build_worn_icon path and mutable_appearance.dm helper).
# A raw frame shared by different states can therefore have an exact complete
# group *at one positively proved body cardinal*, even when its unrestricted
# group is ambiguous. Keep this a separate lookup, never rewrite the general
# expected views: independent/diagonal direction does not prove this group.
_CARDINAL_GARMENT_ROLES = {'Uniform','Outer','Shoes','Gloves','Headwear'}


def _cardinal_art_groups(path):
    with Image.open(path) as im:
        meta=im.info.get('Description','')
        w,h,cols,layout=_sheet_description(meta,im.size)
        if (w,h)!=(SIZE,SIZE):return
        sheet=im.convert('RGBA')
    index=0
    for block,(dirs,count) in zip(re.split(r'^state\s*=',meta,flags=re.M)[1:],layout):
        state=block.splitlines()[0].strip().strip('"')
        for _ in range(count):
            arts=[]
            for i in range(dirs):
                x,y=index%cols*SIZE,index//cols*SIZE
                arts.append(sheet.crop((x,y,x+SIZE,y+SIZE)))
                index+=1
            yield state,dirs,arts


def _normal_cardinal_rgba(tile):
    data=bytearray(tile.tobytes())
    for i in range(0,len(data),4):
        if not data[i+3]:data[i:i+3]=b'\0\0\0'
    return bytes(data)


def _pool_tinted_headwear(pool, key, views, rgba, table):
    """A constant-sized witness, not a chosen hidden item state.

    Store which RGB components ever disagree at the same *opaque* texel.
    Those components can only be used if the actual layer tint erases them.
    A single coverage disagreement, missing side or semantic alias vetoes
    the entire key. Caller subsequently audits unlabelled source sheets too.
    """
    if key in pool and pool[key] is None:
        return
    label=('Headwear','None')
    if (len(views)!=4 or len(rgba)!=4 or views[1]!=key or
            any(not table.get(h) or table[h][0]!=label or not table[h][1]&(1<<i)
                for i,h in enumerate(views)) or
            any(set(raw[3::4])-{0,255} for raw in rgba)):
        pool[key]=None
        return
    if key not in pool:
        pool[key]=(views,rgba,[0]*4)
        return
    _,sample,masks=pool[key]
    for i,(old,new) in enumerate(zip(sample,rgba)):
        if old[3::4]!=new[3::4]:
            pool[key]=None
            return
        for channel in range(3):
            if old[channel::4]!=new[channel::4]:
                masks[i]|=1<<channel


def collect_cardinal_garment_views(root, table, *, tinted_heads=None):
    """Exact complete directional groups conditional on *known inherited* dir.

    Only currently ambiguous positive worn keys; all same-cardinal candidates
    must agree on all four normalized RGBA frames. No dirs8 key, unknown or
    cross-role source alias, no silhouette-only equality, no hidden palette.
    This doesn't establish that an arbitrary custom overlay inherits dir; the
    runtime additionally needs a positively proven cardinal body and worn
    layer identity/transform gates. Unrestricted view metadata stays unchanged.
    """
    folders=('icons','modular_bandastation')
    if not all((root/folder).is_dir() for folder in folders):return ()
    keys={key:entry for key,entry in table.items() if entry and
          entry[0][0] in _CARDINAL_GARMENT_ROLES and UNKNOWN_VIEW in entry[2]}
    if not keys:return ()
    candidates={}
    targets={}
    bad=set()
    tint_pool={}
    bad_tint=set()
    # First collect exact direction groups and masks for a small shortlist of
    # already-positive ambiguous garment keys. No alpha-only admission.
    paths=[path for folder in folders for path in sorted((root/folder).rglob('*.dmi'))]
    try:
        for path in paths:
            source=path.relative_to(root).as_posix().lower()
            kind=family(source)
            if kind not in _CARDINAL_GARMENT_ROLES|{'mod-sheet','explorer-gear','comet-wear','diner-wear','diner-enviro'}:
                continue
            for state,dirs,arts in _cardinal_art_groups(path):
                label=tag(kind,state,source)
                if not label or label[0] not in _CARDINAL_GARMENT_ROLES:continue
                hashes=tuple(pixel_key(tile.tobytes()) if tile.getchannel('A').getbbox() else 0 for tile in arts)
                selected=[i for i,key in enumerate(hashes) if key in keys and keys[key][0]==label]
                if not selected:continue
                if dirs not in (1,4):
                    bad.update(hashes[i] for i in selected);continue
                raw=tuple(_normal_cardinal_rgba(tile) for tile in arts)
                views=hashes if dirs==4 else hashes*4
                rgba=raw if dirs==4 else raw*4
                for i in selected:
                    key=hashes[i]
                    target=(raw[i],arts[i].getchannel('A').tobytes())
                    if key in targets and targets[key]!=target:
                        bad.add(key);continue
                    targets[key]=target
                    if (tinted_heads is not None and i==1 and dirs==4 and
                            keys[key][0]==('Headwear','None') and keys[key][1]==2):
                        _pool_tinted_headwear(tint_pool,key,views,rgba,table)
                    for side in ((i,) if dirs==4 else range(4)):
                        k=(key,side)
                        value=(views,rgba)
                        if k not in candidates:candidates[k]=value
                        elif candidates[k]!=value:candidates[k]=None
        # Veto any unrelated art alias (even sheets the ordinary classifier
        # does not index), any dirs8 occurrence, and any raw-hash/RGBA collision
        # among same-alpha candidates. Masks only speed up this global scan.
        possible={k[0] for k,value in candidates.items() if value is not None and k[0] not in bad}
        # Share the expensive all-sheets alias veto with the pre-existing
        # exact-cardinal proof. No second corpus/texture pass per frame.
        eligible_tint={key for key,witness in tint_pool.items()
                       if witness and any(witness[2]) and not witness[2][1] and key not in bad}
        possible.update(eligible_tint)
        possible&=set(targets)
        masks={}
        for key in possible:masks.setdefault(targets[key][1],set()).add(key)
        seen=set()
        if not masks:return ()
        for path in paths:
            source=path.relative_to(root).as_posix().lower()
            kind=family(source)
            for state,dirs,arts in _cardinal_art_groups(path):
                label=tag(kind,state,source) if kind else None
                for cardinal,tile in enumerate(arts):
                    shortlist=masks.get(tile.getchannel('A').tobytes())
                    if not shortlist:continue
                    key=pixel_key(tile.tobytes())
                    if key not in shortlist:continue
                    if key in eligible_tint and (dirs!=4 or cardinal!=1):
                        bad_tint.add(key)
                    if dirs not in (1,4) or label!=keys[key][0] or _normal_cardinal_rgba(tile)!=targets[key][0]:
                        bad.add(key)
                    else:seen.add(key)
    except (OSError,ValueError,ZeroDivisionError):
        return ()
    pixel_key.cache_clear()
    result=[]
    for (key,side),value in sorted(candidates.items()):
        if value is None or key in bad or key not in seen:continue
        views,_=value
        known=keys[key][2]
        if views[side]!=key or any(old!=UNKNOWN_VIEW and old!=new for old,new in zip(known,views)):continue
        result.append((key,side,*views))
    if tinted_heads is not None:
        for key in sorted((eligible_tint & seen)-bad-bad_tint):
            views,_,changed=tint_pool[key]
            if any(old not in (UNKNOWN_VIEW,new) for old,new in zip(keys[key][2],views)):
                continue
            tinted_heads.append((key,*views,*changed))
    return tuple(result)


def write_tinted_headwear(output, records):
    if not records:
        return
    with output.open('a',encoding='utf-8',newline='\n') as out:
        out.write('\n#define PRIMERA_TINT_HEADWEAR_PROOF 1\n')
        out.write('inline constexpr uint64_t tintHeadwearProofs[][9] = {\n')
        for key,*data in records:
            out.write('{'+','.join([f'0x{h:016x}ull' for h in (key,*data[:4])]+
                                   [str(m) for m in data[4:]])+'},\n')
        out.write('};\n')


def write_cardinal_garment_views(output, records=()):
    with output.open('a',encoding='utf-8',newline='\n') as out:
        out.write('\ninline constexpr uint64_t cardinalGarmentViews[][6] = {\n{0,0,0,0,0,0},\n')
        for key,side,*views in records:
            out.write('{'+','.join([f'0x{key:016x}ull',str(side),*(f'0x{v:016x}ull' for v in views)])+'},\n')
        out.write('};\n')


# The standalone bag role is based on a review of every pinned DMI raw
# source identity, including sheets that supply NO positive character hint.
# A changed/partial/extra visual corpus cannot authorize the old hardcoded
# complete source alternates. This compact digest commits to every path,
# actual SHA256 and byte length, in exact canonical order; no pixels emitted.
_BACKPACK_CORPUS_COUNT=2528
_BACKPACK_CORPUS_DIGEST='a281c23d73b7806bb183c3cd32d035a0c480569f901a5169572cea0e7edcb400'
def backpack_corpus_digest(root):
    try:
        paths=sorted((p for folder in ('icons','modular_bandastation')
                      for p in (root/folder).rglob('*') if p.is_file() and p.suffix.lower()=='.dmi'),
                     key=lambda p:p.relative_to(root).as_posix())
        digest=hashlib.sha256()
        for path in paths:
            raw=path.read_bytes()
            rel=path.relative_to(root).as_posix()
            digest.update(rel.encode('utf-8')+b'\0'+hashlib.sha256(raw).hexdigest().encode('ascii')+
                          b'\0'+str(len(raw)).encode('ascii')+b'\n')
        return len(paths),digest.hexdigest()
    except (OSError,ValueError,UnicodeError):
        return 0,''
def verified_backpack_corpus(root):
    return backpack_corpus_digest(root)==(_BACKPACK_CORPUS_COUNT,_BACKPACK_CORPUS_DIGEST)
def write_backpack_corpus_proof(output,verified):
    with output.open('a',encoding='ascii',newline='\n') as stream:
        stream.write('\n// Standalone backpack source pin: exact complete reviewed DMI identities.\n')
        stream.write(f'#define PRIMERA_BACKPACK_CORPUS_VERIFIED {1 if verified else 0}\n')
        stream.write(f'#define PRIMERA_HEADSET_CORPUS_VERIFIED {1 if verified else 0}\n')
        stream.write(f'#define PRIMERA_MASK_CORPUS_VERIFIED {1 if verified else 0}\n')

# A single source-audited wide-brim profile. All four exact raw keys
# occurred once each in the independent full pinned DMI scan. Extra or
# changed art revokes this proof; item strings have no runtime authority.
WIDE_HEADWEAR_SOURCE=('icons/mob/clothing/head/costume.dmi','fancy_hat',(
    0xe6e52bf87363c9e0,0x928289b272f33a96,0x957a67599fd6b2c6,0x05828a89f78f8e73))
def collect_wide_headwear(root,table,verified):
    if not verified:return None
    path,state,expected=WIDE_HEADWEAR_SOURCE
    try:
        source=[(dirs,arts) for name,dirs,arts in _cardinal_art_groups(root/path) if name==state]
    except (OSError,ValueError):return None
    if len(source)!=1 or source[0][0]!=4:return None
    raw=tuple(_normal_cardinal_rgba(im) for im in source[0][1])
    keys=tuple(pixel_key(r) for r in raw)
    if keys!=expected or any(table.get(k)!=(('Headwear','None'),1<<d,keys) for d,k in enumerate(keys)):
        return None
    if any(set(r[3::4])-{0,255} for r in raw):return None
    masks=tuple(tuple(sum(1<<x for x in range(32) if r[4*(32*y+x)+3])
                      for y in range(32)) for r in raw)
    rows=[(y,m.bit_length()-(m&-m).bit_length()+1) for side in masks for y,m in enumerate(side) if m]
    if (min(y for y,w in rows),max(y for y,w in rows)+1,max(w for y,w in rows))!=(0,12,23):
        return None
    # Closure is only the common tiny opaque crown rectangle at y=0.
    # No other cap, bottom, broad brim or inferred top artwork is emitted.
    top=[{x for x in range(32) if side[0]&(1<<x)} for side in masks]
    if any(len(q)!=3 or max(q)-min(q)!=2 for q in top):return None
    if top[0]!={30-x for x in top[1]} or top[2]!={31-x for x in top[3]}:return None
    common=set.intersection(*[{r[4*x:4*x+4] for x in q} for r,q in zip(raw,top)])
    sample=next((x for x in sorted(top[0]) if raw[0][4*x:4*x+4] in common),None)
    if sample is None:return None
    # Generated exact visible RGB words remove even a theoretical raw-hash
    # collision. Store only the opaque texels in source scan order.
    pigments=tuple(tuple(int.from_bytes(r[i:i+4],'little') for i in range(0,4096,4) if r[i+3])
                   for r in raw)
    return keys,masks,sample,pigments

def write_wide_headwear(output,proof):
    if proof is None:return
    keys,masks,sample,pigments=proof
    with output.open('a',encoding='ascii',newline='\n') as out:
        out.write('\n#define PRIMERA_WIDE_HEADWEAR_PROOF 1\n')
        out.write('inline constexpr uint64_t wideHeadwearFrames[4] = {'+
                  ','.join(f'0x{x:016x}ull' for x in keys)+'};\n')
        out.write('inline constexpr uint32_t wideHeadwearAlpha[4][32] = {\n')
        for side in masks:out.write('{'+','.join(f'0x{m:08x}u' for m in side)+'},\n')
        out.write('};\ninline constexpr unsigned wideHeadwearCapX = '+str(sample)+';\n')
        offsets=[0]
        for side in pigments:offsets.append(offsets[-1]+len(side))
        out.write('inline constexpr unsigned wideHeadwearPigmentOffsets[5] = {'+
                  ','.join(str(x) for x in offsets)+'};\n')
        out.write('inline constexpr uint32_t wideHeadwearPigments[] = {\n')
        for side in pigments:out.write(','.join(f'0x{x:08x}u' for x in side)+',\n')
        out.write('};\n')

# Source-audited animation: the common front is not a positive receipt.
KITTY_HEADWEAR_SOURCE=('icons/mob/clothing/head/costume.dmi','kitty',(
    (0xdba74312a0974bb9,0x3e9f30f370e123f9,0x288afa8ce251f80c,0x13fcfc5139423920),
    (0xdba74312a0974bb9,0x66e953bb24745a6d,0xbfeab92d17797a98,0xc4eca199e3849ad4),
    (0x2239afc8e4a31539,0xecd2cf8b069fe169,0x5e7464eca4a6ce58,0xf32c734aac30f9d4),
    (0xdba74312a0974bb9,0x136dc2d1f049842d,0x0f2ae399bfe43928,0x9cdd2c7d06b310c4),
    (0xdba74312a0974bb9,0x0652eb1ca974e579,0xdb695e9e8fcde6fc,0xae2895be5de4f438),
))
KITTY_NATIVE_MASKS=(14,14,15,14,14)
def collect_kitty_headwear(root,table,verified):
    if not verified:return None
    path,state,expected=KITTY_HEADWEAR_SOURCE
    try:
        source=[(dirs,arts) for name,dirs,arts in _cardinal_art_groups(root/path) if name==state]
    except (OSError,ValueError):return None
    if len(source)!=5 or any(d!=4 for d,_ in source):return None
    frames=tuple(tuple(_normal_cardinal_rgba(im) for im in arts) for _,arts in source)
    if tuple(tuple(pixel_key(r) for r in group) for group in frames)!=expected:return None
    masks=[];pigments=[]
    for phase,group in enumerate(frames):
        alpha=[];colors=[]
        for d,r in enumerate(group):
            key=expected[phase][d]
            if KITTY_NATIVE_MASKS[phase]&(1<<d):
                if table.get(key)!=(('Headwear','None'),1<<d,expected[phase]):return None
            else:
                # Source audit found an additional unrelated role occurrence.
                # The existing catalogue keeps Headwear with unresolved
                # alternates; require its exact fail-closed form, never add
                # this key to the set of positive native receipts.
                if table.get(key)!=(('Headwear','None'),1,(key,UNKNOWN_VIEW,UNKNOWN_VIEW,UNKNOWN_VIEW)):
                    return None
            if set(r[3::4])-{0,255}:return None
            a=tuple(sum(1<<x for x in range(32) if r[4*(32*y+x)+3]) for y in range(32))
            # Two observed components separated by a genuinely blank line.
            if a[7] or any(a[:2]) or any(a[19:]):return None
            if not any(a[2:7]):return None
            if d in (1,2,3) and not any(a[8:19]):return None
            alpha.append(a)
            colors.append(tuple(int.from_bytes(r[i:i+4],'little') for i in range(0,4096,4) if r[i+3]))
        masks.append(tuple(alpha));pigments.append(tuple(colors))
    return expected,KITTY_NATIVE_MASKS,tuple(masks),tuple(pigments)

def write_kitty_headwear(output,proof):
    if proof is None:return
    keys,native,masks,pigments=proof
    with output.open('a',encoding='ascii',newline='\n') as out:
        out.write('\n#define PRIMERA_KITTY_HEADWEAR_PROOF 1\ninline constexpr uint64_t kittyHeadwearFrames[5][4] = {\n')
        for row in keys:out.write('{'+','.join(f'0x{x:016x}ull' for x in row)+'},\n')
        out.write('};\ninline constexpr uint8_t kittyHeadwearNativeMask[5] = {'+
                  ','.join(map(str,native))+'};\n')
        out.write('inline constexpr uint32_t kittyHeadwearAlpha[5][4][32] = {\n')
        for group in masks:
            out.write('{\n')
            for row in group:out.write('{'+','.join(f'0x{x:08x}u' for x in row)+'},\n')
            out.write('},\n')
        out.write('};\ninline constexpr unsigned kittyHeadwearPigmentOffsets[5][5] = {\n')
        offset=0
        for group in pigments:
            row=[offset]
            for side in group:offset+=len(side);row.append(offset)
            out.write('{'+','.join(map(str,row))+'},\n')
        out.write('};\ninline constexpr uint32_t kittyHeadwearPigments[] = {\n')
        for group in pigments:
            for row in group:out.write(','.join(f'0x{x:08x}u' for x in row)+',\n')
        out.write('};\n')

# Exact pinned two-variant N rear source proofs, all heads. Generated only when
# the entire DMI inventory matches the independently full-corpus alias audit.
# Extra/missing/modified source art disables these optional approximate shells.
REAR_HEADWEAR_CORPUS_SHA='e49d1ca8a11a47b7e48e44b351e3e51a19c40a437fc54fbcb86f7b63b1695b70'
REAR_HEADWEAR_CORPUS_COUNT=2528
REAR_HEADWEAR_SOURCES=(
    ('icons/mob/clothing/head/utility.dmi','hardhat0_white','hardhat1_white',(
        (0xffc571f158c6ec7f,0xcae0d33096dc4b61,0x478b1a9a3dd50698,0xf5bc8705fdf2a9bc),
        (0x4ad3d23f2b0ddf70,0xcae0d33096dc4b61,0xb17de6717bfb54c0,0xe69c2475d14f05d4))),
    ('icons/mob/clothing/head/utility.dmi','hardhat0_yellow','hardhat1_yellow',(
        (0x3792be718e95d2e1,0x3996d81d73e1e861,0x33853bf80198ad40,0x1ffee279b3fff2a0),
        (0xdc54cc39ef9b657a,0x3996d81d73e1e861,0x19cbb27f74e5ae36,0x2fbbdf3c35887ace))),
    ('icons/mob/clothing/head/helmet.dmi','helmet','helmet-novisor',(
        (0x00f105798c850586,0xd03137cdd44065cd,0xec2501a204ca9a46,0xb965505117515a16),
        (0x65cb25c018216aa0,0xd03137cdd44065cd,0x1196db135487965c,0x866be1fdf75232f4))),
)
def collect_rear_headwear(root,table):
    paths=sorted((p.relative_to(root).as_posix(),p) for folder in ('icons','modular_bandastation')
                 for p in (root/folder).rglob('*') if p.suffix.lower()=='.dmi' and p.is_file())
    if len(paths)!=REAR_HEADWEAR_CORPUS_COUNT:return ()
    identity=hashlib.sha256()
    try:
        for name,p in paths:
            if p.is_symlink():return ()
            raw=p.read_bytes();blob=hashlib.sha1(f'blob {len(raw)}\0'.encode()+raw).hexdigest()
            identity.update(name.encode()+b'\0'+f'{blob}:{len(raw)}'.encode()+b'\n')
    except OSError:return ()
    if identity.hexdigest()!=REAR_HEADWEAR_CORPUS_SHA:return ()
    out=[]
    for path,state0,state1,proof in REAR_HEADWEAR_SOURCES:
        exact={state:tuple(views) for state,views in frames(root/path) if state in (state0,state1)}
        rear=proof[0][1]
        if proof[1][1]!=rear or exact.get(state0)!=proof[0] or exact.get(state1)!=proof[1]:continue
        if any(key not in table or table[key][0]!=('Headwear','None') for group in proof for key in group):continue
        if table[rear][1]!=2:continue
        out.append((rear,*proof[0],*proof[1]))
    return tuple(out)
def write_rear_headwear(output,records):
    with output.open('a',encoding='utf-8',newline='\n') as out:
        out.write('\n#define PRIMERA_REAR_HEADWEAR_PROOF 1\ninline constexpr uint64_t rearHeadwearProofs[][9] = {\n{0,0,0,0,0,0,0,0,0},\n')
        for r in records:out.write('{'+','.join(f'0x{x:016x}ull' for x in r)+'},\n')
        out.write('};\n')

# Two exact static buttoned/unbuttoned outer rear aliases. Full pinned
# DMI + configuration + known fitted-mask namespace and the actual source
# toggle declarations must agree; no generic closure guess.
REAR_OUTER_SOURCE_FILES=(
    'code/datums/components/toggle_suit.dm',
    'code/modules/clothing/suits/jobs.dm',
    'code/modules/clothing/suits/labcoat.dm',
    'code/modules/clothing/suits/toggles.dm',
)
REAR_OUTER_SOURCE_DIGEST='fb618aaf2a72932c1c58484ca49e651e9b2bbe3f77a2bca926d4f6e15b82717f'
REAR_OUTER_SOURCES=(
    ('icons/mob/clothing/suits/jacket.dmi','cargo_jacket','cargo_jacket_t',(
        (0x40afeb76bd63db95,0x66eea86584caa67c,0xecaf54cb1f585d8c,0xe8c92d98a74775e8),
        (0x5696494798f66621,0x66eea86584caa67c,0x40610d8adb92a932,0xe35e9aae9b9c97b2))),
    ('icons/mob/clothing/suits/labcoat.dmi','labcoat','labcoat_t',(
        (0x70c39fb21436d9f4,0x662c62665f8468c6,0x029e631ac69ba4a0,0x063184a5db49e66c),
        (0x4d727a9f7094c165,0x662c62665f8468c6,0xea7d34e0510e5346,0x47a5e0762836204a))),
)
def collect_rear_outer(root,table):
    # Import only at generation time; clothing compiler uses family/tag
    # from this module and the existing dependency remains acyclic at load.
    from compile_clothing_presets import exact_corpus, exact_tree, fit_source_guard
    if not exact_corpus(root) or not fit_source_guard(root) or not exact_tree(
            root,[root/p for p in REAR_OUTER_SOURCE_FILES],4,REAR_OUTER_SOURCE_DIGEST):
        print('Rear outer proof disabled: exact visual and toggle source namespace required')
        return ()
    out=[]
    for path,a,b,proof in REAR_OUTER_SOURCES:
        exact={state:tuple(views) for state,views in frames(root/path) if state in (a,b)}
        rear=proof[0][1]
        if rear!=proof[1][1] or exact.get(a)!=proof[0] or exact.get(b)!=proof[1]:continue
        if any(key not in table or table[key][0]!=('Outer','None') or not table[key][1]&(1<<d)
               for group in proof for d,key in enumerate(group)):continue
        if table[rear][1]!=2:continue
        out.append((rear,*proof[0],*proof[1]))
    # All reviewed source cases or none, fail closed independently.
    return tuple(out) if len(out)==len(REAR_OUTER_SOURCES) else ()

def write_rear_outer(output,records):
    if not records:return # previous exact generated registry stays byte-identical
    with output.open('a',encoding='utf-8',newline='\n') as out:
        out.write('\n#define PRIMERA_REAR_OUTER_PROOF 1\ninline constexpr uint64_t rearOuterProofs[][9] = {\n{0,0,0,0,0,0,0,0,0},\n')
        for r in records:out.write('{'+','.join(f'0x{x:016x}ull' for x in r)+'},\n')
        out.write('};\n')


def compile_character_layers(root, output):
    table, native_only = collect(root, with_native_only=True)
    if not any(x[0] == ('Body', 'Chest') for x in table.values()):
        raise ValueError(f'No unambiguous human torso frames in {root}')
    large = collect_large_overlays(root)
    neutral_vest = collect_vest_consensus(root, table)
    neutral_glove = collect_glove_consensus(root, table)
    # This inventory fingerprint covers every DMI, including unrelated sheets.
    # On partial or changed inputs do not emit the additional tinted proof.
    exact_dmi_corpus = verified_backpack_corpus(root)
    tinted_heads = []
    cardinal_garments = collect_cardinal_garment_views(
        root, table, tinted_heads=tinted_heads if exact_dmi_corpus else None)
    hair_cover, held_clear = collect_face_cover_proofs(root, table)
    # Write into a sibling then replace. A partial catalogue cannot be read
    # by the C++ compiler if another local tool starts a build concurrently.
    pending = output.with_suffix(output.suffix + '.tmp')
    write_table(table, pending, native_only)
    write_large_overlays(pending, large)
    write_vest_consensus(pending, neutral_vest)
    write_glove_consensus(pending, neutral_glove)
    write_cardinal_garment_views(pending, cardinal_garments)
    write_rear_headwear(pending,collect_rear_headwear(root,table))
    write_tinted_headwear(pending,tinted_heads)
    write_wide_headwear(pending,collect_wide_headwear(root,table,exact_dmi_corpus))
    write_kitty_headwear(pending,collect_kitty_headwear(root,table,exact_dmi_corpus))
    write_backpack_corpus_proof(pending,exact_dmi_corpus)
    write_rear_outer(pending,collect_rear_outer(root,table))
    # Independent, fail-closed face cover metadata; ordinary role/view table
    # remains byte-identical for the same source corpus.
    write_hair_eye_cover(output.with_name('hair_eye_cover.generated.h'),hair_cover,held_clear)
    pending.replace(output)
    print(f'{len(table):,} character layer fingerprints, {len(large):,} large held overlays, '
          f'{len(native_only):,} native-only control aliases, '
          f'{len(neutral_vest):,} neutral vest aliases, {len(neutral_glove):,} neutral glove aliases, '
          f'{len(cardinal_garments):,} exact cardinal garment groups, '
          f'{len(tinted_heads):,} tint-conditioned headwear rears -> {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root', type=Path, default=default_assets_root(__file__))
    args = parser.parse_args()
    compile_character_layers(args.assets_root, Path(__file__).with_name('character_layers.generated.h'))
