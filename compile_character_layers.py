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
_BODY = re.compile(r'(?:default_)?human_(head|chest|[lr]_(?:arm|hand|leg))(?:_[mf])?$')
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
    if name in ('icons/mob/human/hair_masks.dmi', 'icons/mob/human/species/hair_gradients.dmi'):
        # Alpha/cutout masks are not worn hair art. Their matching pixels cannot
        # establish a hair mesh; veto the key if also used in a positive source.
        return 'veto'
    if name in _EFFECTS or '/mob/inhands/' in name:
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


def tag(kind, state):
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
        return ('Hair', 'None') if state and state != 'bald' else ('Detail', 'None')
    if kind == 'eyes-sheet':
        return ('Eyes', 'None') if state else ('Detail', 'None')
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
        else:
            table[key] = None
            return
    complete = tuple(a if a == b else UNKNOWN_VIEW for a, b in zip(prev[2], views))
    table[key] = (label, prev[1] | mask, complete)


def collect(root):
    table = {}
    for folder in ('icons', 'modular_bandastation'):
        for path in sorted((root / folder).rglob('*.dmi')):
            kind = family(path.relative_to(root).as_posix().lower())
            if not kind:
                continue
            for state, group in frames(path):
                label = tag(kind, state)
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
    return {key: (('Detail', 'None'), entry[1], entry[2])
            if entry[0][0] == 'Hair' and not whole_hair_group(entry) else entry
            for key, entry in table.items() if entry is not None}


def write_table(table, output):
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


def compile_character_layers(root, output):
    table = collect(root)
    if not any(x[0] == ('Body', 'Chest') for x in table.values()):
        raise ValueError(f'No unambiguous human torso frames in {root}')
    write_table(table, output)
    print(f'{len(table):,} character layer fingerprints -> {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root', type=Path, default=default_assets_root(__file__))
    args = parser.parse_args()
    compile_character_layers(args.assets_root, Path(__file__).with_name('character_layers.generated.h'))
