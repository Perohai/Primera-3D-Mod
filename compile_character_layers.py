# SPDX-License-Identifier: AGPL-3.0-only
"""Index only source-identifiable, 32px on-mob art, never inventory sprites or hidden equipment.

No source pixels are emitted. Hashes use exactly the normalization in volume.cpp. A key reused
by different semantic classes is discarded. A key with unambiguous semantics but different
possible views (e.g. human_head_m/f from the front) keeps only the common alternate views.
"""
import argparse
from functools import lru_cache
from pathlib import Path
import re

from PIL import Image

from asset_utils import default_assets_root, fingerprint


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


def collect(root, *, with_native_only=False):
    table = {}
    modeled_control_keys = set()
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
                    merge(table, key, label, mask, views)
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


def compile_character_layers(root, output):
    table, native_only = collect(root, with_native_only=True)
    if not any(x[0] == ('Body', 'Chest') for x in table.values()):
        raise ValueError(f'No unambiguous human torso frames in {root}')
    large = collect_large_overlays(root)
    # Write into a sibling then replace. A partial catalogue cannot be read
    # by the C++ compiler if another local tool starts a build concurrently.
    pending = output.with_suffix(output.suffix + '.tmp')
    write_table(table, pending, native_only)
    write_large_overlays(pending, large)
    pending.replace(output)
    print(f'{len(table):,} character layer fingerprints, {len(large):,} large held overlays, '
          f'{len(native_only):,} native-only control aliases -> {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root', type=Path, default=default_assets_root(__file__))
    args = parser.parse_args()
    compile_character_layers(args.assets_root, Path(__file__).with_name('character_layers.generated.h'))
