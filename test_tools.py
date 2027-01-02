# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 TheSameEli
"""Regressions for portable asset tooling and source-only publication boundaries."""
import hashlib
import csv
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
from xml.etree import ElementTree
import zipfile

from PIL import Image
from PIL.PngImagePlugin import PngInfo
sys.path.insert(0, str(Path(__file__).resolve().parent))
from asset_utils import default_assets_root, fingerprint
from structure_meshes import build_mesh, FACE, HINT
from structure_glb import glb
from compile_machinery import recipe, variants
from machinery_meshes import machine_mesh, MACHINE
from compile_views import collect_views
from export_source import export_source
import package_release
from create_character_fixture import ASSETS as FIXTURE_ASSETS, prepare as prepare_character_fixture

ROOT = Path(__file__).resolve().parent


class ToolTests(unittest.TestCase):
    def test_model_coverage_matches_registered_paths_and_styles(self):
        import additional_models as added
        original=json.loads((ROOT/'models/primera.json').read_text(encoding='utf8'))['structures']
        expected=set()
        for group, rows in (('new_portable',added.items()),('upgraded_structure',original)):
            for path,(icon,state,*_) in rows.items():
                style=added.recipe(path,icon,state)
                if style:
                    expected.add((group,path,icon,state,style))
        with (ROOT/'docs/MODEL_COVERAGE.csv').open(encoding='utf-8-sig',newline='') as f:
            table=list(csv.DictReader(f))
        actual={(r['change'],r['dm_type'],r['dmi_path'],r['initial_icon_state'],r['shape_family']) for r in table}
        self.assertEqual(len(table),len(actual))
        self.assertEqual(actual,expected)
        self.assertTrue(all(r['index_status']=='bound' for r in table))

    def test_hair_audit_report_consistent(self):
        report=json.loads((ROOT/'docs/HAIR_EYE_AUDIT.json').read_text(encoding='utf8'))
        with (ROOT/'docs/HAIR_EYE_AUDIT.csv').open(encoding='utf8',newline='') as f:
            rows=list(csv.DictReader(f))
        counts=report['counts']
        self.assertEqual(len(rows),counts['native_cases'])
        self.assertEqual(len({r['id'] for r in rows}),len(rows))
        self.assertEqual(len({(r['icon'],r['state']) for r in rows}),counts['distinct_hair_states'])
        self.assertEqual(sum(int(r['model']) for r in rows),counts['modeled'])
        self.assertEqual(sum(bool(r['issues']) for r in rows),report['hard_issue_cases'])
        self.assertEqual(sum(bool(r['notes']) for r in rows),report['review_note_cases'])
        self.assertTrue(all(r['icon'].startswith(('icons/','modular_bandastation/')) for r in rows))

    def test_additional_portable_conflict_preserves_existing_model(self):
        from compile_structures import remove_portable_conflicts
        structure, machine, ambiguous, shared, safe = [(i, 32, 32) for i in range(1, 6)]
        established = {structure: 'chair', machine: 'machine'}
        portable = {key: 'new prop' for key in (structure, machine, ambiguous, shared, safe)}
        conflicts = {shared}
        remove_portable_conflicts(portable, conflicts, established.keys() | {ambiguous})
        self.assertEqual(portable, {safe: 'new prop'})
        self.assertEqual(conflicts, {structure, machine, ambiguous, shared})
        self.assertEqual(established, {structure: 'chair', machine: 'machine'})

    def test_character_fixture_preparation_is_source_only_and_non_overwriting(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder) / 'assets'
            for dest, relative in FIXTURE_ASSETS.items():
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(dest.encode('ascii'))
            fixture = Path(folder) / 'fixture'
            with self.assertRaises(ValueError):
                prepare_character_fixture(root, fixture)
            self.assertFalse(fixture.exists()) # reject unexpected art before writing
            mock_hashes = {dest: hashlib.sha256(dest.encode('ascii')).hexdigest()
                           for dest in FIXTURE_ASSETS}
            with mock.patch('create_character_fixture.PINNED_SHA256', mock_hashes):
                prepare_character_fixture(root, fixture)
                expected = set(FIXTURE_ASSETS) | {'fixture.dm', 'fixture.dme'}
                self.assertEqual({p.name for p in fixture.iterdir()}, expected)
                for dest, relative in FIXTURE_ASSETS.items():
                    self.assertEqual((fixture / dest).read_bytes(), (root / relative).read_bytes())
                self.assertEqual((fixture / 'fixture.dm').read_bytes(),
                                 (ROOT / 'tests/character_fixture.dm').read_bytes())
                self.assertFalse((fixture / 'fixture.dmb').exists())
                with self.assertRaises(FileExistsError):
                    prepare_character_fixture(root, fixture)

    def test_package_build_information_and_installer_allowlist(self):
        tree = ElementTree.parse(ROOT/'Installer.wxs')
        files = {item.attrib['Source'].replace('\\', '/')
                 for item in tree.findall('.//{http://schemas.microsoft.com/wix/2006/wi}File')}
        self.assertEqual(files, set(package_release.FILES.values()))
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for relative in package_release.FILES.values():
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                if relative != 'bin/BUILD_INFO.txt':
                    path.write_bytes((ROOT/'compatibility.json').read_bytes() if relative == 'compatibility.json' else b'fixture')
            revision = 'a' * 40
            expected = [str(root.resolve()), revision, '', 'https://github.com/Perohai/Primera-3D-Mod.git']
            with mock.patch.object(package_release, 'ROOT', root), \
                 mock.patch('package_release.subprocess.check_output', side_effect=expected):
                package_release.package(root/'archive.zip')
            with zipfile.ZipFile(root/'archive.zip') as archive:
                self.assertEqual(set(archive.namelist()), set(package_release.FILES))
                self.assertIsNone(archive.testzip())
                info = archive.read('BUILD_INFO.txt').decode('utf8')
                self.assertIn('Source: https://github.com/Perohai/Primera-3D-Mod/tree/' + revision, info)
                self.assertIn('BYOND target: 516.1694 x86', info)
                self.assertIn('Expected asset revision: 756b2da5568a2cc42aa68a8c1c3b505f83e68a93', info)
                self.assertNotIn(str(root), info)
            with mock.patch('package_release.subprocess.check_output',
                            side_effect=[str(root.resolve()), revision, ' M changed']):
                package_release.write_build_info(root)
            dirty_info = (root/'bin/BUILD_INFO.txt').read_text(encoding='utf8')
            self.assertIn('dirty', dirty_info)
            self.assertNotIn(revision, dirty_info)

    def test_girder_and_pane(self):
        tex = Image.new('RGBA',(32,32),(100,123,156,255))
        def parts(style):
            mesh,_ = build_mesh(style,tex,style)
            for face in mesh.faces:
                packed = FACE.unpack(face)
                yield [set(value/64 for value in packed[i:12:3]) for i in range(3)]
        girder = list(parts('girder'))
        # Continuous web between the two flanges, no intermediate rungs.
        self.assertTrue(any(x=={-7,7} and y=={1} and z=={2,46} for x,y,z in girder))
        self.assertFalse(any(len(z)==1 and 4 < min(z) < 44 for x,y,z in girder))
        for style in ('girder','pane'):
            heights = set().union(*(z for x,y,z in parts(style)))
            self.assertEqual((min(heights),max(heights)),(0,48))

    def test_machinery_bodies_and_glass(self):
        rows = json.loads((ROOT/'models/machinery.json').read_text(encoding='utf-8'))['machinery']
        for path, row in rows.items():
            if row[5] and path.split('/')[3:4]!=['door']:
                self.assertIsNone(recipe(path,row))
        for name,style in [('door/airlock/command','airlock'),('door/window','windoor'),
                           ('light','luminaire'),('atmospherics/components/unary/vent_pump','vent'),
                           ('portable_atmospherics/canister/oxygen','canister')]:
            path = '/obj/machinery/'+name
            self.assertEqual(recipe(path,rows[path]),style)
        self.assertEqual(recipe('/obj/machinery/computer',rows['/obj/machinery/computer']),'console')
        self.assertEqual(variants('mw_complete','microwave',[],{'mw','mwo','door_handle'}),['mw','mwo'])
        tex = Image.new('RGBA',(32,32),(100,123,156,255))
        mesh,flags = machine_mesh(tex,'console','computer',1)
        self.assertTrue(flags & MACHINE)
        # The keyboard is angled and distinct from the vertical monitor.
        faces = [FACE.unpack(f) for f in mesh.faces]
        self.assertTrue(any(v[1]!=v[7] and v[2]!=v[8] for v in faces))
        self.assertFalse(any(v[12:16]==(0,0,65535,65535) for v in faces))
        lattice,_ = build_mesh('grille',tex,'grille')
        self.assertEqual(len(lattice.faces),10)
        for face in lattice.faces:
            record = FACE.unpack(face)
            self.assertEqual(set(record[1:12:3]),{0})
            self.assertLessEqual(record[-1],136)

    def test_facility_meshes_and_bindings(self):
        from facility_meshes import SHEETS, LARGE, STYLES, FIXED, facility_mesh
        from research_meshes import TALL_BODIES
        from compile_machinery import can_turn
        from structure_meshes import TALL
        rows = json.loads((ROOT/'models/machinery.json').read_text(encoding='utf8'))['machinery']
        seen = set()
        for path,row in rows.items():
            style=recipe(path,row)
            if style not in STYLES: continue
            stem,state=Path(row[0]).stem,row[1]
            if (stem,state) in seen: continue
            seen.add((stem,state))
            size=(96,96) if style in LARGE else (32,48 if style in ('law_rack','stove','trade_terminal') else 32)
            if style in TALL_BODIES: size=(32,64)
            if style=='normandy': size=(64,64)
            mesh,flags=facility_mesh(Image.new('RGBA',size,(40,80,110,255)),style,state)
            self.assertEqual(bool(flags & TALL),size[1] in (48,64))
            if style in FIXED:
                self.assertFalse(can_turn(path.split('/')[3],style,55,size[0]))
            faces=list(map(FACE.unpack,mesh.faces))
            z=[v for f in faces for v in f[2:12:3]]
            self.assertEqual(min(z),0,style)
            self.assertLessEqual(max(z),48*64,style)
            self.assertTrue(all(f[12:16]!=(0,0,65535,65535) for f in faces),style)
            self.assertGreater(len(faces),12,style)
            glb(mesh,path)
        self.assertEqual(seen,{(stem,state) for stem,states in SHEETS.items() for state in states})
        self.assertEqual(variants('core','fusion_core',[],{'core','core_normal','core_normal_glow'}),
                         ['core','core_normal'])
        self.assertEqual(variants('sheater-off','radiator',[],{'sheater-off','sheater-heat','sheater-heat-beaker'}),
                         ['sheater-off','sheater-heat'])
        self.assertEqual(recipe('/obj/machinery/exodrone_launcher',rows['/obj/machinery/exodrone_launcher']),'dish')
        self.assertEqual(recipe('/obj/machinery/telecomms/broadcaster',rows['/obj/machinery/telecomms/broadcaster']),'dish')

    def test_engineering_bodies(self):
        from facility_meshes import facility_mesh, FLOOR
        for state,style,phase,layer in [
            ('emitter','emitter','emitter_open','emitter_overlay'),
            ('shield_wall_gen','field_pylon','shield_wall_gen_on','shieldgen_wires'),
            ('battery_port','battery_socket','battery_port-o','bp-c'),
            ('ai-slipper0','foam_jet','ai-slipper1','pressureplate'),
        ]:
            self.assertEqual(variants(state,style,[],{state,phase,layer}),[state,phase])
        tex = Image.new('RGBA',(32,32),(40,80,110,255))
        self.assertIn('foam_jet',FLOOR)
        jet,_ = facility_mesh(tex,'foam_jet','ai-slipper1')
        self.assertLessEqual(max(max(f[2:12:3]) for f in map(FACE.unpack,jet.faces)),2*64)
        self.assertEqual(variants('growing_vat','culture_vat',[],
                                  {'growing_vat','growing_vat_emagged','growing_vat_reagent','growing_vat_on'}),
                         ['growing_vat','growing_vat_emagged'])
        self.assertEqual(variants('grinder','gibber',[],{'grinder','grinder_open','grinder_jaws_active'}),
                         ['grinder','grinder_open'])

    def test_research_machines(self):
        from facility_meshes import facility_mesh
        def height(style,state,top):
            tex = Image.new('RGBA',(32,64))
            tex.paste((30,65,98,255),(1,top,31,63))
            mesh,_ = facility_mesh(tex,style,state)
            glb(mesh,state)
            return max(max(f[2:12:3]) for f in map(FACE.unpack,mesh.faces))/64
        for style,name in [('bci_chamber','bci_implanter'),('mod_chamber','mod_installer')]:
            self.assertEqual(height(style,name+'_raising',27)-height(style,name,33),6)
        self.assertGreater(height('scan_tube','tube_open',2)-height('scan_tube','tube_on',36),25)
        for state,style,phase,layer in [
            ('analyser','artifact_reader','analyser_alert','analyser_screen'),
            ('harvester','collector','harvester_loaded','harvester_dome'),
            ('tank_compressor-open','tank_compressor','tank_compressor-closed','tank_compressor-pipe'),
        ]:
            self.assertEqual(variants(state,style,[],{state,phase,layer}),[state,phase])

    def test_service_machines(self):
        from facility_meshes import facility_mesh
        for state,style,phase,layer in [
            ('flatpacker','flatpacker','flatpacker_o','flatpacker_bar'),
            ('teg','thermoelectric','teg-broken','teg-op1'),
            ('terminal','trade_terminal',None,'terminal_screen'),
            ('camera','studio_camera',None,'camera_on'),
            ('industrial','loader_storage',None,'industrial_open'),
        ]:
            self.assertEqual(variants(state,style,[],{state,phase,layer}),[state,phase] if phase else [state])
        # The exposed bay grows as individual slats disappear, in either direction.
        def shutter(state,bottom):
            tex=Image.new('RGBA',(64,64),(3,3,3,255))
            tex.paste((128,140,170,255),(4,0,31,bottom))
            mesh,_=facility_mesh(tex,'normandy',state)
            glb(mesh,state)
            return len(mesh.faces)
        self.assertLess(shutter('open',20),shutter('Up',40))
        self.assertLess(shutter('Down',40),shutter('closed_active',63))
        self.assertEqual(shutter('Up',40),shutter('Down',40))

    def test_potted_plants(self):
        from flora_meshes import potted_items
        from structure_meshes import recipe as shape
        tex = Image.new('RGBA',(32,32),(32,145,45,255))
        states=set()
        for path,(icon,state,_) in potted_items().items():
            self.assertEqual(shape(path,icon,state),'potted')
            states.add(state)
            mesh,flags=build_mesh('potted',tex,state)
            self.assertFalse(flags)
            faces=list(map(FACE.unpack,mesh.faces))
            for i in range(3):
                axis=[n/64 for f in faces for n in f[i:12:3]]
                self.assertGreater(max(axis)-min(axis),7,state)
                if i==2:
                    self.assertEqual(min(axis),0,state)
                    self.assertLess(max(axis),36,state)
            glb(mesh,path)
        self.assertEqual(states,{f'plant-{i:02d}' for i in range(1,30)} | {'applebush','potty','fern'})

    def test_plant_variants_and_harvest(self):
        from compile_structures import variants as frames
        from structure_meshes import recipe as shape
        states=['flower1','flower2','flower2p','flower2e','flowerpod2','flower']
        self.assertEqual(list(frames('ash_plant','flower1','flower',states)),
                         [('flower1',False),('flower2',False),('flower2p',False)])
        tex=Image.new('RGBA',(32,32),(30,115,43,255))
        tex.putpixel((4,5),(250,70,30,255))
        tex.putpixel((25,23),(90,120,250,255))
        for family in ('flora','decoration'):
            path='/obj/structure/'+family+'/bush/flowers_br'
            self.assertEqual(shape(path,'icons/obj/fluff/flora/ausflora.dmi','brflowers_1'),'flowerbed')
        for path in ('flora/bush/jungle/b','decoration/bush/jungle/b','expedition_research_source'):
            self.assertEqual(shape('/obj/structure/'+path,'icons/obj/fluff/flora/jungleflora.dmi','bushb1'),'shrub')
        mesh,_=build_mesh('flowerbed',tex,'brflowers_1')
        used={f[12:16] for f in map(FACE.unpack,mesh.faces)}
        for xy in ((4,5),(25,23)):
            self.assertIn(tuple(round(c*65535) for c in mesh.sample(*xy)),used)
        def height(state):
            model,_=build_mesh('ash_plant',tex,state)
            return max(max(f[2:12:3]) for f in map(FACE.unpack,model.faces))
        self.assertLess(height('flower2p'),height('flower2'))

    def test_flag_mounts_and_folds(self):
        from structure_meshes import WALL, recipe as shape
        from compile_structures import variants as frames
        tex=Image.new('RGBA',(32,32))
        tex.paste((10,100,215,255),(2,6,30,26))
        self.assertEqual(shape('/obj/structure/sign/flag/ssc','flags.dmi','flag_ssc'),'wall_flag')
        self.assertEqual(shape('/obj/item/sign/flag/ssc','flags.dmi','folded_ssc'),'folded_flag')
        self.assertEqual(shape('/obj/structure/sign/logo','signs.dmi','nt'),'plaque')
        wall,flags=build_mesh('wall_flag',tex,'flag_ssc')
        self.assertEqual(flags,WALL)
        cloth=[f for f in map(FACE.unpack,wall.faces) if f[12]!=f[14]]
        self.assertGreater(len({v for f in cloth for v in f[1:12:3]}),10)
        self.assertTrue(all(min(f[1:12:3])>0 and max(f[2:12:3])<=0 for f in cloth))
        cloth_states={'banner','banner_rolled','fire','fire_rolled'}
        self.assertEqual(list(frames('banner','banner','',cloth_states)),
                         [('banner',False),('banner_rolled',False)])
        for style,state in [('folded_flag','folded_ssc'),('banner','banner'),('banner','banner_rolled')]:
            model,flags=build_mesh(style,tex,state)
            z=[v/64 for f in map(FACE.unpack,model.faces) for v in f[2:12:3]]
            self.assertEqual(min(z),0)
            self.assertFalse(flags)
            if style=='folded_flag': self.assertLess(max(z),3)
            else: self.assertGreater(max(z),30)
            glb(model,state)

    def test_tabletop_and_rail_footprints(self):
        from compile_structures import rail_facing
        tex = Image.new('RGBA',(32,32),(92,54,18,255))
        for style in ('table','glass_table'):
            mesh,_ = build_mesh(style,tex,'wood_table-0')
            top, = [v for v in map(FACE.unpack,mesh.faces) if set(v[2:12:3])=={12*64}]
            self.assertGreater(top[12],.1*65535)
            self.assertLess(top[14],.9*65535)
            self.assertLessEqual(top[15],.61*65535)
        def bounds(state,direction):
            mesh,_ = build_mesh('railing',tex,state,direction=direction)
            x,y = [],[]
            fx,fy = [(0,1),(0,-1),(1,0),(-1,0)][rail_facing(state,direction)-1]
            for v in map(FACE.unpack,mesh.faces):
                for a,b in zip(v[:12:3],v[1:12:3]):
                    x.append((fy*a+fx*b)/64)
                    y.append((fy*b-fx*a)/64)
            return (min(x),min(y),max(x),max(y))
        self.assertEqual(bounds('railing',1),(-16,13,16,16))
        self.assertEqual(bounds('railing',3),(13,-16,16,16))
        for d in (5,6,7,8):
            self.assertEqual(bounds('railing',d),(-16,-16,16,16))
        self.assertEqual(bounds('railing_corner',1),(13,13,16,16))
        self.assertEqual(bounds('railing_end',1),(-16,13,-13,16))
        self.assertEqual(bounds('railing_end_flip',2),(-16,-16,-13,-13))

    def test_structural_mesh_formats(self):
        tex = Image.new('RGBA',(32,32),(100,123,156,255))
        mesh, flags = build_mesh('tank',tex,'fuel')
        self.assertEqual((HINT.size,FACE.size),(24,34))
        self.assertGreater(len(mesh.faces),200)
        payload = glb(mesh,'tank')
        magic,version,total,n,kind = struct.unpack_from('<4sIII4s',payload)
        self.assertEqual((magic,version,total,kind),(b'glTF',2,len(payload),b'JSON'))
        doc = json.loads(payload[20:20+n])
        self.assertEqual(doc['accessors'][0]['count'],len(mesh.faces)*4)
        self.assertEqual(doc['accessors'][-1]['count'],len(mesh.faces)*6)

    def test_directional_frames_stay_in_their_animation_phase(self):
        # One static tile, then two animation phases in S/N/E/W order.
        meta = PngInfo()
        meta.add_text('Description', 'width = 1\nheight = 1\nstate = "idle"\ndirs = 1\nframes = 1\n'
                                     'state = "move"\ndirs = 4\nframes = 2\n')
        sheet = Image.new('RGBA', (3, 3))
        sheet.putdata([(i, 0, 0, 255) if i else (0, 0, 0, 0)
                       for i in (1, 2, 3, 4, 4, 5, 6, 7, 0)])
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / 'icons').mkdir()
            sheet.save(root / 'icons' / 'test.dmi', format='PNG', pnginfo=meta)
            hints, data = collect_views(root)

        def hint(value):
            return hints[fingerprint(Image.new('RGBA', (1, 1), (value, 0, 0, 255))), 1, 1]

        self.assertEqual(len(hints), 6)
        self.assertEqual(hint(4)[2], 0b1100)
        self.assertNotEqual(hint(3)[0], hint(6)[0])
        group, dirs, mask = hint(6)
        self.assertEqual((dirs, mask), (4, 0b0010))
        south, north, east, west = struct.unpack_from('<4I', data, group)
        self.assertEqual(west, 0)
        self.assertEqual([data[at + 5] for at in (south, north, east)], [5, 6, 7])

    def test_transparent_rgb_is_not_identity(self):
        a = Image.new('RGBA', (2, 2), (255, 0, 100, 0))
        b = Image.new('RGBA', (2, 2), (0, 0, 0, 0))
        self.assertEqual(fingerprint(a), fingerprint(b))
        a.putpixel((0, 0), (255, 0, 100, 255))
        self.assertNotEqual(fingerprint(a), fingerprint(b))

    def test_empty_asset_root_fails_before_writing(self):
        with tempfile.TemporaryDirectory() as temp:
            result = subprocess.run(
                [sys.executable, str(Path(__file__).with_name('compile_geometry.py')),
                 '--assets-root', temp], capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('Missing icons/', result.stderr)
            self.assertEqual(list(Path(temp).iterdir()), [])

    def test_source_export_excludes_private_and_runtime_data(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / 'source'
            manifest = export_source(output)
            self.assertIn('README.md', manifest)
            for name in ('compile_views.py', 'directional_views.h', 'views-resource.cmd', 'views.rc',
                         'test_direction_art.py', 'check_model_facing.h', 'prepare_facing_qa.py',
                         'check_mannequin_qa.h', 'prepare_mannequin_qa.py', 'mannequin_qa.py', 'test_mannequin_qa.py', 'docs/MANNEQUIN_QA.md', 'docs/DEVELOPMENT_LOG.md',
                         'Play-Primera3D.ps1', 'ss13_3d.ico', 'ASSET_CREDITS.txt', 'models/primera.json',
                         'Launcher.cs', 'Launcher.xaml', 'Skyline.cs', 'LauncherTests.cs', 'build-launcher.cmd', 'Installer.wxs',
                         'structure_meshes.py','structure_models.h','structure_parts.py','structure_glb.py',
                         'compile_machinery.py','machinery_meshes.py','models/machinery.json',
                         'station_devices.py','facility_meshes.py','process_meshes.py','door_meshes.py',
                         'industrial_meshes.py','research_meshes.py','service_meshes.py',
                         'flora_meshes.py','flag_meshes.py',
                         'character_model.h', 'character_clothing.h', 'character_layers.h', 'character_hair.h',
                         'compile_character_layers.py', 'check_character3d.cpp',
                         'hair_eye_cover.py', 'hair_eye_cover.h', 'test_hair_eye_cover.py', 'test_hair_eye_cover.cpp',
                         'gags_source_recipes.py', 'character_gags_material.h', 'check_backpack_overprint.h', 'check_backpack_overprint_sources.py',
                         'tests/check_backpack_overprint_sources.cpp', 'check_gags_material_matrix.cpp', 'gags_material_matrix.py', 'test_gags_material_runtime.py',
                         'test_gags_mesh_cache.cpp', 'check_headwear_tint.cpp', 'test_headwear_tint.py', 'prepare_headwear_tint_qa.py',
                         'prepare_bartender_smoke.py', 'docs/BACKPACK_SURFACE_PAINT.md', 'docs/HEADWEAR_EXACT_TINT.md', 'docs/DOT_2027-01-02.md', 'audit_mask_sprint_delta.py', 'check_gags_mesh_projection.cpp', 'check_messenger_alias_ownership.py', 'prepare_bartender_palette_qa.py', 'docs/DOT_2027-01-02_STAGE2.md', 'check_gags_residual_sources.py', 'docs/GAGS_RESIDUAL_SOURCE_AUDIT.md', 'check_skirt_source_geometry.py', 'tests/check_skirt_source_geometry.cpp', 'prepare_fit_palette_qa.py', 'test_fit_palette_qa.py', 'docs/SPRINT3_QA.md', 'docs/DOT_2027-01-02_STAGE3.md', 'audit_worn_recipe_inventory.py', 'check_gags_recipe_coverage_sources.py', 'check_garment_profile_sources.py', 'tests/check_garment_profile_sources.cpp', 'check_headwear_coverage_sources.py', 'docs/GAGS_RECIPE_SOURCE_CENSUS.md', 'docs/GAGS_SOURCE_COVERAGE.json', 'docs/HEADWEAR_COVERAGE_SOURCE_TRIAGE.md', 'prepare_recipe_matrix_qa.py', 'test_recipe_matrix_qa.py', 'tests/recipe_matrix_stage4.json', 'docs/SPRINT4_QA.md', 'docs/DOT_2027-01-02_STAGE4.md', 'character_linked_footwear.h', 'character_wide_headwear.h', 'check_linked_footwear_sources.py', 'test_linked_footwear.cpp', 'test_wide_headwear_sources.py', 'tests/check_wide_headwear_geometry.cpp', 'docs/WIDE_HEADWEAR_SOURCE_PROFILE.md', 'prepare_fancy_hat_receipts.py', 'prepare_residual_alpha_qa.py', 'tests/recipe_matrix_stage5.json', 'tests/stage5_chain_cut_migration.json', 'docs/SPRINT5_QA.md', 'docs/DOT_2027-01-02_STAGE5.md', 'benchmark_gags_mixed.py', 'character_draped_coat.h', 'character_kitty_headwear.h', 'check_draped_coat_sources.py', 'docs/DRAPED_COAT_SOURCE_PROFILE.md', 'docs/NEXT_WORN_RECIPE_BATCHES.md', 'docs/SPRINT6_QA.md', 'prepare_fractional_logo_qa.py', 'prepare_kitty_receipts.py', 'prepare_reviewed_cut_receipts.py', 'test_draped_coat.cpp', 'test_gags_mixed_runtime.py', 'test_kitty_headwear_sources.py', 'tests/check_kitty_headwear_geometry.cpp', 'tests/recipe_matrix_stage6.json', 'tests/stage6_trench_cut_review.json', 'docs/DOT_2027-01-02_STAGE6.md', 'test_sprint2_qa.py', 'docs/SPRINT2_QA.md', 'docs/GAGS_MATERIAL_MATRIX.md', 'test_gags_material_matrix.py',
                         'compile_clothing_presets.py', 'character_presets.h', 'character_preset_types.h', 'character_preset_reference.h',
                         'test_clothing_presets.py', 'prepare_gags_qa.py', 'check_gags_renderer.h', 'gags_qa.py', 'tests/gags_qa_plan.json',
                         'prepare_eye_qa.py', 'check_eye_qa.h', 'eye_qa.py', 'check_eye_shape_qa.h', 'eye_shape_qa.py', 'prepare_hair_eye_qa.py', 'hair_eye_qa.py', 'docs/HAIR_EYE_AUDIT.csv', 'docs/HAIR_EYE_AUDIT.json', 'prepare_face_qa.py', 'check_face_qa.h', 'face_qa.py',
                         'wardrobe_qa.py', 'test_wardrobe_qa.py', 'check_wardrobe_qa.h', 'tests/wardrobe_qa_priority.json', 'tests/wardrobe_qa_risk.json', 'docs/WARDROBE_AUDIT.csv', 'docs/WARDROBE_PRIORITY.csv',
                         'compile_vest_consensus.py', 'test_vest_consensus.py', 'docs/WORK_IN_PROGRESS.md',
                         'local_character_pose.h', 'check_local_character_pose.h', 'check_character_atlas.h', 'check_character_renderer.h', 'check_character_clothing_profile.h', 'check_character_hair.h',
                         'test_hair_coffeehouse.py', 'test_hair_coffeehouse.cpp', 'character_hair_compact.h', 'character_hair_compact_catalog.h',
                         'generate_hair_compact_catalog.py', 'test_hair_compact.cpp', 'hair_seam_qa.py', 'prepare_hair_seam_qa.py', 'check_hair_seam_qa.h', 'prepare_hair_seam_guard_qa.py', 'hair_profile_qa.py', 'docs/HAIR_SEAM_QA.md', 'test_character_layers.py',
                         'tests/character_fixture.dm', 'create_character_fixture.py',
                         'additional_models.py', 'portable_item_meshes.py', 'equipment_meshes.py',
                         'power_cell_meshes.py', 'test_power_cell_meshes.py', 'preview_power_cells.py', 'prepare_environment_qa.py', 'check_environment_qa.h',
                         'wooden_barricade_meshes.py', 'test_wooden_barricade_meshes.py',
                         'vent_meshes.py', 'test_vent_meshes.py', 'vent_composite_hints.py', 'test_vent_composite_hints.py', 'vent_plan_frames.h', 'decorative_stairs.h', 'test_decorative_stairs.cpp',
                         'extinguisher_cabinet_meshes.py', 'test_extinguisher_cabinet_meshes.py',
                         'consumable_meshes.py', 'utility_meshes.py', 'test_utility_meshes.py', 'test_equipment_meshes.py',
                         'inventory_world_objects.py', 'verify_object_roster.py', 'test_object_inventory.py', 'tests/world_object_roster.json',
                         'test_additional_model_audit.py', 'docs/ENVIRONMENT_QA.md', 'docs/MODEL_BACKLOG.md', 'docs/CHARACTER_COVERAGE.md',
                         'preview_consumables.py', 'prepare_portable_qa.py', 'docs/VISUAL_QA.md', 'docs/MODEL_COVERAGE.csv',
                         'preview_character3d.py', 'docs/CHARACTER_3D.md', 'docs/character-turnaround.png'):
                self.assertIn(name, manifest)
            self.assertNotIn('servers.txt', manifest)
            self.assertNotIn('byond-path.txt', manifest)
            self.assertNotIn('Start-LocalServer.cmd', manifest)
            self.assertNotIn('structure-models.ini', manifest)
            self.assertNotIn('server/native_3d_controls.dm', manifest)
            self.assertIn('AUTHORS.md', manifest)
            for name, digest in manifest.items():
                self.assertEqual(hashlib.sha256((output / name).read_bytes()).hexdigest(), digest)
                self.assertNotIn(Path(name).parts[0], ('bin', 'package', 'research', '.git'))
                self.assertFalse(name.endswith(('.generated.h', '.generated.bin', '.mp3', '.dll', '.exe')))
                if name.endswith('.ico'):
                    self.assertEqual(name, 'ss13_3d.ico')
            marker = output / 'keep-my-file.txt'
            marker.write_text('unchanged', encoding='utf-8')
            with self.assertRaises(FileExistsError):
                export_source(output)
            self.assertEqual(marker.read_text(encoding='utf-8'), 'unchanged')

    def test_abi_manifest_matches_compiled_constants(self):
        compatibility = json.loads((ROOT / 'compatibility.json').read_text(encoding='utf-8'))
        audit = json.loads((ROOT / 'abi-516.1694.json').read_text(encoding='utf-8'))
        header = (ROOT / 'byond_abi.h').read_text(encoding='utf-8')
        self.assertEqual(compatibility['byondVersion'], '516.1694')
        self.assertEqual(audit['version'], compatibility['byondVersion'])
        self.assertEqual(audit['hashes'], compatibility['sha256'])
        constants = {name: int(value, 16) for name, value in re.findall(
            r'constexpr unsigned (\w+) = 0x([0-9a-f]+);', header)}
        compiled = {'hardwareVtable': 'rendererVtable', 'renderScene': 'renderScene',
                    'presentScene': 'presentScene', 'lookupTexture': 'lookupTexture',
                    'getMapText': 'getMapText'}
        for key, constant in compiled.items():
            self.assertEqual(int(audit[key], 16), constants[constant], key)
        stride = re.search(r'constexpr unsigned mapIconStride = (\d+);', header)
        self.assertEqual(int(stride.group(1)), audit['mapIcon']['stride'])

    def test_assets_root_prefers_primera_environment(self):
        with mock.patch.dict(os.environ, {'PRIMERA_ROOT': 'primera-root', 'BANDASTATION_ROOT': 'old-root'}):
            self.assertEqual(default_assets_root(__file__), Path('primera-root'))
        with mock.patch.dict(os.environ, {'BANDASTATION_ROOT': 'old-root'}, clear=True):
            self.assertEqual(default_assets_root(__file__), Path('old-root'))


if __name__ == '__main__':
    unittest.main()
