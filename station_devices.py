# SPDX-License-Identifier: AGPL-3.0-only
"""Equipment drawn in plan view and on wall faces in Primera."""
import re
from machinery_meshes import MACHINE,cut
from structure_meshes import Mesh,WALL,TALL
from structure_parts import texel
from door_meshes import rectangles
import vent_meshes

FLOOR_DEVICE, MOUNTED, COLOURED = 57,58,59
GAS = {'canister','gas_meter','thermoregulator','stationary_tank'}
PLANS = {'pipe','duct','vent','pump','conveyor','floor_light','sensor','pad','turret_base'}
SPECIAL = {'disposals','iv_stand','grinder','ticket','coffee','slots','scan_gate','field_gen',
           'shower','crystal','sleeper','stasis','dehydrator','dry_rack','disktoaster','crossing',
           'roulette','map_table','radar','heater','compact_core','shield_generator','portal',
           'fax','binder','cell_charger','laptop','scope','grill','griddle'}
MOUNTS = {'control','wall_screen','surveillance','luminaire'}
# Loose wall frames share the in-service texture. Require a mounting offset.
MOUNT_ONLY = {'tram-controller','telescreen','telescreenb','button','req_comp_off','defibrillator_mount','penlite_mount',
              'digital_clock_base','migniter','entertainment_frame'}
PIPES = {'simple','manifold','bridge_pipe','multiz','he-simple','he-manifold','he-junction','color_adapter'}


def equipment(path,icon,state):
    family = path.split('/')[3]
    stem = icon.rsplit('/',1)[-1].removesuffix('.dmi')
    if stem=='compact_core' and state=='core': return 'compact_core'
    if stem=='shuttle' and state=='heater': return 'heater'
    if family=='nebula_shielding':
        if state=='portgen1_1': return 'generator'
        if state=='radioactive_shielding': return 'shield_generator'
    if family=='power' and state=='radar': return 'radar'
    if family=='restaurant_portal' and state=='portal': return 'portal'
    if family=='computer' and state=='laptop': return 'laptop'
    if family=='expedition_sample_analyzer' and state=='microscope': return 'scope'
    if family in ('porta_turret','porta_turret_cover') and state=='turretCover': return 'turret_base'
    if family=='transport' and state=='tram-controller': return 'control'
    if family=='fax' and state=='fax': return 'fax'
    if family=='cell_charger' and state=='ccharger': return 'cell_charger'
    if family=='bookbinder' and state=='binder': return 'binder'
    if family=='grill' and state=='grill_open': return 'grill'
    if family=='griddle' and state.startswith('griddle'): return 'griddle'
    if state=='computer' and stem in ('computer','patrol_consoles'): return 'console'
    if state=='slots' and stem=='computer': return 'slots'
    if (stem,state) in (('sleeper','sleeper'),('sleeper','partypod'),('harvester','harvester')):
        return 'sleeper'
    if family=='stasis' and state=='stasis': return 'stasis'
    if family=='smartfridge':
        return {'dehydrator-icon':'dehydrator','drying-rack':'dry_rack','disktoaster':'disktoaster'}.get(state)
    if family in ('transport','static_signal') and state=='crossing-inbound': return 'crossing'
    if family=='roulette': return 'roulette'
    if family=='minimap_table': return 'map_table'
    if family=='prisongate': return 'pad'
    if family=='sleeper' and stem=='survival_pod': return 'stasis'
    if stem=='abductor' and state in ('chem_dispenser','core','camera'): return 'profile'
    if family=='computer' and state in ('television','plaque'): return 'wall_screen'
    if family=='power' and state=='term': return 'duct'
    if family=='power' and state=='portgen1_1': return 'generator'
    if stem in ('hypertorus','turbine','particle_accelerator','fluid_ducts'): return 'pump'
    if stem=='manufactorio' or state=='unloader-corner': return 'conveyor'
    if family=='hydroponics' and 'soil' in state: return 'pad'
    if family=='camera' and state=='camera_off': return 'surveillance'
    if family=='recycler' and state=='grinder-o0': return 'conveyor'
    if family=='trading_card_button' or state in ('conveyor_switch_oneway','control','switch-off'):
        return 'control'
    if state in ('controller','pflash1-p','growing_vat_small','ninja_sleeper_open','launcher','condimaster',
                 'HPLC_debug','holograph_on','explosive_compressor','teg','battery_port','beacon0','tracker_base',
                 'wabbajack_statue','ai-slipper0','turret_frame','unloader','on_8'):
        return 'profile'
    if family=='scanner_gate' and state.startswith('scangate'): return 'scan_gate'
    if family=='field' and state=='Field_Gen': return 'field_gen'
    if family=='power' and state in ('sm','sm_shard','sm_small'): return 'crystal'
    if family=='shower' and state=='shower': return 'shower'
    if family=='atmos_shield_gen': return 'duct'
    if family=='teleport' and state=='tele0': return 'pad'
    if family in ('ctf','nuclearbomb','relay_transport','tanya_transport','overmap_autocannon',
                  'ship_engine','nutrient_paste','abductor','static_signal','ai_voicechanger'):
        if state=='alien-pad-idle': return 'pad'
        return 'profile'
    if icon=='icons/map_icons/objects.dmi':
        if family=='meter': return 'gas_meter'
        if '/portable_atmospherics/canister' in path: return 'canister'
        if '/components/tank' in path: return 'stationary_tank'
        if '/unary/thermomachine' in path: return 'thermoregulator'
        return None
    if family=='air_sensor' and state=='gsensor1': return 'sensor'
    if family=='disposal' and state in ('disposal','intake'): return 'disposals'
    if family=='iv_drip': return 'iv_stand'
    if family=='reagentgrinder' and state=='juicer': return 'grinder'
    if family=='ticket_machine': return 'ticket'
    if family=='coffeemaker': return 'coffee'
    if family in ('implantchair','gulag_teleporter','skill_station') and state=='implantchair': return 'scanner'
    if family in ('digital_clock','lift_indicator','barsign'): return 'wall_screen'
    if family in ('flasher','sparker','elevator_control_panel','turretid') and stem=='wallmounts': return 'control'
    if family=='computer':
        if state in ('entertainment_frame','cellconsole_1'): return 'wall_screen'
        if state in ('control_boxp','mining','pandemic0','terminal','vendor','computer') and stem!='computer':
            return 'profile'
    if family in ('botpad','mass_driver','holopad','igniter','launchpad','navbeacon','mechpad',
                  'teambuilder','piratepad','quantumpad','artifact_scanpad','bluespace_beacon'): return 'pad'
    if family=='transport' and state.startswith(('indi_','desto_')): return 'wall_screen'
    if family=='transport' and state.startswith(('sensor','rectifier','home-controller')): return 'control'
    if family in ('ecto_sniffer','cell_charger','teapot','plate_press','dish_drive','modular_shield','netpod',
                  'destructive_scanner','fishing_portal_generator','byteforge','photobooth','artifact',
                  'overmap_artillery_tray','overmap_autocannon_loader','overmap_combat_power','overmap_ship_shield',
                  'overmap_cruise_controller','overmap_drop_launcher','satellite','normandy_suit_storage',
                  'redspace_rift_sealer','transformer','atmos_shield_gen','exoscanner','anomalous_crystal',
                  'trading_card_holder','static_signal','greenscreen_camera','mineral','hypnochair'):
        return 'profile'
    if family=='porta_turret' and state.endswith(('_off','_lethal')): return 'profile'
    if family=='atmospherics':
        if stem in PIPES: return 'pipe'
        if stem in ('binary_devices','trinary_devices'):
            return 'pump' if state!='circ_base' else 'profile'
        if stem=='unary_devices':
            return 'vent' if state.startswith(('vent','scrub','passive','dpvent')) else 'duct'
        if stem=='miners': return 'profile'
        if state in ('crystallizer-off','tank_compressor-open','core_rotor'): return 'profile'
    if family=='light':
        if state.startswith('floor'): return 'floor_light'
        if state.startswith(('tube','bulb')): return 'luminaire'
    if family=='camera' and state in ('camera','xraycamera'): return 'surveillance'
    if stem=='wallmounts':
        if state in ('telescreen','req_comp_off','newscaster_off','pod_off','gulag_off'): return 'wall_screen'
        if state.startswith(('button','tram','access_','passpad','keycardpad','auth_','airlock_','lockdown')):
            return 'control'
    if family=='conveyor' and state.startswith('conveyor_map'): return 'conveyor'
    if family in ('keycard_auth','mining_weather_monitor','defibrillator_mount'): return 'control'
    if family=='incident_display': return 'wall_screen'
    if family=='computer' and state in ('tram_controls','tram_alt_controls'): return 'control'
    if family=='sleeper' and stem=='sleeper' and state!='console': return 'cryopod'
    if family=='plumbing':
        return 'profile' if state not in ('pipe_input','pipe_output','manifold','filter','splitter') else 'duct'
    if family=='portable_atmospherics' and stem=='atmos': return 'profile'
    if family in ('power','deployable_turret','shieldgen','redspace_stabilizer','redspace_rift_scanner',
                  'tanya_relay','tanya_resource_storage','tanya_fabricator','modular_shield_generator',
                  'syndicatebomb','ninja_teleporter','harvester','loot_locator','ltsrbt','mech_bay_recharge_port',
                  'fugitive_capture','fugitive_locator','shuttle_scrambler','fat_sucker','gizmo','spaceship_navigation_beacon'):
        if family!='power' or state in ('emitter','ca','ptank','battery','grounding_rod0','coil0','protoemitter',
                                         'beaconsynd0','crafter','portagrav','charged_crystal','floodlight'):
            return 'profile'
    return None


def runtime_states(style,state,states):
    if style=='binder': return ['binder1','binder2']
    if style=='grill': return ['grill','grill_on']
    if style=='griddle': return [k for k in states if re.fullmatch('griddle([123]|stand)_(on|off)',k)]
    if style=='radar': return ['radar_on','radar_off']
    if style=='compact_core': return ['core_open','core_normal','core_quiet','core_overdrive']
    if style=='portal': return ['portal-open']
    if style=='shield_generator': return [state+s for s in ('_on','_open','_broken')]
    if style=='laptop': return ['laptop_broken']
    if style=='stasis' and state=='stasis': return ['stasis_on','stasis_broken','stasis_maintenance']
    if style=='map_table': return ['on']
    if state=='prisongate_on': return ['prisongate_off','prisongate_turningoff','prisongate_turningon']
    if style=='crossing': return ['crossing-outbound']
    if style=='disktoaster': return ['disktoaster-broken']
    if style=='dehydrator': return ['dehydrator','dehydrator-broken']
    if style=='surveillance': return [state+s for s in ('_on','_off','_emp','_in_use')]
    if state=='term': return ['term-f']
    if state=='tram_controls': return ['tram','tram_1','tram_2','tram_NIS','tram_broken']
    if style=='sleeper': return [state+'-open',state+'_loaded',state+'_on']
    if style=='slots': return ['slots_broken']
    if style=='scan_gate': return [state+'_open']
    if style=='sensor': return ['gsensor0']
    if style=='grinder': return ['juicer-on','juicer-beaker']
    if style=='coffee': return [s for s in states if s.startswith('coffeemaker_pot_')]
    if style=='disposals': return [state+'-flush']
    if style=='scanner' and state=='implantchair':
        return [state+s for s in ('_occupied','_open','_unpowered','_open_unpowered')]
    if style=='pad':
        if state=='holopad0': return ['holopad1','holopad_open','holopad_ringing']
        return [state+'1',state.removesuffix('0')+'1']
    if style=='pipe':
        if state.startswith('manifoldlayer'): return ['manifoldlayer_center']
        if state.startswith('adapter'): return ['adapter_center']
        if state.startswith('bridge'): return ['bridge_center']
        if state.startswith('pipe11'): return [k for k in states if re.fullmatch(r'pipe[01][01]-[1-5]',k)]
    if style in ('vent','duct','pump'):
        prefix = state.split('_')[0]
        if prefix in ('vent','scrub','inje','connector','passive','dpvent'):
            return [k for k in states if k.startswith(prefix) and not any(x in k for x in ('map','cap','emissive'))]
        if prefix in ('filter','mixer','pump','volpump','dvalve','mvalve','pvalve','passgate','tgate','tpump'):
            return [k for k in states if re.fullmatch(prefix+r'_(on|off|flow|01|10|nopower)-\d(_f)?',k)]
    if style=='conveyor' and state.startswith('conveyor'):
        return [k for k in states if re.fullmatch(r'conveyor-?[01](-flipped)?',k)]
    if style=='luminaire': return [state+'_emergency']
    if style=='wall_screen' and state=='telescreen': return ['telescreenb']
    if style=='cryopod': return [state+'-open',state+'-o',state+'-anim']
    if style in MOUNTS:
        prefix = re.sub(r'(off|standby|normal|0)$','',state)
        return [k for k in states if k.startswith(prefix) and k[len(prefix):] in
                ('on','off','standby','cycle','process','alert','1','2','3','-nopower','_in_use','_emp','_off','_on')]
    return []


def relief_plan(m,style,state):
    if style=='vent' and vent_meshes.build(m,state):
        return # reviewed runtime square slats / circular recessed fan
    # Every run is measured on the current frame, so an elbow, disconnected
    # stub or offset pipe occupies exactly its own part of the tile. Two
    # successive insets give the tubing a convex, stepped cross section.
    pixels = m.image.load()
    cells = {(x,y) for y in range(m.h) for x in range(m.w) if pixels[x,y][3]>8}
    rows = [[0]*m.w for _ in range(m.h)]
    levels = {'pipe':(1.3,2.45,2.9),'pump':(1.4,3.2,4.6),'duct':(1,2,2.7),
              'conveyor':(.6,1.1,1.6),'floor_light':(.4,.75,1),'vent':(.5,1,1.25),
              'sensor':(1,1.7,2),'pad':(.4,.8,1.1),'turret_base':(.4,.9,1.4)}[style]
    if state=='bridge_center': levels=(3.1,4.1,4.6)
    for z in levels:
        for x,y in cells: rows[y][x]=z
        cells = {(x,y) for x,y in cells if
                 all((x+dx,y+dy) in cells or not (0<=x+dx<m.w and 0<=y+dy<m.h)
                     for dx,dy in ((0,-1),(0,1),(-1,0),(1,0)))}
    for x,y,r,b,z in rectangles(rows):
        # Sample the corresponding area of the unrotated, live composite.
        m.box((x+r-m.w)/2,(y+b-m.h)/2,.1,r-x,b-y,z,m.sample(x,y),top=cut(m,x,y,r,b))
    if style=='vent' and state.startswith('scrub'):
        x,y = (m.bounds[0]+m.bounds[2]-m.w)/2,(m.bounds[1]+m.bounds[3]-m.h)/2
        m.drum(x,y,1.35,3.25,1.35,'frame',8,.8)
    if style=='conveyor' and state.startswith('conveyor'):
        # The roller rails follow the visible edge pattern, even on corners.
        for y in (2,m.h-3):
            for x in (2,m.w-3):
                if pixels[x,y][3]>8: m.drum(x-m.w/2,y-m.h/2,1.7,1,.45,'metal',6)


def fixture(m,style,state):
    l,t,r,b = m.bounds
    w,h = r-l,b-t
    box = m.box
    if style=='luminaire':
        if state.startswith('tube'):
            box(0,1,-4,w,2,4,'frame',front=cut(m,l,t,r,b))
            box(0,2.6,-3.5,w-7,2,2.8,'light',front=cut(m,l+4,t+1,r-4,b))
            for x in (-w/2+2,w/2-2): box(x,2,-4,4,4,4,'frame')
        else:
            box(0,1,-3,6,2,3,'frame')
            m.drum(0,2,-7,2.9,4,'body',8,.85)
            m.drum(0,2,-8,2,1,'light',8,1.45)
    elif style=='surveillance':
        box(0,1,-3,8,2,3,'metal')
        box(0,3,-4,3,4,2,'body')
        box(0,5,-6,7,5,4,'metal',front='body')
        box(0,8,-5.5,4,1.5,3,'dark')
        box(0,9,-5,2,.8,2,'accent')
    elif style=='wall_screen' and h>6 and w>5:
        lip = max(2,h//5)
        box(0,1.2,-h,w,2.4,h,'frame')
        box(0,2.4,-lip,w-1,2,lip,'body',front=cut(m,l,t,r,t+lip))
        box(0,2.4,-h,w-1,2,lip,'frame',front=cut(m,l,b-lip,r,b))
        for x in (-w/2+1,w/2-1): box(x,2.5,lip-h,2,1.7,h-2*lip,'frame')
        m.panel(0,2.55,lip-h,w-4,h-2*lip,cut(m,l+2,t+lip,r-2,b-lip))
        if state.startswith(('req_comp','newscaster')):
            box(1,4,-h,w*.62,5,1.3,'frame',top=cut(m,l+3,b-4,r-2,b))
    else:
        box(0,.8,-h,w,1.6,h,'frame',front='art')
        if w>5 and h>5:
            box(0,1.8,2-h,w-4,1,h-4,'body',front=cut(m,l+2,t+2,r-2,b-2))
        if state.startswith(('passpad','keycardpad')) and w>=10 and h>=10:
            for x in (-3,0,3):
                for z in (-4,-7,-10): box(x,2.5,z,1.5,.6,1.5,'metal')


def workstation(m,style,state):
    b,d = m.box,m.drum
    if style=='scope':
        b(0,0,0,13,9,1.5,'metal',front=cut(m,10,20,23,22))
        b(0,-3,1.5,3,2,10,'frame')
        b(0,-1,9,4,6,3,'body')
        d(0,1,7,2,6,'dark',8)
        d(0,1,13,1.5,2,'metal',8)
        b(0,1,4,8,6,.7,'metal')
        b(4,-2,7,4,2.5,2,'frame')
        b(6,-2,6.5,1.5,3,3,'body')
    elif style=='laptop':
        b(0,0,0,19,14,1.4,'frame',top=cut(m,6,17,25,25))
        b(0,-6,1.4,19,1.6,13,'dark',front=cut(m,6,4,25,17))
        for x in (-6,6): b(x,-5,1,3,2,1,'metal')
    elif style=='cell_charger':
        b(0,0,0,19,9,1.8,'dark')
        b(-8,0,1.8,3,9,9,'frame',front=cut(m,5,9,9,21),top='light')
        for y in (-3.5,3.5): b(1,y,1.8,16,2,2,'body',top='light')
        b(1,4.6,1.5,14,.6,2.2,'body',front=cut(m,9,18,23,21))
        for x in (-4,6): b(x,0,1.8,1.5,5,.7,'metal')
    elif style=='fax':
        b(0,0,0,26,17,3,'frame')
        b(-9,-1,3,7,15,7,'body',front=cut(m,2,8,10,24))
        b(-9,-1,10,4,13,2,'frame')
        for y in (-7,5): b(-9,y,9,6,4,4,'dark',top='light')
        b(4,-1,3,17,15,9,'body',top=cut(m,11,8,29,18))
        b(3,-8,12,13,2,5,'metal',front=cut(m,11,2,24,8))
        b(1,6.7,5,13,1,3,'dark')
        b(1,9,3,14,8,1,'metal',top=cut(m,9,22,23,29))
    elif style=='binder':
        for x in (-9,9):
            for y in (-6,6): b(x,y,0,2,2,5,'dark')
        b(0,0,4,21,15,9,'frame',front=cut(m,5,18,27,27))
        b(0,-2,13,23,12,8,'body',front=cut(m,4,6,28,18))
        b(0,5,15,19,2,2,'dark')
        b(0,6,13,22,5,1,'metal')
        for i,x in enumerate((-5,0,5)):
            d(x,-2,21,2.3,3,texel(m,10+5*i,5),8)
    elif style in ('grill','griddle'):
        b(0,0,0,23,18,2,'dark')
        b(0,0,2,21,17,10,'frame',front=cut(m,5,21,27,31))
        b(0,0,12,25,19,3,'body',front=cut(m,4,18,28,21))
        if style=='grill':
            for x in range(-10,11,2): b(x,0,15,1,16,1,'metal')
            for x in (-14,14): b(x,0,13,4,12,1,'light')
            if state=='grill_open': b(0,-9,15,22,2,10,'frame',front=cut(m,5,1,27,11))
            else: b(0,0,16,22,17,2,'frame')
        else:
            b(0,0,15,24,18,1,'metal',top=cut(m,3,2,29,19))
            b(0,9,6,4,2,4,'light',front=cut(m,14,24,18,28))


def appliance(m,style,state):
    box,drum = m.box,m.drum
    if style in ('laptop','scope','binder','fax','cell_charger','grill','griddle'):
        workstation(m,style,state)
    elif style=='radar':
        for x in (-9,9):
            for y in (-6,6):
                box(x,y,0,2,2,35,'frame')
                box(x,y,0,3,3,2,'dark')
        for z in (15,31,35): box(0,0,z,21,15,1.5,'metal')
        for y in (-6,6):
            for sign in (-1,1):
                x1,x2 = -8*sign,8*sign
                m.quad(((x2-1,y,31),(x2+1,y,31),(x1+1,y,16),(x1-1,y,16)),'body')
        drum(0,0,36,6,4,'frame',10)
        box(0,0,40,17,10,3,'metal',front=cut(m,8,10,24,14))
    elif style=='heater':
        box(0,0,1,16,18,10,'frame',top=cut(m,10,9,22,21))
        for x in (-10,10):
            box(x,0,0,7,21,13,'dark',top='body')
            box(x,0,13,3,16,1,'metal')
        box(0,10,3,14,3,5,'frame',front=cut(m,10,22,22,27))
        for x in (-7,0,7): box(x,13,1,4,6,4,'dark')
    elif style=='compact_core':
        for x in (-10,10):
            box(x,0,0,7,20,12,'frame')
            box(x,0,12,4,15,2,'accent')
        box(0,-2,0,14,17,11,'body')
        drum(0,3,11,5,3,'metal',10,.8)
        drum(0,3,14,2,1,'dark',8)
        box(0,6,2,10,4,8,'frame',front=cut(m,11,17,21,27))
    elif style=='shield_generator':
        box(0,0,0,56,22,5,'dark')
        for x in (-22,22):
            box(x,0,5,14,20,14,'body',front=cut(m,1 if x<0 else 49,35,15 if x<0 else 63,51))
            drum(x,0,19,4,8,'metal',8,.8)
        drum(0,-3,5,11,27,'frame',12)
        drum(0,-3,32,10,5,'light',12,.64)
        drum(0,-3,37,7,6,'body',12)
        box(0,8,4,20,9,25,'dark',front=cut(m,22,32,42,62))
    elif style=='portal':
        for x in (-12,12): box(x,0,0,2,5,39,'frame',front='metal')
        box(0,0,39,24,6,5,'body',front=cut(m,3,0,27,5))
        box(0,0,0,23,5,1,'dark')
        if state!='portal-open': m.panel(0,0,1,22,38,cut(m,5,8,25,30),.52)
    elif style=='roulette':
        drum(0,0,0,12,2,'dark',16)
        drum(0,0,2,14,9,'accent',16)
        drum(0,0,11,15,2,'light',16,.92)
        drum(0,0,13,11,1,'frame',16,.97)
        drum(0,0,14,8,1,texel(m,16,14),16)
        drum(0,0,15,1.1,2,'metal',8)
        box(0,14,4,10,1,5,'frame',front=cut(m,11,24,21,30))
    elif style=='map_table':
        for x in (-18,18): box(x,0,0,9,18,10,'frame')
        box(0,0,10,58,22,4,'dark',front=cut(m,4,24,60,31))
        box(0,0,14,54,19,1,'body',top=cut(m,7,7,57,22))
        for x in (-28,28): box(x,0,14,2,22,2,'metal')
    elif style=='stasis':
        for x in (-12,12):
            for y in (-6,6): box(x,y,0,2,2,8,'dark')
        box(0,0,7,31,16,3,'frame')
        box(1,0,10,28,15,2,'body',top=cut(m,2,14,30,22))
        box(-12,0,12,6,14,2,'metal')
        box(0,8,7,29,1,4,'frame',front=cut(m,1,24,30,30))
    elif style=='crossing':
        box(13,0,0,6,6,3,'frame')
        box(13,0,3,3,3,38,'body')
        box(0,0,39,28,3,3,'metal')
        box(-5,0,34,21,4,5,'dark',front=cut(m,1,19,22,25))
    elif style=='dehydrator':
        box(0,0,0,26,17,3,'dark')
        box(0,0,3,26,17,8,'body',front=cut(m,2,22,29,31))
        box(0,-7,11,26,3,16,'frame')
        for x in (-12,12): box(x,0,11,2,17,16,'body')
        for z in (12,17,22): box(0,0,z,22,15,1,'metal')
        m.panel(0,8.2,11,22,16,cut(m,4,3,27,21),.6)
        box(0,0,27,26,17,2,'light')
    elif style=='dry_rack':
        for x in (-10,10): box(x,0,0,2,14,30,'frame')
        box(0,-6,2,18,2,26,'dark')
        for z in (2,9,16,23,28): box(0,0,z,19,14,1.8,'body',top='light')
        box(0,7,24,18,1,4,'frame',front=cut(m,7,3,25,7))
    elif style=='disktoaster':
        box(0,0,0,15,11,2,'dark')
        box(0,0,2,16,11,7,'body',front=cut(m,8,14,24,23))
        box(0,0,9,14,10,3,'metal',top=cut(m,9,6,23,13))
        for y in (-2,2): box(0,y,12,10,1,.15,'dark')
    elif style=='scan_gate':
        for sign in (-1,1):
            x = sign*14
            box(x,0,0,4,10,2,'dark')
            box(x,0,2,3,8,38,'frame',front='metal')
            for z in range(5,39,5):
                box(x-sign*1.6,0,z,.6,5,1,'accent')
        box(0,0,40,32,10,4,'body',top='light')
        box(0,5,40,9,1,3,'dark')
        box(0,5.6,41,5,.3,1,'accent')
    elif style=='field_gen':
        drum(0,0,0,9,3,'frame',10,.8)
        drum(0,0,3,5,17,'dark',10)
        for x,y in ((0,5),(0,-5),(5,0),(-5,0)):
            box(x,y,3,3,3,16,'body',top='light')
        drum(0,0,18,6,3,'metal',10,.68)
        drum(0,0,21,4,4,'frame',10,1.5)
        drum(0,0,25,6,3,'light',10,.6)
    elif style=='shower':
        box(0,-14,0,4,3,3,'frame')
        box(0,-14,3,1.5,1.5,34,'metal')
        box(0,-9,36,1.5,11,1.5,'metal')
        drum(0,-4,33,4,3,'light',10,.24)
        box(0,-12,13,5,2,3,'body')
        for x in (-1.5,1.5): box(x,-10,14,1.5,2,1.5,'accent')
    elif style=='crystal':
        facets = [(0,0,9,46),(-9,1,5,23),(8,3,6,27),(3,8,4,17)]
        if state!='sm': facets=[(0,0,6,25),(-4,4,3,12)]
        for x,y,r,h in facets:
            drum(x,y,0,r,h*.52,'accent',6,.88)
            drum(x,y,h*.52,r*.88,h*.48,'light',6,.035)
    elif style=='slots':
        box(0,0,0,16,13,3,'dark')
        box(0,0,3,15,12,10,'accent',front=cut(m,8,18,23,28))
        box(0,-1,13,15,10,10,'frame',front=cut(m,8,9,23,18))
        box(0,-1,23,17,11,4,'light',front=cut(m,7,3,24,8))
        box(8.5,1,11,2,2,9,'metal')
        drum(8.5,1,20,1.7,2,'accent',8)
        box(0,6,11,16,4,1,'metal')
    elif style=='sleeper':
        box(0,0,0,28,19,3,'dark')
        box(-6,0,3,15,17,9,'body',front=cut(m,2,16,17,29))
        box(-6,-4,12,13,6,9,'frame',front=cut(m,3,4,16,14))
        box(-6,3,12,13,7,1,'metal',top=cut(m,3,14,16,18))
        box(8,0,3,11,17,4,'frame')
        for y in (-7,7): box(8,y,7,11,3,6,'body')
        if 'open' not in state:
            drum(8,0,7,5,12,'metal',10,.9)
            drum(8,0,19,4.5,3,'frame',10,.6)
    elif style=='canister':
        paint = texel(m,10,20)
        drum(0,0,0,7,2,'dark',12,1.18)
        drum(0,0,2,8.25,15,paint,12)
        drum(0,0,17,8.25,3,paint,12,.73)
        drum(0,0,20,6,3,'frame',10)
        for z in (4,14,16): drum(0,0,z,8.55,1,texel(m,11,int(30-z)),12)
        drum(0,0,23,3.8,3,'body',10)
        for x in (-5.8,5.8): box(x,0,20,1.6,6,9,paint)
        box(0,0,28,13,5,1.8,paint,front=cut(m,10,2,22,4))
        box(0,7.6,13,10,2,7,'frame',front=cut(m,11,10,21,17))
        box(-2,8.5,5,2,1,6,'frame',front=cut(m,12,22,14,27))
    elif style=='stationary_tank':
        drum(0,0,0,12,3,'frame',14,1.1)
        drum(0,0,3,13.2,20,'body',14)
        drum(0,0,23,13.2,4,'metal',14,.78)
        drum(0,0,27,10,1,'light',14)
        for z in (4,20): drum(0,0,z,13.6,1.3,'frame',14)
        box(0,12.3,11,16,2.2,6,'body',front=cut(m,8,13,24,19))
    elif style=='gas_meter':
        drum(0,0,0,6,1.5,'frame',8)
        box(0,0,1.5,12,10,2,'body',top=cut(m,9,9,22,23))
        box(0,4,3.5,11,1.5,.65,'metal')
    elif style=='thermoregulator':
        box(0,0,0,27,16,2,'dark')
        for x in (-9,0,9):
            drum(x,0,2,4.5,12,'metal',10)
            for z in (6,9): drum(x,0,z,4.6,1,texel(m,9,23),10)
        box(0,0,14,28,17,11,'body',front=cut(m,2,6,29,17))
        box(-8,8.8,16,7,1,7,'frame',front=cut(m,4,8,11,15))
        box(0,0,25,26,15,1.4,'metal')
        box(14,0,14,3,3,3,'accent')
    elif style=='disposals':
        if state.startswith('intake'):
            box(0,-5,0,22,4,22,'dark')
            for x in (-9,9): box(x,0,0,3,18,22,'accent')
            box(0,0,17,19,17,6,'frame',front=cut(m,6,3,26,11))
            box(0,4,0,16,18,2,'frame',top=cut(m,8,22,24,26))
        else:
            box(0,0,0,17,15,14,'body',front=cut(m,7,16,25,29))
            box(0,0,14,18,16,2,'dark',front=cut(m,7,12,25,16),top=cut(m,9,6,23,12))
            for x in (-8,8): box(x,0,16,2,16,1.4,'accent')
            for y in (-7,7): box(0,y,16,14,2,1.4,'accent')
            box(6,8,8,1.5,1,5,'dark')
            box(6,9,12,3,2,1.2,texel(m,21,18))
    elif style=='iv_stand':
        for x in (-4,4):
            for y in (-4,4): drum(x,y,0,1.2,2,'dark',6)
            box(x,0,2,1.3,9,1.2,'frame')
        box(0,0,2,9,1.3,1.2,'frame')
        drum(0,0,3,1,30,'metal',8)
        box(3,0,32,7,1.5,1.4,'metal')
        box(6,0,30.5,1.4,1.4,2,'frame')
        box(-1,1,13,5,3,6,'frame',front=cut(m,12,10,17,16))
    elif style=='grinder':
        drum(0,0,0,7,3,'frame',12)
        box(-5,0,3,2.5,4,14,'metal')
        drum(0,0,16,7,3,'frame',12)
        drum(0,0,19,6,4,'body',12,.72)
        drum(0,0,23,3,2,'metal',10)
        drum(0,0,14,1.6,2,'dark',8)
    elif style=='ticket':
        box(0,0,0,26,12,1.5,'dark')
        box(-4,0,1.5,16,11,13,'body',front=cut(m,4,9,20,23))
        box(-4,6,4,13,2,7,'frame',front=cut(m,6,13,18,21))
        box(9,0,1.5,6,10,10,'frame',front=cut(m,23,12,29,24))
        box(9,6,2,5,4,1,'light')
    elif style=='coffee':
        box(0,0,0,24,13,2,'frame')
        box(8,0,2,9,13,13,'body',front=cut(m,20,12,29,28))
        box(-4,-4,2,15,5,10,'dark')
        box(-4,0,10,15,13,4,'body',front=cut(m,4,13,19,18))
        box(-4,1,2,14,10,1,'frame')
        box(-3,3,3,12,2,7,'frame',front=cut(m,5,18,19,26))


def device_mesh(image,style,state):
    m = Mesh(image)
    if style in GAS or style in SPECIAL:
        appliance(m,style,state)
        return m,MACHINE | (TALL if m.h>32 else 0)
    if style in PLANS:
        relief_plan(m,style,state)
        return m,MACHINE
    fixture(m,style,state)
    return m,MACHINE|WALL
