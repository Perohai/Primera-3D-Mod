# SPDX-License-Identifier: AGPL-3.0-only
"""Compile the Primera structure library and its per-frame first-person index."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import struct
import sys

from PIL import Image

HERE = Path(__file__).resolve().parent
# The embedded Python shipped with Primera does not put the script directory on sys.path.
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
from asset_utils import default_assets_root, fingerprint
from structure_meshes import FACE, HINT, KINDS, SEATS, build_mesh, recipe
from structure_glb import glb
from compile_machinery import compile_machinery
from facility_meshes import REPLICAS
from flora_meshes import potted_items
from flag_meshes import flag_items
import additional_models
import extinguisher_cabinet_meshes as extinguisher_cabinet


def read_sheet(path):
    with Image.open(path) as im:
        meta = im.info['Description']
        sheet = im.convert('RGBA')
    def number(block, field, default):
        found = re.search(rf'^\s*{field}\s*=\s*(\d+)', block, re.M)
        return int(found[1]) if found else default
    w,h = number(meta,'width',32), number(meta,'height',32)
    columns = sheet.width//w
    states = defaultdict(list)
    index = 0
    for block in re.split(r'^state\s*=',meta,flags=re.M)[1:]:
        state = block.splitlines()[0].strip().strip('"')
        dirs = number(block,'dirs',1)
        for _ in range(number(block,'frames',1)):
            for direction in range(dirs):
                x,y = index % columns * w, index // columns * h
                index += 1
                states[state].append((1+direction if dirs >= 4 else 0,(x,y,x+w,y+h)))
    return sheet, states


def variants(style, state, base, states):
    # Do not scan unrelated states on mixed sheets (e.g. toppled item chairs).
    if state or '' in states:
        yield state, style in ('crate','locker') and state.endswith('open')
    yield from additional_models.variants(style, state, states)
    if style in ('ash_plant','mushrooms') and base:
        # Lavaland chooses a numbered body on spawn and appends p on harvest.
        # Exclude loose produce and the emissive-only e variants.
        for other in states:
            if other!=state and re.fullmatch(re.escape(base)+r'[1-4]p?',other):
                yield other,False
    if style=='banner' and state+'_rolled' in states:
        yield state+'_rolled',False
    if style in ('table','glass_table','girder','window','deck','block','rack','grille','mat','partition'):
        prefix = base or re.sub(r'-\d+$','',state)
        for other in states:
            if prefix and other != state and re.fullmatch(re.escape(prefix)+r'-\d+',other):
                yield other, False
    if style in ('locker','crate','wall_case'):
        for other in (state+'_open',state+'open'):
            if other in states:
                yield other, True
    if style == 'shelf' and state.startswith('book'):
        for other in states:
            if re.fullmatch(r'book-\d+|book_connect',other):
                yield other, False
    if style == 'gurney' and state.endswith('_down'):
        yield state[:-5]+'_up', False
    if state == 'echair0':
        yield 'echair1', False
    if style=='ladder' and state=='ladder11':
        for other in ('ladder00','ladder01','ladder10'):
            if other in states: yield other,False
    if style==extinguisher_cabinet.STYLE:
        for other in extinguisher_cabinet.CONTENTS:
            if other in states:yield other,False
    if style=='steps':
        for suffix in ('-l','-m','-r'):
            if state+suffix in states: yield state+suffix,False


def rail_facing(state, direction):
    if state in ('metalcorner','plasteelcorner'):
        return {1:1,2:4,3:2,4:3}[direction]
    return {5:1,6:4,7:3,8:2}.get(direction,direction)


def write_if_changed(path, payload):
    if path.exists() and path.read_bytes() == payload:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(payload)


def remove_portable_conflicts(portable, conflicts, occupied):
    """Prefer established geometry; conflicting extra items fall back to 2D."""
    conflicts.update(portable.keys() & occupied)
    for key in conflicts:
        portable.pop(key, None)


def compile_structures(root, output=HERE, export=True):
    catalog = json.loads((HERE/'models/primera.json').read_text(encoding='utf-8'))
    shared = set(catalog['shared'])
    sheets = defaultdict(lambda: defaultdict(list))
    records = {}
    replicas = {}
    original_items = potted_items() | flag_items()
    extra_items = additional_models.items()
    if set(extra_items) & (set(original_items) | set(catalog['structures'])):
        raise ValueError('Additional item tries to overwrite an existing catalogue type')
    items = original_items | extra_items
    for path, (icon,state,base,*_) in (catalog['structures'] | items).items():
        # These stationary replicas use precisely the machine's body. Use
        # the same mesh for both catalogues and bind that frame only once.
        if (icon,state) in REPLICAS and path.startswith(('/obj/structure/showcase/machinery/tv',
                                                         '/obj/structure/spawner/syndicate')):
            replicas[path] = REPLICAS[icon,state]
            continue
        style = recipe(path,icon,state)
        records[path] = {'shape':style,'status':'no_frame','model':None}
        if icon:
            sheets[icon][state,base,style].append(path)
    # A frame match is only accepted if all users of those pixels agree on
    # geometry. Never replace an item or a machine solely because it shares art.
    matches, conflicts, touched = {}, set(), defaultdict(set)
    # Portable world objects are lower priority than existing structure and
    # machinery bindings. A shared fingerprint can never remove a working
    # stationary model, and competing portable interpretations stay sprites.
    portable_matches, portable_conflicts, portable_touched = {}, set(), defaultdict(set)
    protected = set()
    mesh_pool, chunks = {}, bytearray()
    exported = set()
    for icon, definitions in sorted(sheets.items()):
        sheet, states = read_sheet(root/icon)
        cache = {}
        for (initial,base,style), paths in sorted(definitions.items()):
            portable = additional_models.kind(style, KINDS.get(style, 54)) == additional_models.PORTABLE_ITEM
            if portable and any(not p.startswith('/obj/item/') for p in paths):
                raise ValueError('Portable model registered for non-item')
            for state,opened in variants(style,initial,base,states):
                for direction, rect in states.get(state,()):
                    # Local -Y is uphill. BYOND dir points to the next landing.
                    if style=='steps' and direction:
                        direction = {1:2,2:1,3:4,4:3}[direction]
                    elif style=='floor_vent':
                        direction=0 # incoming plan raster already has native orientation
                    if rect not in cache:
                        tile = sheet.crop(rect)
                        visible = tile.getchannel('A').getextrema()[1] > 8
                        cache[rect] = (tile, (fingerprint(tile),*tile.size) if visible else None)
                    tile, key = cache[rect]
                    if not key:
                        continue
                    # Showcase replicas (e.g. fake ID console) intentionally
                    # use the exact same shell as the functional machine.
                    if not portable and any(not p.startswith(('/obj/structure/showcase/','/obj/structure/cursed_slot_machine',
                                             '/obj/structure/fluff/fake_camera','/obj/structure/microscope',
                                             '/obj/structure/fluff/oldturret',
                                             '/obj/structure/light_fake/','/obj/structure/fluff/empty_sleeper',
                                             '/obj/structure/fluff/commsbuoy_')) for p in paths):
                        protected.add(key)
                    token = f'{icon}#{state}'
                    initial_frame = state == initial
                    if initial_frame and not records[paths[0]]['model']:
                        slug = re.sub('[^a-zA-Z0-9_-]+','_',state)[:44] or 'default'
                        filename = f'glb/{style}/{slug}_{key[0]:016x}.glb'
                        if export and filename not in exported:
                            display = tile
                            if style == 'locker' and states.get(state+'_door'):
                                display = Image.alpha_composite(tile,sheet.crop(states[state+'_door'][0][1]))
                            model,_ = build_mesh(style,display,state,opened,direction)
                            write_if_changed(output/'models'/filename,glb(model,paths[0]))
                        exported.add(filename)
                        for path in paths:
                            records[path]['model'] = filename
                    # Keep the original treatment of solid tile blockers and
                    # continuous full-tile panes. Their earlier GLBs stay available for review.
                    if style in ('block','window'):
                        for path in paths:
                            records[path]['status'] = 'legacy'
                        continue
                    # The closed and open locker share a body. BYOND supplies
                    # the open door as an extra layer, not a replacement body.
                    meshkey = (key,style,opened,state if style in ('sofa','bench','railing','ladder','steps') else '')
                    if meshkey not in mesh_pool:
                        display = tile
                        if style == 'locker' and opened and states.get(initial):
                            display = Image.alpha_composite(sheet.crop(states[initial][0][1]),tile)
                        mesh,flags = build_mesh(style,display,state,opened,direction)
                        mesh_pool[meshkey] = (len(chunks)//FACE.size,len(mesh.faces),flags)
                        chunks.extend(b''.join(mesh.faces))
                    first,count,flags = mesh_pool[meshkey]
                    if style=='railing':
                        direction = rail_facing(state,direction)
                    local_matches = portable_matches if portable else matches
                    local_conflicts = portable_conflicts if portable else conflicts
                    local_touched = portable_touched if portable else touched
                    if token in shared and not (style==extinguisher_cabinet.STYLE and
                            icon==extinguisher_cabinet.SOURCE and state==extinguisher_cabinet.BASE):
                        local_conflicts.add(key)
                    # The one empty-state wallframe alias is admissible ONLY
                    # as mounted kind58; runtime verifies real tile offset.
                    if initial_frame:
                        for path in paths:
                            local_touched[path].add(key)
                    if key in local_matches:
                        old = local_matches[key]
                        if (old[0],old[1],old[4]) != (first,count,style):
                            local_conflicts.add(key)
                        if old[2] != direction:
                            direction = 0
                    local_matches[key] = (first,count,direction,flags,style)
                    if style==extinguisher_cabinet.STYLE:
                        # BYOND may deliver the known door as a separate
                        # native overlay or an already composited frame.
                        # Bind only the exact two authored overlay pairs;
                        # no guessed variants/tints or separate door model.
                        for door in extinguisher_cabinet.DOORS:
                            if len(states.get(door,()))!=1:continue
                            actual=Image.alpha_composite(tile,sheet.crop(states[door][0][1]))
                            compound=(fingerprint(actual),*actual.size)
                            protected.add(compound)
                            old=local_matches.get(compound)
                            candidate=(first,count,0,flags,style)
                            if old is not None and old!=candidate:local_conflicts.add(compound)
                            local_matches[compound]=candidate
    for key in conflicts:
        matches.pop(key,None)
    for path, keys in touched.items():
        valid = len(keys - conflicts)
        records[path]['status'] = ('bound' if valid == len(keys) else 'partial' if valid else 'shared')
    if not matches:
        raise ValueError('No usable structure frames')
    machine_index = {}
    machines = compile_machinery(root,output,export,matches.keys() | protected,read_sheet,write_if_changed,
                                 records_out=machine_index)
    remove_portable_conflicts(portable_matches, portable_conflicts,
                              matches.keys() | protected | machines.keys() | conflicts)
    for path,keys in portable_touched.items():
        valid = len(keys - portable_conflicts)
        records[path]['status'] = ('bound' if valid == len(keys) else 'partial' if valid else 'shared')
    matches.update(portable_matches)
    for path,owner in replicas.items():
        entry = machine_index[owner]
        if not entry['model'] or entry['status']!='bound':
            raise ValueError(f'Unbound machine replica: {path}')
        records[path] = entry.copy()
        filename = entry['model']
        if export:
            write_if_changed(output/'models'/filename,(output/'models/machines'/filename).read_bytes())
        exported.add(filename)
    index,geometry = bytearray(),bytearray()
    for frame in sorted(matches.keys() | machines.keys()):
        key,w,h = frame
        if frame in machines:
            payload,direction,kind,flags,_,turnable = machines[frame]
            count,priority = len(payload)//FACE.size,2
        else:
            first,count,direction,flags,style = matches[frame]
            kind = additional_models.kind(style,KINDS.get(style,54))
            turnable = style in ('locker','shelf') and w==32
            priority = 3 if style in SEATS else 2 if style != 'relief' else 1
            payload = memoryview(chunks)[first*FACE.size:(first+count)*FACE.size]
        index.extend(HINT.pack(key,len(geometry)//FACE.size,count,w,h,direction,kind,flags,priority,turnable))
        geometry.extend(payload)
    header = struct.pack('<4sII',b'MDL1',len(index)//HINT.size,len(geometry)//FACE.size)
    write_if_changed(output/'structures.generated.bin',header + index + geometry)
    report = {'types':len(records),'models':len(exported),'shapes':len({r['shape'] for r in records.values()}),
              'frames':len(matches),'ambiguous_frames':len(conflicts),
              'portable_types':len(portable_touched),'portable_frames':len(portable_matches),
              'ambiguous_portable_frames':len(portable_conflicts),
              'status':dict(Counter(row['status'] for row in records.values()))}
    if export:
        # Keep the DM structure snapshot separate from the allowlisted world items.
        manifest = {'summary':report,'items':{path:records[path] for path in items},
                    'structures':{path:records[path] for path in catalog['structures']}}
        write_if_changed(output/'models/index.json',
                         (json.dumps(manifest,ensure_ascii=False,indent=2)+'\n').encode('utf-8'))
    print('Structure library:',report)
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root',type=Path,default=default_assets_root(__file__))
    parser.add_argument('--no-glb',action='store_true',help='Only rebuild the DLL resource')
    args = parser.parse_args()
    compile_structures(args.assets_root.resolve(),export=not args.no_glb)
