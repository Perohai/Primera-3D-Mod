# SPDX-License-Identifier: AGPL-3.0-only
"""Allowlisted small world objects. No worn, in-hand, map placeholders, effects or weapon models.

All geometry uses the existing tile-space Mesh and samples actual live DMI
pixels. Thin tools preserve their top silhouette as a physically thick, tapered
plate; handheld devices and supplies have deeper housings; containers use a
small lathe, open interiors, and distinct caps. Unknown/dynamic art is not
guessed. The renderer owns floor/table placement, visibility and native clicks.
"""
from math import cos, sin, tau, hypot

TOOLS = 'icons/obj/tools.dmi'
DEVICE = 'icons/obj/devices/tool.dmi'
SCAN = 'icons/obj/devices/scanner.dmi'
MED = 'icons/obj/medical/stack_medical.dmi'
SURGERY = 'icons/obj/medical/surgery_tools.dmi'
SYRINGE = 'icons/obj/medical/syringe.dmi'
JANITOR = 'icons/obj/service/janitor.dmi'
CHEM = 'icons/obj/medical/chemical.dmi'
FIRSTAID = 'icons/obj/medical/firstaid.dmi'

# Source: Primera 756b2da: engineering tool .dm files, stacks/medical.dm,
# surgery/surgery_tools.dm, reagents/reagent_containers/{syringes,hypospray,
# spray,cups/_cup}.dm, items/devices/scanners, mop/broom/lightreplacer.
# Keep concrete types only. State variants below are runtime replacements, not
# overlays or uninstantiated map-icon seeds (e.g. GAGS screwdriver/cutters).
_GROUPS = (
    ('portable_metal', TOOLS, {
        'crowbar': 'crowbar', 'crowbar/red': 'crowbar_red',
        'crowbar/large': 'crowbar_large', 'crowbar/large/old': 'crowbar_powergame',
        'wrench': 'wrench', 'wrench/medical': 'wrench_medical',
        'wirebrush': 'wirebrush',
    }),
    ('portable_power_tool', TOOLS, {
        'weldingtool': 'welder', 'weldingtool/largetank': 'indwelder',
        'weldingtool/mini': 'miniwelder', 'weldingtool/hugetank': 'upindwelder',
        'weldingtool/experimental': 'exwelder', 'screwdriver/power': 'drill',
    }),
    ('portable_extinguisher', TOOLS, {
        'extinguisher': 'fire_extinguisher0', 'extinguisher/mini': 'miniFE0',
        'extinguisher/crafted': 'coolant0', 'extinguisher/advanced': 'foam_extinguisher0',
    }),
    ('portable_meter', DEVICE, {'multitool': 'multitool'}),
    ('portable_meter', SCAN, {
        'analyzer': 'analyzer', 'analyzer/ranged': 'analyzerranged',
        'healthanalyzer': 'health', 'healthanalyzer/advanced': 'health_adv',
        'healthanalyzer/super': 'health_super', 'healthanalyzer/simple': 'first_aid',
        'healthanalyzer/simple/miner': 'miner_aid',
        'healthanalyzer/simple/disease': 'disease_aid',
        'plant_analyzer': 'hydro', 'slime_scanner': 'slime_scanner',
        't_scanner': 't-ray0', 'geiger_counter': 'geiger_off',
        'detective_scanner': 'forensicnew',
    }),
    ('portable_packet', MED, {
        'stack/medical/bruise_pack': 'brutepack',
        'stack/medical/wrap/gauze': 'gauze',
        'stack/medical/wrap/gauze/improvised': 'gauze_imp',
        'stack/medical/ointment': 'ointment',
        'stack/medical/mesh': 'regen_mesh',
        'stack/medical/mesh/advanced': 'aloe_mesh',
        'stack/medical/aloe': 'aloe_paste',
        'stack/medical/poultice': 'poultice',
        'stack/medical/bandage': 'bandage', 'stack/medical/bandage/makeshift': 'bandage_makeshift',
    }),
    ('portable_thin', MED, {
        'stack/medical/suture': 'suture', 'stack/medical/suture/medicated': 'suture_purp',
    }),
    ('portable_metal', SURGERY, {
        'retractor': 'retractor', 'hemostat': 'hemostat',
        'cautery': 'cautery', 'scalpel': 'scalpel',
    }),
    ('portable_power_tool', SURGERY, {
        'surgicaldrill': 'drill', 'circular_saw': 'saw',
    }),
    ('portable_packet', SURGERY, {'surgical_drapes': 'surgical_drapes'}),
    ('portable_bottle', SURGERY, {'stack/medical/bone_gel': 'bone-gel'}),
    ('portable_thin', FIRSTAID, {'tourniquet': 'tourniquet'}),
    ('portable_injector', SYRINGE, {
        'reagent_containers/syringe': 'syringe_0',
        'reagent_containers/syringe/bluespace': 'bluespace_0',
        'reagent_containers/syringe/piercing': 'piercing_0',
        'reagent_containers/syringe/crude': 'crude_0',
        'reagent_containers/hypospray': 'hypo',
        'reagent_containers/hypospray/medipen': 'medipen',
        'reagent_containers/hypospray/medipen/morphine': 'morphen',
        'reagent_containers/hypospray/medipen/oxandrolone': 'oxapen',
        'reagent_containers/hypospray/medipen/salbutamol': 'salpen',
        'reagent_containers/hypospray/medipen/ekit': 'firstaid',
        'reagent_containers/hypospray/medipen/blood_loss': 'hypovolemic',
    }),
    ('portable_long_tool', JANITOR, {
        'mop': 'mop', 'mop/advanced': 'advmop', 'pushbroom': 'broom0',
    }),
    ('portable_spray', JANITOR, {
        'reagent_containers/spray': 'sprayer_large',
        'reagent_containers/spray/cleaner': 'cleaner',
    }),
    ('portable_meter', JANITOR, {
        'lightreplacer': 'lightreplacer', 'lightreplacer/advanced': 'lightreplacer_high',
        'lightreplacer/blue': 'lightreplacer_blue',
    }),
    ('portable_open_cup', JANITOR, {
        'reagent_containers/cup/bucket': 'bucket',
        'reagent_containers/cup/bucket/wooden': 'woodbucket',
    }),
    ('portable_open_cup', CHEM, {
        'reagent_containers/cup/beaker': 'beaker',
        'reagent_containers/cup/beaker/large': 'beakerlarge',
        'reagent_containers/cup/beaker/plastic': 'beakerwhite',
        'reagent_containers/cup/beaker/noreact': 'beakernoreact',
        'reagent_containers/cup/beaker/bluespace': 'beakerbluespace',
        'reagent_containers/cup/tube': 'test_tube',
        'reagent_containers/cup/mortar': 'mortar',
    }),
    ('portable_bottle', CHEM, {'reagent_containers/cup/beaker/jar': 'vapour'}),
    ('portable_metal', CHEM, {'pestle': 'pestle'}),
)
STYLES = frozenset(style for style, _, _ in _GROUPS)
_ENTRIES = {
    '/obj/item/' + path: (icon, state, style)
    for style, icon, states in _GROUPS for path, state in states.items()
}


def items():
    return {path: (icon, state, '', 0, 0)
            for path, (icon, state, _) in _ENTRIES.items()}


def recipe(path, icon, state):
    entry = _ENTRIES.get(path)
    return entry[2] if entry and entry[:2] == (icon, state) else None


def variants(style, initial, states):
    """Additional root-state replacements only; never register overlay pixels."""
    extra = []
    if style == 'portable_extinguisher':
        extra.append(initial[:-1] + '1')
    elif style in ('portable_packet', 'portable_thin'):
        if initial in ('brutepack', 'gauze', 'gauze_imp', 'suture', 'suture_purp',
                       'ointment', 'regen_mesh', 'aloe_mesh', 'poultice'):
            extra += [initial + '_2', initial + '_3']
        if initial in ('regen_mesh', 'aloe_mesh'):
            extra.append(initial + '_closed')
    elif style == 'portable_injector':
        if initial in ('syringe_0', 'bluespace_0', 'piercing_0', 'crude_0'):
            extra += [initial[:-1] + str(n) for n in (1, 5, 10, 15)]
        elif initial in ('medipen', 'morphen', 'oxapen', 'salpen', 'firstaid', 'hypovolemic'):
            extra.append(initial + '0')
    elif style == 'portable_meter':
        if initial == 't-ray0':
            extra.append('t-ray1')
        elif initial == 'geiger_off':
            extra += [f'geiger_on_{n}' for n in range(1, 6)]
        elif initial in ('lightreplacer', 'lightreplacer_blue'):
            extra.append(initial + '-emagged')
    elif style == 'portable_long_tool' and initial == 'broom0':
        extra.append('broom1')
    yield from ((state, False) for state in extra if state != initial and state in states)


def _points(m):
    pix = m.image.load()
    return [(x, y) for y in range(m.h) for x in range(m.w) if pix[x, y][3] > 8]


def _bounds(m, pixels):
    l, r = min(x for x, y in pixels), max(x for x, y in pixels)+1
    t, b = min(y for x, y in pixels), max(y for x, y in pixels)+1
    return l, t, r, b


def _sample(m, xfrac, yfrac, pixels=None):
    """Choose nearest actual visible texel, not a synthetic fallback colour."""
    pixels = _points(m) if pixels is None else pixels
    l, t, r, b = _bounds(m, pixels)
    x, y = l + (r-l-1)*xfrac, t + (b-t-1)*yfrac
    px, py = min(pixels, key=lambda p: ((p[0]-x)**2 + (p[1]-y)**2,
                                        -m.image.getpixel(p)[3], p))
    return m.sample(px, py)


def _plate(m, height, max_size, taper, main_only=False):
    """Rest a thick model on XY; use the actual top and cutout side contour.

    The full top/bottom quads retain native labels, holes, colours; contiguous
    runs on the alpha boundary produce only a bounded number of side faces.
    Tapering across the model depth creates a slightly rounded case rather than
    extruding every opaque pixel into an independent cube.
    """
    pixels = set(_points(m))
    if main_only:
        # wirebrush.dmi includes one isolated opaque speck at (0,2). It is
        # not connected to the visible brush. Keep the native texture itself
        # untouched but exclude this stray sprite pixel from world geometry.
        remaining = set(pixels)
        groups = []
        while remaining:
            group = {remaining.pop()}
            todo = list(group)
            while todo:
                x,y = todo.pop()
                for q in ((x-1,y),(x+1,y),(x,y-1),(x,y+1)):
                    if q in remaining:
                        remaining.remove(q)
                        group.add(q)
                        todo.append(q)
            groups.append(group)
        pixels = max(groups, key=lambda g: (len(g), min(g)))
    l, t, r, b = _bounds(m, pixels)
    scale = min(.59, max_size/max(r-l, b-t))
    cx, cy = (l+r)*.5, (t+b)*.5
    def point(x, y, z, s=1):
        return ((x-cx)*scale*s, (y-cy)*scale*s, z)
    uv = (l/m.w, t/m.h, r/m.w, b/m.h)
    m.quad((point(l,t,height,taper), point(r,t,height,taper),
            point(r,b,height,taper), point(l,b,height,taper)), uv)
    m.quad((point(l,b,0), point(r,b,0), point(r,t,0), point(l,t,0)),
           (uv[0],uv[3],uv[2],uv[1]), .58)
    # For these small sprites the pixel-grid edge is an actual shape boundary.
    # Merge adjacent exposed edges, including inner holes of tools.
    for dx,dy,shade in ((0,-1,.78),(1,0,.82),(0,1,.93),(-1,0,.72)):
        along_x, along_y = abs(dy), abs(dx)
        exposed={(x,y) for x,y in pixels if (x+dx,y+dy) not in pixels}
        for x,y in sorted(exposed):
            if (x-along_x,y-along_y) in exposed:
                continue
            n=1
            while (x+n*along_x,y+n*along_y) in exposed:
                n+=1
            a=(x+(dx>0),y+(dy>0))
            b2=(a[0]+n*along_x,a[1]+n*along_y)
            if (dx<0 or dy>0):
                a,b2=b2,a
            k=(n-1)//2
            mat=m.sample(x+k*along_x,y+k*along_y)
            m.quad((point(*a,height,taper), point(*b2,height,taper),
                    point(*b2,0), point(*a,0)),mat,shade)


def _ring(x,y,z,r,sides):
    return [(x+r*sin(i*tau/sides), y+r*cos(i*tau/sides), z) for i in range(sides)]


def _cap(m, ring, mat, top=True, shade=1):
    # Even polygon: nondegenerate quad fan, same as Mesh.drum.
    for i in range(1,len(ring)-1,2):
        quad=(ring[0],ring[i+2],ring[i+1],ring[i])
        m.quad(quad if top else quad[::-1],mat,shade)


def _lathe(m, sections, colours, sides=8, cap_bottom=True, cap_top=True):
    """Sections are (height, radius); can reverse inward to form real cups."""
    rings=[_ring(0,0,z,r,sides) for z,r in sections]
    for k in range(len(rings)-1):
        low,high=rings[k:k+2]
        mat=colours[min(k,len(colours)-1)]
        for i in range(sides):
            j=(i+1)%sides
            m.quad((high[i],high[j],low[j],low[i]),mat,
                   .83 + .13*cos(i*tau/sides))
    if cap_bottom: _cap(m,rings[0],colours[0],False,.62)
    if cap_top: _cap(m,rings[-1],colours[-1],True,1)


def _front_patch(m, radius, z0, z1, pixels, x0=.25, x1=.75, y0=.38, y1=.84):
    """Actual front sprite label wrapped across the two front octagon facets."""
    l,t,r,b=_bounds(m,pixels)
    u0=(l+(r-l)*x0)/m.w; u1=(l+(r-l)*x1)/m.w
    v0=(t+(b-t)*y0)/m.h; v1=(t+(b-t)*y1)/m.h
    u_mid=(u0+u1)*.5
    # A minute outward offset avoids a coplanar label/shell seam.
    rad=radius+.025
    left=(-rad*.70710678,rad*.70710678)
    center=(0,rad)
    right=(rad*.70710678,rad*.70710678)
    for a,c,u,v in ((left,center,u0,u_mid),(center,right,u_mid,u1)):
        m.quad(((*a,z1),(*c,z1),(*c,z0),(*a,z0)),(u,v0,v,v1),.98)


def _dimensions(m,pixels):
    l,t,r,b=_bounds(m,pixels)
    return min(9.5,max(2.2,(r-l)*.56)), min(11.5,max(2.7,(b-t)*.56))


def _container(m,style,state):
    pixels=_points(m)
    w,h=_dimensions(m,pixels)
    color=lambda x,y: _sample(m,x,y,pixels)
    if style == 'portable_open_cup':
        # Open vessel geometry has a real lip and inner wall. It contains no
        # guessed reagent or hidden inventory. All shades come from the vessel.
        radius=w*.48
        foot=radius*.76
        rim=radius
        wall=max(.22,radius*.14)
        if state == 'mortar':
            h *= .66
            foot = radius*.65
        elif state == 'woodbucket':
            h *= .77  # the tall source silhouette includes the handle
        elif state in ('beakernoreact','beakerbluespace'):
            h *= .80  # their native silhouette is a squat, banded vessel
        h=max(2.1,h)
        base=max(.30,h*.12)
        _lathe(m,[(0,foot),(base,foot),(h*.25,radius*.95),(h*.80,radius*.95),(h,rim),
                  (h,rim-wall),(h*.78,max(.19,radius*.95-wall)),
                  (base,max(.19,foot-wall))],
               [color(.50,.90),color(.42,.84),color(.42,.62),color(.34,.36),
                color(.55,.30 if state == 'woodbucket' else .09),
                color(.55,.40 if state == 'woodbucket' else .18),color(.46,.60)],cap_top=True)
        if state.startswith('beaker'):
            # Preserve graduations, reflected bands and the actual sci-fi
            # vessel markings instead of painting all beakers one flat colour.
            _front_patch(m,radius*.95,h*.28,h*.77,pixels,.20,.80,.35,.84)
            if state=='beakerbluespace':
                for side in (-1,1):
                    m.box(side*radius*.96,0,h*.36,w*.19,w*.28,h*.28,
                          color(.10 if side<0 else .90,.57))
        if state in ('woodbucket','bucket'):
            # The sprite carries a dark rim and a folded handle. Render its
            # ornament as a small arch, never use it as a support surface.
            handle = color(.10,.26)
            rise = h*.24 if state == 'woodbucket' else h*.10
            rings=[]
            for i in range(6):
                a=i*tau/10
                x,z=radius*cos(a),h+rise*sin(a)
                dx,dz=rise*cos(a),radius*sin(a)
                scale=.16/hypot(dx,dz)
                dx,dz=dx*scale,dz*scale
                rings.append([(x-dx,-.16,z-dz),(x+dx,-.16,z+dz),
                              (x+dx,.16,z+dz),(x-dx,.16,z-dz)])
            for lo,hi in zip(rings,rings[1:]):
                for k in range(4):
                    j=(k+1)%4
                    m.quad((lo[k],lo[j],hi[j],hi[k]),handle,.84)
            m.quad(tuple(rings[0]),handle,.7)
            m.quad(tuple(rings[-1][::-1]),handle,.7)
    elif style == 'portable_extinguisher':
        # Small upright game prop: sampled cylinder paint, top fixture, valve
        # silhouette. Not a physical engineering or functional equipment model.
        radius=w*.30
        body=h*.70
        _lathe(m,[(0,radius*.85),(body*.13,radius),(body*.24,radius),
                  (body*.82,radius),(body,radius*.65)],
               [color(.48,.94),color(.54,.86),color(.51,.59),color(.47,.36)])
        m.drum(0,0,body,radius*.42,h*.12,color(.52,.24),8)
        active=state.endswith('1')
        m.box(-w*.09 if active else 0,0,body+h*.10,
              w*.60,radius*.65,h*.12,color(.60,.09))
        if state.startswith(('fire_extinguisher','foam_extinguisher')):
            # Distinct visible silhouette in the released-hose sprite; no
            # interaction or physical equipment simulation is implemented.
            accent=color(.11,.40)
            reach=radius*(1.8 if active else 1.2)
            m.box(-reach,0,body*.12,.43,.48,body*.64,accent)
            m.box(-reach*.60,0,body*.76,reach*.92,.48,.42,accent)
        elif state.startswith('miniFE'):
            m.box(radius*.63,0,body+h*.10,.32,.40,h*.11,color(.90,.28))
    elif style == 'portable_spray':
        radius=w*.36
        neck=h*.76
        _lathe(m,[(0,radius*.78),(h*.11,radius),(h*.54,radius*.93),
                  (neck,radius*.42)],
               [color(.48,.87),color(.47,.64),color(.53,.40)])
        m.drum(0,0,neck,radius*.52,h*.09,color(.50,.22),8)
        m.box(-.10*w,0,neck+h*.08,w*.65,radius*.70,h*.11,color(.52,.09))
        m.box(-.32*w,0,neck+h*.02,w*.18,radius*.40,h*.10,color(.29,.22))
    else:
        radius=w*.45
        _lathe(m,[(0,radius*.79),(h*.12,radius),(h*.76,radius),
                  (h*.88,radius*.72)],
               [color(.50,.88),color(.20,.60) if state=='bone-gel' else color(.50,.60),
                color(.22,.33) if state=='bone-gel' else color(.50,.27)])
        if state=='bone-gel':
            _front_patch(m,radius,h*.20,h*.73,pixels,.27,.78,.40,.86)
        m.drum(0,0,h*.88,radius*.67,h*.12,
               color(.82,.01) if state=='vapour' else color(.50,.08),8)


def build(mesh, style, state, direction):
    """Append deterministic local meshes, flags zero: no walls/floor blocking."""
    if style in ('portable_open_cup','portable_extinguisher','portable_spray','portable_bottle'):
        _container(mesh, style, state)
        return 0
    if style == 'portable_metal':
        _plate(mesh,.68,13,.98,state=='wirebrush')
    elif style == 'portable_long_tool':
        _plate(mesh,.92,17,.95)
    elif style == 'portable_power_tool':
        _plate(mesh,1.65,12,.94)
    elif style == 'portable_meter':
        _plate(mesh,1.9,10,.90)
    elif style == 'portable_packet':
        stack=3 if state.endswith('_3') else 2 if state.endswith('_2') else 1
        if state.startswith('gauze'):
            # Cloth rolls are shallow, not upright columns at every dark
            # outline/stitch texel. Preserve quantity artwork on top.
            _plate(mesh,.40+.23*stack,10,.98)
        elif state.startswith('ointment'):
            _plate(mesh,.57+.14*stack,10,.96)
            pixels=_points(mesh)
            l,t,r,b=_bounds(mesh,pixels)
            scale=min(.59,10/max(r-l,b-t))
            # The small light cap at the upper-left of the actual sprite
            # is visibly distinct from the body of the tube.
            x=(l+1.5-(l+r)*.5)*scale
            y=(t+1.5-(t+b)*.5)*scale
            mesh.box(x,y,0,scale*2.2,scale*2.2,.95,
                     _sample(mesh,.12,.06,pixels))
        else:
            _plate(mesh,.66 + .50*stack,10,.94)
    elif style == 'portable_thin':
        _plate(mesh,.42,10,.99)
    elif style == 'portable_injector':
        _plate(mesh,.83,10,.96)
    else:
        raise ValueError(f'Unknown portable item style: {style}')
    return 0
