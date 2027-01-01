# SPDX-License-Identifier: AGPL-3.0-only
"""Extract exact pinned DMI frames for optional, offscreen model-facing QA.

Nothing is fetched or published. Refuse non-pinned art and existing outputs.
"""
import argparse
from pathlib import Path

from asset_utils import fingerprint
from compile_structures import read_sheet

# name, DMI path, state, direction/frame occurrence, width, height, hash
FRAMES = (
    ('vendor', 'icons/obj/machines/vending.dmi', 'Cola_Machine', 0, 32, 32, 0xdd4185bfd8df4f07),
    ('locker', 'icons/obj/storage/closet.dmi', 'generic', 0, 32, 48, 0x6f77518c81d226cb),
    ('locker-open', 'icons/obj/storage/closet.dmi', 'generic_open', 0, 32, 48, 0xc4b17f4d8080bcdc),
    ('locker-door', 'icons/obj/storage/closet.dmi', 'generic_door', 0, 32, 48, 0x0c5f81d07ef716bea),
    ('microwave', 'modular_bandastation/aesthetics/kitchen/icons/microwave.dmi',
     'mw_complete', 0, 32, 32, 0xa69d65dc10fb9d8f),
    ('arcade-s', 'icons/obj/machines/computer.dmi', 'arcade', 0, 32, 32, 0x61a558e79a5d8d36),
    ('arcade-n', 'icons/obj/machines/computer.dmi', 'arcade', 1, 32, 32, 0xb477730501a94d45),
    ('arcade-e', 'icons/obj/machines/computer.dmi', 'arcade', 2, 32, 32, 0x0bfce6dd17b62768),
    ('arcade-w', 'icons/obj/machines/computer.dmi', 'arcade', 3, 32, 32, 0x569f7b1076b277ac),
    ('drink-e', 'icons/obj/medical/chemical.dmi', 'soda_dispenser', 2, 32, 32, 0x5c6bbe90f1fec1d2),
    ('cryo-w', 'modular_bandastation/cryosleep/icons/cryogenics.dmi',
     'cryopod-open', 3, 32, 32, 0x878ea5a09bdaba41),
    ('sleeper-sw', 'icons/obj/machines/sleeper.dmi', 'oldpod', 0, 32, 32, 0x67e19b93f07dd04c),
    ('sleeper-ne', 'icons/obj/machines/sleeper.dmi', 'oldpod', 1, 32, 32, 0xb702e3f3f5088430),
    ('invaders', 'icons/obj/machines/computer.dmi', 'invaders', 0, 32, 32, 0x57dadb7c3201ebac),
    ('chair-e', 'icons/obj/chairs.dmi', 'chair', 2, 32, 32, 0xcae938358a40dcea),
    ('wrench', 'icons/obj/tools.dmi', 'wrench', 0, 32, 32, 0x065f7f4c2f161a10),
    ('grille', 'icons/obj/structures.dmi', 'grille', 0, 32, 32, 0x4cbaa7d59e7306fc),
    ('door', 'modular_bandastation/aesthetics/airlocks/icons/station/public.dmi',
     'closed', 0, 32, 32, 0x63325d7e7b274b50),
    ('barsign', 'icons/obj/machines/barsigns.dmi', 'empty', 0, 64, 32, 0x4af9df7afb525669),
    ('camera-se', 'modular_bandastation/aesthetics/cameras/icons/cameras.dmi',
     'camera', 4, 32, 32, 0x5672f742594330a3),
    ('pickaxe-se', 'icons/mob/clothing/back.dmi', 'pickaxe', 4, 32, 32, 0xdb7f16e14e6dc476),
)

def extract(root: Path, output: Path):
    images = {}
    sheets = {}
    for name, icon, state, occurrence, w, h, expected in FRAMES:
        if icon not in sheets:
            sheets[icon] = read_sheet(root / icon)
        sheet, states = sheets[icon]
        _, rect = states[state][occurrence]
        tile = sheet.crop(rect)
        if tile.size != (w, h) or fingerprint(tile) != expected:
            raise ValueError(f'Unexpected art: {icon}#{state}#{occurrence}; use pinned Primera 756b2da')
        images[name] = tile.tobytes()
    output.mkdir(parents=True, exist_ok=False)
    for name, rgba in images.items():
        (output / (name + '.rgba')).write_bytes(rgba)
    print(f'Prepared {len(images)} exact visible frame inputs in {output}')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('assets_root', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    extract(args.assets_root, args.output)
