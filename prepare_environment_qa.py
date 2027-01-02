# SPDX-License-Identifier: AGPL-3.0-only
"""Exact pinned world-art fixture for optional offline D3D9 environment QA.

No BYOND/client launch. Source composites are independently composed from the
listed native state frames, not claimed to be captures of a live server.
Generated local inputs are not distributable source files.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from PIL import Image, ImageChops
from asset_utils import fingerprint
from prepare_gags_qa import Sources, PIN, norm


def prepare(assets, repository, output):
    sources = Sources(assets, repository)
    frames = {}
    manifest = {}

    def add(name, image, provenance):
        if name in frames:
            raise ValueError(f'Duplicate frame {name}')
        image = Image.frombytes('RGBA', image.size, norm(image.tobytes()))
        if not image.getbbox():
            raise ValueError(f'Blank fixture {name}')
        frames[name] = image
        manifest[name] = dict(provenance, width=image.width, height=image.height,
                              hash=f'{fingerprint(image):016x}', alpha_bounds=image.getchannel('A').getbbox())

    def source(name, icon, state, side='s', phase=0):
        image, states, digest = sources.sheet(icon)
        native = {'s': 1, 'n': 2, 'e': 3, 'w': 4}[side]
        state_frames = states[state]
        candidates = [rect for d, rect in state_frames if d in (0, native)]
        if not candidates:
            raise ValueError(f'Native cardinal missing: {icon}::{state}::{side}')
        index = phase if phase >= 0 else len(candidates) + phase
        add(name, image.crop(candidates[index]), dict(icon=icon, state=state,
            native=side, phase=index, source_sha256=digest))

    def compose(name, layers):
        result = Image.new('RGBA', (32, 32))
        for frame, color in layers:
            src = frames[frame].copy()
            if src.size != result.size:
                raise ValueError(frame)
            if color != (255, 255, 255):
                rgb = ImageChops.multiply(src.convert('RGB'), Image.new('RGB',src.size,color))
                rgb.putalpha(src.getchannel('A'))
                src = rgb
            result = Image.alpha_composite(result, src)
        add(name, result, dict(source_composition=[dict(frame=f, tint=c) for f,c in layers]))

    for name, icon, state in (
        ('table', 'icons/obj/smooth_structures/table.dmi', 'table-0'),
        ('cuff', 'icons/obj/weapons/restraints.dmi', 'handcuff'),
        ('gate', 'icons/obj/machines/scangate.dmi', 'scangate_black'),
        ('floodlight', 'icons/obj/lighting.dmi', 'floodlight_c3'),
        ('microwave', 'modular_bandastation/aesthetics/kitchen/icons/microwave.dmi','mw_complete'),
        ('arrow', 'icons/hud/screen_gen.dmi','arrow_large_white_still'),
    ): source(name, icon, state)
    import folder_meshes as folders
    source('folder_paper', folders.ICON, 'folder_paper')
    source('folder-qa-stove', 'icons/obj/machines/kitchen_stove.dmi', 'stove')
    source('folder-qa-locker', 'icons/obj/storage/closet.dmi', 'generic_open')
    for state in folders.FRAMES:
        source(state, folders.ICON, state)
        compose(state+'-with-paper', [(state, (255,255,255)), ('folder_paper', (255,255,255))])
    charge='icons/obj/machines/cell_charger.dmi'
    for name,state in (('battery','cell'),('battery-big','cellbig'),('charged','cell-standard-o1'),
                       ('charged-big','cellbig-standard-o1'),('battery-wires','grown_wires'),('charger','ccharger')):
        source(name,charge,state)
    vent='icons/obj/machines/atmospherics/unary_devices.dmi'
    pipes='icons/obj/pipes_n_cables/pipe_underlays.dmi'
    for side, dir_number in (('s',2),('n',1),('e',4),('w',8)):
        for source_kind in ('vent','scrub'):
            state='vent_out' if source_kind=='vent' else 'scrub_on'
            source(f'{source_kind}-{side}',vent,state,side)
            source(f'{source_kind}-{side}-last',vent,state,side,-1)
            source(f'{source_kind}-cap-{side}',vent,source_kind+'_cap',side)
        for pipe_kind in ('intact','exposed'):
            source(f'pipe-{pipe_kind}-{side}',pipes,f'{pipe_kind}_{dir_number}_3')
        for kind in ('vent','scrub'):
            white=(255,255,255);gray=(238,238,238)
            layers=[(f'{kind}-{side}',white),(f'{kind}-cap-{side}',gray)]
            compose(f'{kind}-flat-{side}',layers)
            compose(f'{kind}-pipe-flat-{side}',[(f'pipe-exposed-{side}',gray)]+layers)
        for kind in ('stairs','stairs_wood','stairs_frame','stairs-l','stairs-r','stairs-m'):
            source(f'{kind}-{side}', 'icons/obj/stairs.dmi', kind, side)
    for state in ('woodenbarricade','woodenbarricade_snow','plankbarricade','plankbarricade_snow'):
        source(state,'icons/obj/structures.dmi',state)
    cab='modular_bandastation/aesthetics/extinguisher_cabinet/icons/extinguisher_cabinet.dmi'
    for state in ('extinguisher','extinguisher_default','extinguisher_mini','extinguisher_advanced',
                  'extinguisher_crafted','door','door_open'):
        source('cab-'+state,cab,state)
    for kind in ('extinguisher','extinguisher_default','extinguisher_mini','extinguisher_advanced','extinguisher_crafted'):
        for door in ('door','door_open'):
            compose('cab-'+kind+'-'+door,[('cab-'+kind,(255,255,255)),('cab-'+door,(255,255,255))])
    # Append only: preserve all 118 established fixture records and order.
    # A closed beaker is not an open-cup geometry with a re-tinted label.
    for state in ('beaker','beakerlarge','beakerwhite'):
        icon='icons/obj/medical/chemical.dmi'
        source(state, icon, state)
        source(state+'-lid', icon, state+'_lid')
        compose(state+'-closed', [(state,(255,255,255)), (state+'-lid',(255,255,255))])
    # Parent reagent_containers.dm provides a separate coloured fill layer.
    # The open-cup geometry has no elevated reagent surface.
    for state in ('beaker','beakerlarge','beakerwhite'):
        source(state+'-fill100','icons/obj/medical/reagent_fillings.dmi',state+'100')
        compose(state+'-filled',[(state,(255,255,255)),(state+'-fill100',(255,255,255))])
    output.mkdir(parents=True, exist_ok=False)
    data=bytearray(struct.pack('<4sI',b'EQA1',len(frames)))
    for key,image in frames.items():
        name = key.encode('ascii')
        data.extend(struct.pack('<HHHQ',len(name), image.width, image.height, fingerprint(image)))
        data.extend(name); data.extend(image.tobytes())
    (output/'environment-input.bin').write_bytes(data)
    (output/'environment-input.json').write_text(json.dumps(dict(pin=PIN,binary_sha256=hashlib.sha256(data).hexdigest(),frames=manifest),indent=2)+'\n',encoding='utf-8')
    print(f'{len(frames)} actual pinned source/composite frames, {len(data)} bytes, SHA256 {hashlib.sha256(data).hexdigest()}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('assets',type=Path)
    parser.add_argument('repository',type=Path)
    parser.add_argument('output',type=Path)
    a=parser.parse_args()
    prepare(a.assets,a.repository,a.output)
