# SPDX-License-Identifier: AGPL-3.0-only
"""Bespoke low-poly utility structures with verified Primavera world frames.

These replace the legacy generic alpha-extrusion recipes, not game physics.
No overlay-only icon is registered as an independent model. Local +Y is
forward; canonical drawings are south-facing. The compiler already rotates
each model with the verified DMI direction.
"""

from math import hypot

STYLES = {
    "utility_morgue", "utility_crematorium", "utility_morgue_tray",
    "utility_crema_tray", "utility_flatcart", "utility_janitorcart",
    "utility_dispenser", "utility_distiller", "utility_showerframe",
    "utility_stacklifter", "utility_benchpress", "utility_disposaloutlet",
}

def items():
    # All of these are existing /obj/structure records. Do not add abstract or
    # fabricated DM type paths just to make the catalogue's counts look bigger.
    return {}

_RULES = {
    ("icons/obj/structures.dmi", "morgue1"): ("bodycontainer", "utility_morgue"),
    ("icons/obj/machines/crematorium.dmi", "crema1"): ("bodycontainer/crematorium", "utility_crematorium"),
    ("icons/obj/structures.dmi", "morguet"): ("tray/m_tray", "utility_morgue_tray"),
    ("icons/obj/machines/crematorium.dmi", "cremat"): ("tray/c_tray", "utility_crema_tray"),
    ("icons/obj/structures.dmi", "flatcart"): ("flatpack_cart", "utility_flatcart"),
    ("icons/obj/service/janitor.dmi", "cart"): ("mop_bucket/janitorialcart", "utility_janitorcart"),
    ("icons/obj/structures.dmi", "dispenser"): ("tank_dispenser", "utility_dispenser"),
    ("icons/obj/medical/chemical.dmi", "separator"): ("chem_separator", "utility_distiller"),
    ("icons/obj/watercloset.dmi", "shower_frame"): ("showerframe", "utility_showerframe"),
    ("icons/obj/fluff/gym_equipment.dmi", "stacklifter"): ("weightmachine", "utility_stacklifter"),
    ("icons/obj/fluff/gym_equipment.dmi", "benchpress"): ("weightmachine/weightlifter", "utility_benchpress"),
    ("modular_bandastation/aesthetics/disposal/icons/disposal.dmi", "outlet"): ("disposaloutlet", "utility_disposaloutlet"),
}

def recipe(path,icon,state):
    match=_RULES.get((icon,state))
    if not match:
        return None
    prefix,style=match
    prefix="/obj/structure/"+prefix
    if path==prefix or path.startswith(prefix+"/"):
        return style
    return None

def kinds():
    # Free-standing structure kind: preserve the pre-existing placement
    # contract, never promote to a table, chair, locker or wall. The rendered
    # tray is a separate atom and not a new inventory access or physical support.
    return dict.fromkeys(STYLES,54)

def variants(style, initial, states):
    if style=="utility_morgue":
        options=("morgue0","morgue1","morgue2","morgue3","morgue4")
    elif style=="utility_crematorium":
        options=("crema0","crema1","crema2","crema_active")
    elif style in ("utility_stacklifter","utility_benchpress"):
        # -u is an animated main frame; -o is overlay-only, never bind it.
        options=(initial+"-u",)
    elif style=="utility_disposaloutlet":
        # Flick animation includes closed-looking frames; same geometry across
        # the sequence preserves shared-frame bindings.
        options=("outlet-open",)
    else:
        options=()
    for state in options:
        if state!=initial and state in states:
            yield state,state in ("morgue0","crema0")

def _rotate_xy(x,y,direction):
    if direction==2: return 31-x,31-y
    if direction==3: return y,31-x
    if direction==4: return 31-y,x
    return x,y

def _sample(m,x,y,direction=1):
    """Nearest *actual opaque* texel to a material anchor, not a new color."""
    x,y=_rotate_xy(x,y,direction)
    pixels=m.image.load()
    best=None; distance=10**9
    for sy in range(max(0,y-5),min(m.h,y+6)):
        for sx in range(max(0,x-5),min(m.w,x+6)):
            if pixels[sx,sy][3]>200:
                d=(sx-x)**2+(sy-y)**2
                if d<distance: best=(sx,sy);distance=d
    return m.sample(*best) if best is not None else "body"

def _rot_rect(rect,direction):
    # The source rectangles supplied below are exclusive.
    x0,y0,x1,y1=rect
    xy=[_rotate_xy(x,y,direction) for x in (x0,x1-1) for y in (y0,y1-1)]
    return min(x for x,y in xy),min(y for x,y in xy),max(x for x,y in xy)+1,max(y for x,y in xy)+1

def _top_native(m,x0,y0,x1,y1,z,rect,direction):
    region=m.region(_rot_rect(rect,direction),"body")
    corners=((x0,y0,z),(x1,y0,z),(x1,y1,z),(x0,y1,z))
    i={2:2,3:1,4:3}.get(direction,0)
    m.quad(corners[i:]+corners[:i],region,1)

def _axle_disk(m,x,y,z,r,depth,mat,sides=8):
    # Horizontal axle goes left/right; draw circular wheel/weight side caps.
    start=len(m.faces)
    m.disk(0,-depth/2,z,r,depth,mat,sides)
    m.rotate_parts(start,x,y,0,1)

def _rod_xz(m,x0,x1,z0,z1,y,width,thickness,mat):
    length=hypot(x1-x0,z1-z0)
    nx=(z1-z0)/length*thickness/2
    nz=-(x1-x0)/length*thickness/2
    ya,yb=y-width/2,y+width/2
    a=(x0+nx,ya,z0+nz);b=(x0+nx,yb,z0+nz)
    c=(x0-nx,yb,z0-nz);d=(x0-nx,ya,z0-nz)
    e=(x1+nx,ya,z1+nz);f=(x1+nx,yb,z1+nz)
    g=(x1-nx,yb,z1-nz);h=(x1-nx,ya,z1-nz)
    for face,shade in zip(((a,b,f,e),(b,c,g,f),(c,d,h,g),(d,a,e,h),(a,d,c,b),(e,f,g,h)),
                          (.84,.96,.70,.85,.72,.87)):
        m.quad(face,mat,shade)

def _morgue(m,state,direction,crema=False):
    opened=state in ("morgue0","crema0")
    casing=_sample(m,9,12,direction)
    rail=_sample(m,6,23,direction)
    inset=_sample(m,15,29,direction)
    # Low enclosed unit with a real drawer cavity in open state. The native
    # artwork is a top-down view, so paint its status markings on the lid.
    m.box(0,0,0,24,30,2,rail)
    m.box(-10.75,0,2,2.5,30,10,casing,top=rail)
    m.box(10.75,0,2,2.5,30,10,casing,top=rail)
    m.box(0,-14,2,19,2,10,casing)
    m.box(0,0,11,24,30,5,casing)
    _top_native(m,-10,-13,10,13,16.04,(6,2,26,25),direction)
    # Opening remains empty between rails. Inner back and base are dark.
    m.box(0,0,2,18,26,1.3,inset)
    if not opened:
        m.box(0,13.8,3.2,18,2.2,7.5,inset,front=rail)
        m.box(0,15.1,7,9,1.1,1.2,rail)
    else:
        m.box(-9.1,12.1,3.1,.8,5.5,.8,rail)
        m.box(9.1,12.1,3.1,.8,5.5,.8,rail)
    seam=_sample(m,7,3,direction)
    for x in (-11.95,11.95):
        m.box(x,0,11.3,.65,28,1.0,seam)
        for y in (-4,0,4):
            m.box(x,y,8.2,.8,1.4,1.2,inset)
        if not crema:
            # Native blue/green indicators stay sourced from this exact frame.
            status=_sample(m,4,14,direction)
            for y in (-3,0,3):
                m.box(x,y,10,.9,1.4,.65,status)
    if crema:
        # Existing dark heat-safe body, not a simulated fire or new emission.
        m.box(-8,-11,16,1.2,6,.7,inset)
        m.box(8,-11,16,1.2,6,.7,inset)

def _tray(m,direction,crema=False):
    dark=_sample(m,15,10,direction)
    edge=_sample(m,8,15,direction)
    # Tray resides on its own native tile when extended; no second extension
    # into the neighbouring tile or duplicate body/container/picking target.
    m.box(0,0,0,20,27,1.4,dark)
    m.box(0,0,1.4,17,24,.8,dark)
    _top_native(m,-8,-11,8,11,2.22,(9,4,23,19),direction)
    for x in (-9.5,9.5):
        m.box(x,0,1.4,1.1,27,2.5,edge)
    for y in (-13,13):
        m.box(0,y,1.4,19,1.1,2.2,edge)
    if crema: m.box(0,14,1.6,11,1.2,1.3,edge)

def _flatcart(m):
    metal=_sample(m,9,9); frame=_sample(m,14,22)
    # The visible cart has an upright handle and low cargo well; the stacked
    # flatpack overlays remain the game's own sprites, not fixed cargo.
    m.box(0,1,2,22,20,2,metal)
    m.box(0,-9,4,22,1.3,7,frame)
    m.box(-10.2,1,4,1.4,19,7,frame)
    m.box(10.2,1,4,1.4,19,7,frame)
    m.box(0,10,4,22,1.5,7,frame)
    for x in (-8,8):
        for y in (-7,7):
            _axle_disk(m,x,y,1.6,1.6,1.7,'dark')
        m.box(x,-10,3,1.5,1.5,20,metal)
    m.box(0,-10,21,18,1.9,1.9,metal)

def _janitor(m,direction):
    blue=_sample(m,11,12,direction)
    bright=_sample(m,17,9,direction)
    m.box(0,0,1.5,19,25,2,blue)
    for x in (-8,8):
        for y in (-10,10):
            _axle_disk(m,x,y,1.4,1.4,1.4,'dark')
            m.box(x,y,3.1,1.5,1.5,23,blue)
    for z in (8,16,24):
        m.box(0,-10,z,18,1.4,1.8,blue)
    for z in (8,16):
        m.box(0,1,z,17,18,1.1,blue)
    # Molded bucket is a visible part of the base sprite, not a secretly
    # supplied mop/spray/water. Native water and attachment overlays stay flat.
    m.box(0,-5,3.2,12,12,2.2,bright)
    for x in (-5.3,5.3):m.box(x,-5,5,1.4,12,9,bright)
    for y in (-10.5,.5):m.box(0,y,5,10,1.3,9,bright)
    # Front rack's blue rail and open, shallow bin edge conceal the fixed bucket from S.
    m.box(0,11,7,18,1.2,3,blue)
    m.box(0,11,15,18,1.2,2,blue)
    m.box(0,-10,26,19,1.8,1.8,bright)

def _dispenser(m):
    frame=_sample(m,24,16)
    skin=_sample(m,22,4)
    m.box(0,0,0,28,18,3,'dark')
    m.box(5,0,3,17,16,24,skin)
    # The front rack artwork already contains the fixed visible painted
    # cylinders/console. Capacity is represented by native overlays only.
    m.panel(5,8.04,4,15,22,m.region((13,3,29,29),frame))
    m.box(-8.5,-4,3,10,7,23,frame)
    for z,y in ((22,5),(15,13),(7.5,23)):
        # Three visible colored cylinder emblems have volume; they are the
        # fixed native shell artwork (NOT extra inventory from the server).
        c=_sample(m,7,y)
        m.disk(-8.5,0,z,3.3,7.8,c,sides=8)
        m.disk(-8.5,7.8,z,2.5,1.05,c,sides=8)
    for z in (10.5,18.5):
        m.box(-8.5,5,z,10,1,1.1,frame)
    m.box(0,0,27,28,18,1,skin)

def _distiller(m):
    wood=_sample(m,22,27);glass=_sample(m,9,8)
    m.box(0,0,0,26,14,2.7,wood,top=wood)
    m.box(-6,0,2.7,9,9,2,'frame')
    m.drum(-6,0,4.7,4,4,glass,8,.75)
    m.drum(-6,0,8.7,3,7,glass,8,.50)
    shine=_sample(m,8,7)
    m.drum(-6,0,4.7,4.12,.65,shine,8,.98)
    m.drum(-6,0,8.2,3.12,.55,shine,8,.97)
    m.drum(-6,0,15.7,1.5,5,glass,8,1)
    m.disk(-6,0,21.1,3.1,2.6,glass,8)
    # Lateral condenser spout and stand. No receiving beaker: it is a
    # separately visible optional overlay in chem_separator.dm.
    _rod_xz(m,-5,-1,22,21,0,2,2,glass)
    _rod_xz(m,-1,7,21,13,0,2,2,glass)
    m.box(7,0,11.7,2,2,2,shine)
    m.box(-10,-3,3,1.1,1.1,19,'metal')
    m.box(-8,-3,21.2,5,1.1,1.2,'metal')
    m.box(7,0,2.7,9,8,.8,'frame')

def _showerframe(m,direction):
    steel=_sample(m,13,22,direction)
    dark=_sample(m,17,26,direction)
    # This is the portable unfinished shower construction on the floor,
    # not the completed wall shower. Render compact pump/piping, not a
    # fabricated floor-to-ceiling enclosure.
    m.box(0,0,0,13,11,2,dark)
    m.drum(2,0,2,3.5,5,steel,8)
    m.box(-4,0,2,2.1,2.1,7,steel)
    _rod_xz(m,-4,-1,8.5,10.3,0,2.1,2.1,steel)
    _rod_xz(m,-1,4,10.3,7.3,0,2.1,2.1,steel)
    m.box(4,0,6,2.1,2.1,2,steel)
    m.box(0,-3.4,4,8,2,2,'metal')
    m.box(-3,-4.7,4.2,2.3,1.2,2.3,_sample(m,12,24,direction))
    m.box(1,-4.7,4.2,2.3,1.2,2.3,_sample(m,15,24,direction))
    # Blue and red taps sit on the visible side in the canonical sprite.
    m.box(0,4.35,4.8,5.8,2.3,2.1,steel)
    m.box(-1.4,5.9,5.25,1.3,1,1.3,_sample(m,13,26,direction))
    m.box(1.4,5.9,5.25,1.3,1,1.3,_sample(m,13,23,direction))

def _gym(m,bench=False):
    metal=_sample(m,6,7 if not bench else 20)
    cover=_sample(m,15,17)
    weight='accent'
    if bench:
        for y in (-10,10):
            m.box(0,y,0,14,2,1.5,metal)
            m.box(0,y,1.5,1.7,1.7,7,metal)
        m.box(0,0,8,9,24,2.2,cover)
        # Stepped back pad, modular low-poly support rather than one tall
        # silhouette blocking a person using the equipment.
        for i in range(3):
            m.box(0,-4-3*i,10+i*1.5,9,5,2.2,cover)
        for x in (-12,12):
            m.box(x,-6,0,2,3,20,metal)
        m.box(0,-6,19,26,1.5,1.5,metal)
        for x in (-12,12):
            _axle_disk(m,x,-6,19,3.5,2.3,weight,sides=10)
            _axle_disk(m,x,-6,19,2.4,2.8,'frame',sides=8)
    else:
        m.box(-7,-5,0,10,14,1.8,metal)
        # Separate plates in a pair of thin guide rails. Do not overlap the
        # side planes of a full solid stack with plates (visible Z-fighting).
        for x in (-11.2,-2.8):
            m.box(x,-5,2,.8,10,19,metal)
        for z in (3,6,9,12,15):
            m.box(-7,-5,z,7.2,10.3,2,weight)
        m.box(4,2,0,11,18,1.8,metal)
        m.box(4,2,2,1.5,1.5,7,metal)
        m.box(4,2,9,8,10,2.2,cover)
        m.box(4,-3,10,8,2.5,14,cover)
        for x in (-11,11):m.box(x,-9,0,1.8,1.8,28,metal)
        m.box(0,-9,27,24,2,1.9,metal)
        m.box(0,-8,24,24,1.4,1.4,metal)
        # Two identifiable angled handles in the received gym art, not
        # a generic empty chair rack. Purely representational geometry.
        handle=_sample(m,19,6)
        for sign in (-1,1):
            _rod_xz(m,0,6*sign,26.7,24,-7,1.4,1.4,handle)
            _rod_xz(m,6*sign,9.5*sign,24,20,-5.2,1.4,1.7,handle)
            m.box(9.5*sign,-4.4,19.8,2.2,2.2,1.4,'frame')

def _outlet(m,direction):
    boxmat=_sample(m,18,20,direction); edge=_sample(m,6,12,direction)
    # Solid casing and side rails. Door graphic follows the native flick
    # frame; do not guess the animation phase or conjure ejected contents.
    m.box(0,-1,0,23,18,25,boxmat)
    m.panel(0,8.04,2,19,22,m.region(_rot_rect((8,4,24,27),direction),"body"))
    for x in (-11,11):
        m.box(x,7.5,1,2.1,3,23,edge)
        m.panel(x,9.04,2,1.75,22,m.region(_rot_rect(((5 if x<0 else 24),4,(8 if x<0 else 27),27),direction),edge))
    m.box(0,6,24,24,6,2,edge)

def build(m,style,state,direction):
    d=direction if direction in (1,2,3,4) else 1
    if style=="utility_morgue":_morgue(m,state,d)
    elif style=="utility_crematorium":_morgue(m,state,d,True)
    elif style=="utility_morgue_tray":_tray(m,d)
    elif style=="utility_crema_tray":_tray(m,d,True)
    elif style=="utility_flatcart":_flatcart(m)
    elif style=="utility_janitorcart":_janitor(m,d)
    elif style=="utility_dispenser":_dispenser(m)
    elif style=="utility_distiller":_distiller(m)
    elif style=="utility_showerframe":_showerframe(m,d)
    elif style=="utility_stacklifter":_gym(m)
    elif style=="utility_benchpress":_gym(m,True)
    elif style=="utility_disposaloutlet":_outlet(m,d)
    else: raise ValueError(f"Unexpected utility style: {style}")
    return 0 # no implicit collision, opacity, wall or transparency flags
