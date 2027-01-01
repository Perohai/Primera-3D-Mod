# SPDX-License-Identifier: AGPL-3.0-only
"""Prepare a small compile-only BYOND avatar world from a local pinned Primera checkout.

No daemon, client, UI, network request, persistent profile or other process is opened.
Do not start a listener on a real user LAN: DreamDaemon's -invisible only hides it
from the BYOND hub. Use a genuinely offline guest/isolated test machine if testing.
"""
import argparse
import hashlib
from pathlib import Path
import shutil

ASSETS = {
    'floors.dmi':'icons/turf/floors.dmi',
    'walls.dmi':'icons/turf/walls.dmi',
    'bodyparts.dmi':'icons/mob/human/bodyparts_greyscale.dmi',
    'eyes.dmi':'icons/mob/human/human_eyes.dmi',
    'face.dmi':'icons/mob/human/human_face.dmi',
    'hair.dmi':'modular_bandastation/customization/icons/sprite_accessories/hair.dmi',
    'uniform.dmi':'icons/mob/clothing/under/captain.dmi',
    'feet.dmi':'icons/mob/clothing/feet.dmi',
    'coat.dmi':'icons/mob/clothing/suits/labcoat.dmi',
    'hands.dmi':'icons/mob/clothing/hands.dmi',
    'hats.dmi':'icons/mob/clothing/head/hats.dmi',
}


PINNED_SHA256 = {
    'floors.dmi': '7330354afbd49a6a25c65c719aca065f201db97be2395d1585a3c9633a40d517',
    'walls.dmi': 'd6bb2b6cb5b34967a7c3d5cb9a926c0168de7226b03e92f94bfa297c9b0e371d',
    'bodyparts.dmi': '407b905bf8616ce4b22c5c2a4a5797799294e468b5e9bd07ed7aa9158bee012f',
    'eyes.dmi': 'f16231cdd85784156555737a9ffb8782dfcddef9f92ba1ce73757ff39d36c0a6',
    'face.dmi': 'cd1aec4e3fb080a53c8b2faaea452aa0c1ff98edc0acf7523d11800f27a16e40',
    'hair.dmi': 'f7424d87fccf5ff790288cb68e56e090549c5db484c740cb91712e06f1f01fb5',
    'uniform.dmi': '411c2d9eb99f774df0dd88a98076848b8979ec2a9651e4bcfab2de913122d871',
    'feet.dmi': 'f61620794376c4eae3a4f2763094e18951c0a97b5bf0651962886dbc61d566c9',
    'coat.dmi': '42194327f55d16ffea1cb2cbf833b7d8763fa23deb7d9322a9eae8dd0cefd874',
    'hands.dmi': '385616de73284b6c6837a557161d0debcfcee072117f623c5ea895dbae8044d4',
    'hats.dmi': 'b1ffae3fae76e48243c42059e8b190bd5cee7e25c9601afd8ec673ab59c74c3e',
}


def prepare(root: Path, output: Path):
    root, output = root.resolve(), output.resolve()
    sources = {k: root / v for k,v in ASSETS.items()}
    for name, source in sources.items():
        if not source.is_file():
            raise FileNotFoundError(source)
        if hashlib.sha256(source.read_bytes()).hexdigest() != PINNED_SHA256[name]:
            raise ValueError(f"Unexpected art version: {source}; use pinned Primera 756b2da")
    if output.exists():
        raise FileExistsError(f"Choose a fresh fixture output: {output}")
    output.mkdir(parents=True)
    for k,v in sources.items():
        shutil.copyfile(v,output/k)
    shutil.copyfile(Path(__file__).parent/'tests/character_fixture.dm',output/'fixture.dm')
    (output/'fixture.dme').write_text('#include "fixture.dm"\n',encoding='ascii')
    print(f"Compile-only world prepared at {output}. Compile with verified DM 516.1694.")

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('assets_root',type=Path)
    p.add_argument('output',type=Path)
    a=p.parse_args();prepare(a.assets_root,a.output)
