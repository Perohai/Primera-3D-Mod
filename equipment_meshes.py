# SPDX-License-Identifier: AGPL-3.0-only
"""Tile-scale 3D models for positively identified *loose* equipment.

Only object sprites from pinned DM definitions are enrolled. Mob overlays,
in-hand art and unknown/generated appearances are intentionally not scanned.
The portable item runtime owns the visibility/placement/picking decision.
"""
from math import sin, cos, tau
from collections import defaultdict
from colorsys import rgb_to_hsv


STYLES = (
    'eq_pack', 'eq_satchel', 'eq_messenger', 'eq_duffel', 'eq_case',
    'eq_belt', 'eq_webbing', 'eq_gloves', 'eq_boxing', 'eq_boots', 'eq_shoes',
    'eq_hardhat', 'eq_helmet', 'eq_spacehelmet', 'eq_welding', 'eq_cap',
    'eq_beanie', 'eq_glasses', 'eq_gasmask', 'eq_breath', 'eq_clothmask',
)

_STORAGE = 'icons/obj/storage/'
_CLOTH = 'icons/obj/clothing/'
_MAP = 'icons/map_icons/clothing/'


def _records():
    """Actual DM path + initial world icon state. Source code under
    code/game/objects/items/storage and code/modules/clothing."""
    result = {}

    def add(style, prefix, icon, mapping):
        for suffix, state in mapping.items():
            path = prefix + (('/' + suffix) if suffix else '')
            result[path] = (icon, state, style)

    packs = '/obj/item/storage/backpack'
    # backpack.dm, dufflebags.dm: ordinary departmental silhouettes.
    add('eq_pack', packs, _STORAGE+'backpack.dmi', {
        '':'backpack', 'captain':'backpack-captain', 'medic':'backpack-medical',
        'chief_medic':'backpack-chiefmedical', 'coroner':'backpack-coroner',
        'security':'backpack-security', 'industrial':'backpack-engineering',
        'botany':'backpack-hydroponics', 'chemistry':'backpack-chemistry',
        'genetics':'backpack-genetics', 'science':'backpack-science',
        'virology':'backpack-virology', 'explorer':'backpack-explorer',
        'mime':'backpack-mime', 'clown':'backpack-clown', 'cultpack':'backpack-cult',
        'holding':'bag_of_holding', 'ert':'ert_commander', 'ert/security':'ert_security',
        'ert/medical':'ert_medical','ert/engineer':'ert_engineering','ert/janitor':'ert_janitor',
        'ert/clown':'ert_clown',
    })
    add('eq_satchel', packs+'/satchel', _STORAGE+'backpack.dmi', {
        '':'satchel-norm', 'leather':'satchel-leather', 'cap':'satchel-captain',
        'med':'satchel-medical','chief_medic':'satchel-chiefmedical',
        'coroner':'satchel-coroner', 'eng':'satchel-engineering', 'sec':'satchel-security',
        'hyd':'satchel-hydroponics','chem':'satchel-chemistry','gen':'satchel-genetics',
        'science':'satchel-science','vir':'satchel-virology','explorer':'satchel-explorer',
        'flat':'satchel-flat',
    })
    add('eq_messenger', packs+'/messenger', _STORAGE+'backpack.dmi', {
        '':'messenger','cap':'messenger_captain','eng':'messenger_engineering',
        'med':'messenger_medical','chief_medic':'messenger_chiefmedical',
        'vir':'messenger_virology','chem':'messenger_chemistry','coroner':'messenger_coroner',
        'gen':'messenger_genetics','science':'messenger_science','hyd':'messenger_hydroponics',
        'sec':'messenger_security','explorer':'messenger_explorer','clown':'messenger_clown',
    })
    add('eq_duffel', packs+'/duffelbag', _STORAGE+'backpack.dmi', {
        '':'duffel','captain':'duffel-captain','med':'duffel-medical',
        'chief_medic':'duffel-chiefmedical','coroner':'duffel-coroner','explorer':'duffel-explorer',
        'hydroponics':'duffel-hydroponics','chemistry':'duffel-chemistry',
        'genetics':'duffel-genetics','science':'duffel-science','virology':'duffel-virology',
        'sec':'duffel-security','engineering':'duffel-engineering','drone':'duffel-drone',
        'clown':'duffel-clown','syndie':'duffel-syndie','syndie/med':'duffel-syndiemed',
        'syndie/ammo':'duffel-syndieammo',
    })
    add('eq_case','/obj/item/storage/briefcase',_STORAGE+'case.dmi',{'':'briefcase','secure':'secure'})

    # belt.dm: actual pouch belts and broad harnesses; no weapon holsters or
    # loose overlay contents belonging to worn state.
    belts='/obj/item/storage/belt'
    add('eq_belt',belts,_CLOTH+'belts.dmi',{
        'utility':'utility','utility/chief':'utility_ce','medical':'medical',
        'medical/paramedic':'emt','security':'security','janitor':'janibelt',
        'fannypack':'fannypack_leather',
        **{f'fannypack/{c}':f'fannypack_{c}' for c in (
            'black','red','purple','blue','orange','white','green','pink','cyan','yellow')},
    })
    add('eq_webbing',belts,_CLOTH+'belts.dmi',{
        'security/webbing':'securitywebbing','mining':'explorer1','mining/alt':'explorer2',
        'military':'militarywebbing','military/army':'military','military/assault':'assault',
        'plant':'plantbelt',
    })

    gloves='/obj/item/clothing/gloves'
    add('eq_gloves',gloves,_CLOTH+'gloves.dmi',{
        **{f'color/{c}':c for c in ('black','orange','red','rainbow','blue','purple','green','brown','white','yellow')},
        'color/grey':'gray','color/light_brown':'lightbrown','color/black/security':'sec',
        'fingerless':'fingerless','chief_engineer':'ce_insuls','latex':'latex',
        'latex/nitrile':'nitrile','latex/coroner':'latex_black','captain':'captain','atmos':'atmos',
    })
    add('eq_boxing',gloves+'/boxing',_CLOTH+'gloves.dmi',{
        '':'boxing','green':'boxinggreen','blue':'boxingblue','yellow':'boxingyellow','golden':'boxinggold',
    })

    shoes='/obj/item/clothing/shoes'
    add('eq_boots',shoes,_CLOTH+'shoes.dmi',{
        'jackboots':'jackboots','jackboots/sec':'jackboots_sec','winterboots':'winterboots',
        'winterboots/ice_boots':'iceboots','winterboots/ice_boots/eva':'iceboots_eva',
        'workboots':'workboots','workboots/mining':'explorer','workboots/black':'workboots_black',
        'magboots':'magboots0','magboots/advance':'advmag0','magboots/syndie':'syndiemag0',
        'pirate':'pirateboots',
    })
    add('eq_shoes',shoes,_CLOTH+'shoes.dmi',{'laceup':'laceups','sneakers/rainbow':'rain_bow'})
    # Map icons are exact matches only. A rewritten GAGS colour has no
    # fingerprint and safely keeps the existing representation.
    add('eq_shoes',shoes,_MAP+'shoes.dmi',{'sneakers':shoes+'/sneakers'})

    head='/obj/item/clothing/head'
    add('eq_hardhat',head+'/utility/hardhat',_CLOTH+'head/utility.dmi',{
        '':'hardhat0_yellow','orange':'hardhat0_orange','red':'hardhat0_red',
        'red/upgraded':'hardhat0_purple','white':'hardhat0_white','dblue':'hardhat0_dblue',
        'welding/atmos':'hardhat0_atmos',
    })
    add('eq_welding',head+'/utility',_CLOTH+'head/utility.dmi',{'welding':'welding'})
    add('eq_helmet',head+'/helmet',_CLOTH+'head/helmet.dmi',{
        '':'helmet','press':'helmet_press','alt':'helmetalt','marine':'marine_command',
        'marine/security':'marine_security','marine/engineer':'marine_engineer',
        'marine/medic':'marine_medic','marine/pmc':'marine','toggleable/riot':'riot',
        'swat':'swatsyndie','swat/nanotrasen':'swat','durathread':'durathread',
        'military':'military',
    })
    add('eq_spacehelmet',head+'/helmet/space',_CLOTH+'head/spacehelm.dmi',{
        '':'spaceold','eva':'space','nasavoid':'void','fragile':'syndicate-helm-orange',
    })
    add('eq_cap',head+'/soft',_CLOTH+'head/hats.dmi',{
        '':'cargosoft', **{c:c+'soft' for c in (
            'red','blue','green','yellow','grey','orange','mime','purple','black','rainbow','sec','veteran','paramedic')},
    })
    add('eq_cap',head+'/hats',_CLOTH+'head/hats.dmi',{
        'caphat':'captain','hos/cap':'hoscap','hopcap':'hopcap',
        'centcom_cap':'centcom_cap',
    })
    add('eq_beanie',head,_CLOTH+'head/beanie.dmi',{'rasta':'beanierasta','waldo':'waldo_hat'})
    add('eq_beanie',head,_MAP+'head/_head.dmi',{'beanie':head+'/beanie','caphat/beret':head+'/caphat/beret',
        'hats/hos/beret':head+'/hats/hos/beret'})
    add('eq_beanie',head,_MAP+'head/beret.dmi',{'beret':head+'/beret','beret/sec':head+'/beret/sec'})

    masks='/obj/item/clothing/mask'
    add('eq_gasmask',masks,_CLOTH+'masks.dmi',{
        'gas':'gas_alt','gas/atmos':'gas_atmos','gas/atmos/captain':'gas_cap',
        'gas/atmos/centcom':'gas_centcom','gas/syndicate':'syndicate',
    })
    add('eq_breath',masks+'/breath',_CLOTH+'masks.dmi',{'':'breath','medical':'medical'})
    add('eq_clothmask',masks,_CLOTH+'masks.dmi',{'surgical':'sterile'})
    glasses='/obj/item/clothing/glasses'
    add('eq_glasses',glasses,_CLOTH+'glasses.dmi',{
        'meson':'meson','meson/night':'nvgmeson','science':'purple','science/night':'scihudnight',
        'night':'night','regular':'glasses_regular','regular/thin':'glasses_thin',
        'regular/jamjar':'glasses_jamjar','regular/hipster':'glasses_hipster',
        'regular/circle':'glasses_circle','sunglasses':'sun','sunglasses/reagent':'sunhudbeer',
        'sunglasses/chemical':'sunhudsci','thermal':'thermal','material':'material',
    })
    return result


_RECORDS = _records()


def items():
    return {path: (icon,state,'',0,0) for path,(icon,state,_) in _RECORDS.items()}


def recipe(path, icon, state):
    record = _RECORDS.get(path)
    return record[2] if record and record[:2] == (icon,state) else None


def variants(style, initial, states):
    """Exact, documented runtime state changes, never a prefix sweep."""
    extra = []
    if style == 'eq_hardhat' and initial.startswith('hardhat0_'):
        extra.append('hardhat1_'+initial[9:])
    if style == 'eq_welding':
        extra.append(initial+'up')
    if style == 'eq_cap' and initial.endswith('soft'):
        extra.append(initial+'_flipped')
    if style == 'eq_boots' and initial in ('magboots0','advmag0','syndiemag0'):
        extra.append(initial[:-1]+'1')
    if style == 'eq_spacehelmet':
        extra.append(initial+'-novisor')
    if style == 'eq_glasses':
        extra += {'nvgmeson':['nvgmeson_off'],'night':['night_off'],'scihudnight':['night_off']}.get(initial,[])
    if style in ('eq_gasmask','eq_breath'):
        extra.append(initial+'_up')
    for state in extra:
        if state in states:
            yield state, False


def _rgba(m, u, v, fallback='body'):
    """Sample real opaque source pixels, not a hard-coded outfit colour."""
    l,t,r,b=m.bounds
    x=min(r-1,l+int((r-l)*u))
    y=min(b-1,t+int((b-t)*v))
    return m.sample(x,y) if m.image.getpixel((x,y))[3]>8 else m.palette[fallback]


def _points(m, rect):
    l,t,r,b=m.bounds
    u0,v0,u1,v1=rect
    left=max(l,int(l+(r-l)*u0)); right=min(r,max(left+1,int(l+(r-l)*u1)))
    top=max(t,int(t+(b-t)*v0)); bottom=min(b,max(top+1,int(t+(b-t)*v1)))
    pixels=m.image.load()
    return [(x,y,pixels[x,y][:3]) for y in range(top,bottom) for x in range(left,right)
            if pixels[x,y][3]>128]


def _material(m,rect=(.10,.12,.90,.92),neutral=False,fallback='body'):
    """Pick a representative body texel, not whatever emblem lies at center.
    The DMI's dominant hue family wins; select its mid-tone, never synthesize a color."""
    points=_points(m,rect)
    groups=defaultdict(list)
    for x,y,rgb in points:
        high=max(rgb);low=min(rgb)
        if high<18:continue
        hue,sat,_=rgb_to_hsv(*(v/255 for v in rgb))
        bucket=0 if high-low<24 or sat<.23 else 1+int(hue*12+.5)%12
        if neutral and bucket!=0:continue
        groups[bucket].append((x,y,rgb))
    if not groups:
        return m.palette[fallback]
    # Repeated near-black outlines are less representative than a filled fabric patch.
    selected=max(groups.values(), key=lambda group:(len(group),sum(max(p[2]) for p in group)))
    selected.sort(key=lambda p:p[2][0]*3+p[2][1]*6+p[2][2])
    x,y,_=selected[int(.60*(len(selected)-1))]
    return m.sample(x,y)


def _signal(m,on):
    # A lamp derives its paint from an actually visible red/green texel.
    points=_points(m,(.15,0,.94,.49))
    scores=[]
    for x,y,(r,g,b) in points:
        score=(g-max(r,b)) if on else (r-max(g,b))
        if score>16:scores.append((score,x,y))
    if not scores:return m.palette['accent']
    _,x,y=max(scores)
    return m.sample(x,y)


def _crop(m, u0,v0,u1,v1):
    l,t,r,b=m.bounds
    return ((l+(r-l)*u0)/m.w,(t+(b-t)*v0)/m.h,
            (l+(r-l)*u1)/m.w,(t+(b-t)*v1)/m.h)


def _ring(m,x,y,rings,mat='body',front=None,top='light',caps=(True,True),front_band=1,opening=None,band_materials=None,side_art=None):
    """Rounded octagonal volume, with separate lid/sole/body materials.
    Front is the central real image crop; every side has physical thickness."""
    angles=[tau*(i+.5)/8 for i in range(8)]
    neutral=tuple((sin(a),cos(a)) for a in angles)
    points=[[(x+u*rx,y+v*ry,z) for u,v in neutral] for z,rx,ry in rings]
    for k,(low,high) in enumerate(zip(points,points[1:])):
        for i,(u,v) in enumerate(neutral):
            j=(i+1)%8
            if opening is not None and k==opening and i in (6,7,0):continue
            use=front if front is not None and i==7 and k==front_band else (band_materials[k] if band_materials else mat)
            if side_art is not None and k==0 and i in (1,5):use=side_art
            m.quad((high[i],high[j],low[j],low[i]),use,.83+.13*v-.06*u)
    for cap,c,is_top in ((points[-1],top,True),(points[0],mat,False)):
        if not caps[int(is_top)]:
            continue
        for i in (1,3,5):
            px=(cap[0],cap[i+2],cap[i+1],cap[i])
            # The geometry is opaque; both broad cap surfaces use the sampled colour.
            m.quad(px if is_top else px[::-1],c,1 if is_top else .6)


def _bag(m,style,state):
    # Upright pack with shaped back, zip/flap pocket and physical straps.
    # The rectangular front crop retains the source artwork/emblems, while the
    # back, seam and top sample genuinely visible source pixels.
    box=m.box
    main=_material(m,neutral=state in ('bag_of_holding','backpack-security','satchel-security'))
    trim=_material(m,(.12,.12,.88,.40),fallback='frame')
    if style=='eq_pack':
        w,d,h=15,10,19
        front=_crop(m,.16,.24,.84,.88)
        _ring(m,0,0,[(.05,w*.38,d*.40),(1.4,w*.5,d*.5),(h-3,w*.50,d*.5),(h,w*.36,d*.34)],
              main,front,trim)
        # Bottom pocket, flap, zipper and two rear shoulder straps.
        box(0,5.1,3.1,12,2.5,6.2,trim,front=_crop(m,.23,.52,.77,.90))
        box(0,4.9,11.6,13.3,1.3,2.4,trim,front=_crop(m,.2,.20,.8,.39))
        for x in (-4.5,4.5):
            box(x,-5.6,4.8,2.6,1.5,11.0,'dark')
            box(x,-5.8,2.7,2.5,2.2,2.0,trim)
        box(0,-.3,h-.1,5.7,2.4,1.0,'dark')
        if state=='bag_of_holding':box(5.8,4.1,3.3,2.8,2.0,11.0,'metal',front=_crop(m,.76,.23,.93,.87))
    elif style in ('eq_satchel','eq_messenger'):
        w,h,d=(16,12,7) if style=='eq_satchel' else (13.5,10,6.5)
        _ring(m,0,0,[(.05,w*.40,d*.4),(1.1,w*.5,d*.5),(h-2,w*.5,d*.5),(h,w*.42,d*.40)],
              main,_crop(m,.12,.24,.88,.90),trim)
        box(0,d*.5,h*.48,w*.92,.85,h*.37,trim,front=_crop(m,.12,.20,.88,.55))
        box(0,d*.5+.55,h*.42,2.0,.7,1.2,_rgba(m,.50,.48,'accent'))
        for x in (-w*.49,w*.49):
            box(x,0,h*.38,1.6,2.5,5.1,'dark')
        box(0,-.35,h,7.5,1.2,1.0,trim)
        if state!='satchel-leather':
            # The shoulder loop is visible in the loose sprite; let it drape
            # behind the bag rather than silently dropping the strap.
            _strap(m,[(-w*.48,0,.4),(-w*.60,-2,.45),(-w*.61,-6,.25),
                      (w*.60,-6,.25),(w*.66,-2,.45),(w*.48,0,.4)],1.2,trim)
    else:
        # Barrel duffel with blunt rounded ends and carry loops.
        w,d,h=19,10.6,10.8
        _ring(m,0,0,[(.05,7.9,4.0),(1.3,w*.5,d*.5),(h-2,w*.5,d*.5),(h,w*.38,d*.34)],
              main,_crop(m,.04,.20,.96,.84),trim)
        for x in (-5.7,5.7):
            box(x,.25,h-.9,1.3,8.8,1.0,'dark')
            box(x,5.2,1.9,1.4,1.2,7.8,trim)
        box(0,0,h,10.5,1.5,.9,trim)


def _strap(m,points,width,mat):
    # Low-poly ribbon following a real item's visible loop/cord. Vertices
    # stay above the support and all segments have nonzero thickness.
    from math import hypot
    half=width/2
    for (x0,y0,z0),(x1,y1,z1) in zip(points,points[1:]):
        d=hypot(x1-x0,y1-y0)
        if d<.01:continue
        nx=-(y1-y0)*half/d;ny=(x1-x0)*half/d
        a=(x0+nx,y0+ny,z0+.2);b=(x1+nx,y1+ny,z1+.2)
        c=(x1-nx,y1-ny,z1+.2);e=(x0-nx,y0-ny,z0+.2)
        m.quad((a,b,c,e),mat)
        for p,q in ((a,b),(c,e)):
            m.quad((p,q,(q[0],q[1],q[2]-.2),(p[0],p[1],p[2]-.2)),mat,.78)


def _case(m):
    main=_rgba(m,.5,.66)
    m.box(0,0,0,16.8,5.0,10.2,main,front=_crop(m,.03,.16,.96,.98))
    m.box(0,0,9.7,17.3,5.2,.80,'frame')
    for x in (-7.45,7.45):
        m.box(x,2.4,6.8,1.25,.70,2.15,'metal')
    for x in (-2.8,2.8):
        m.box(x,0,10.2,1.12,1.6,2.0,'dark')
    m.box(0,0,11.7,6.65,1.55,1.02,_rgba(m,.52,.08,'frame'))


def _belt(m,wide,state):
    # Hollow belt: actual annulus, rather than filling its central hole.
    rx,ry=(8.4,4.8) if wide else (8.2,4.3)
    height=2.2 if wide else 1.55
    n=12
    inner=[(sin(tau*i/n)*(rx-1.2),cos(tau*i/n)*(ry-1.2)) for i in range(n)]
    outer=[(sin(tau*i/n)*rx,cos(tau*i/n)*ry) for i in range(n)]
    mat=_rgba(m,.47,.17,'frame')
    for i in range(n):
        j=(i+1)%n
        a,b=outer[i],outer[j]
        c,d=inner[i],inner[j]
        m.quad(((*a,height),(*b,height),(*b,0),(*a,0)),mat,.87)
        m.quad(((*d,height),(*c,height),(*c,0),(*d,0)),'dark',.7)
        m.quad(((*c,height),(*d,height),(*b,height),(*a,height)),mat)
    # Pouches/loops use the actual front crop; color/emblems remain from DMI.
    if state.startswith('fannypack_'):
        main=_material(m,(.30,.37,.72,.93))
        _ring(m,0,ry*.87,[(.05,4.7,2.7),(.8,5.65,3.2),(3.2,5.20,3.0),(4.1,4.0,2.45)],
              main,_crop(m,.24,.38,.77,.95),main)
        m.box(0,ry*.87+2.53,2.8,7.2,.57,.55,'frame',front=_crop(m,.28,.55,.72,.73))
        return
    xs=(-5.1,0,5.1) if not wide else (-5.8,-2,2,5.8)
    for x in xs:
        w=3.5 if wide else 4.4
        m.box(x,ry-.2,.05,w,3.0,3.7 if wide else 3.10,_rgba(m,.5+x*.025,.59),
              front=_crop(m,.13+(x+6)*.048,.46,.28+(x+6)*.048,.91))
    m.box(0,ry+1.4,1.5,1.18,.7,1.25,'metal')
    if state in ('securitywebbing','militarywebbing','explorer1','explorer2'):
        for x in (-4.4,4.4):
            m.box(x,ry-.4,3.3,1.65,.9,4.35,mat)
            m.box(x,-.60,7.1,1.65,7.2,.85,mat)
            m.box(x,-ry+.35,1.8,1.65,.9,5.8,mat)
        m.box(0,ry-.35,6.4,7.4,.8,1.1,mat,front=_crop(m,.27,.10,.73,.31))


def _flat(m,maxwidth,thickness):
    """A shallow closed outline for soft, laid-down equipment: all source
    alpha detail is preserved in the broad top and bottom. Tri-dimensional
    side surfaces follow the exact visible contour, coarsening no sprite."""
    l,t,r,b=m.bounds
    scale=min(maxwidth/(r-l),maxwidth/(b-t),1)
    cx=(l+r)*.5
    cy=(t+b)*.5
    rect=m.palette['art']
    def p(x,y,z):return ((x-cx)*scale,(y-cy)*scale,z)
    m.quad((p(l,t,thickness),p(r,t,thickness),p(r,b,thickness),p(l,b,thickness)),rect)
    m.quad((p(l,b,0),p(r,b,0),p(r,t,0),p(l,t,0)),(rect[0],rect[3],rect[2],rect[1]),.6)
    pixels=m.image.load()
    opaque={(x,y) for y in range(t,b) for x in range(l,r) if pixels[x,y][3]>8}
    for dx,dy in ((0,-1),(1,0),(0,1),(-1,0)):
        edges={(x,y) for x,y in opaque if (x+dx,y+dy) not in opaque}
        for x,y in sorted(edges):
            sx,sy=abs(dy),abs(dx)
            if (x-sx,y-sy) in edges:continue
            end=1
            while (x+end*sx,y+end*sy) in edges:end+=1
            left=x+(dx>0); top=y+(dy>0)
            right=left+end*sx; bottom=top+end*sy
            points=(p(left,top,thickness),p(right,bottom,thickness),p(right,bottom,0),p(left,top,0))
            m.quad(points if dx>0 or dy<0 else points[::-1],m.sample(x,y),.76)


def _boots(m,tall,state):
    # Shoes are distinct 3D forms, positioned side by side (not a card
    # displaying two overlapping silhouettes). Live texels supply the
    # leather/fabric, sole and boot-shaft materials.
    # Both boots represent the same pair; derive one shared shaft, cuff and
    # sole palette. In the two overlapping sprites, the right shaft is the
    # more complete artwork and supplies the same patch on both boots.
    mat=_material(m,(.52,.20,.96,.77))
    sole=_material(m,(.42,.77,.98,1),fallback='dark')
    cuff=_material(m,(.45,.01,.98,.25))
    shaft=_crop(m,.53,.02,.96,.69)
    toe=_crop(m,.10,.54,.57,.98)
    lamp=state.startswith(('magboots','advmag','syndiemag'))
    fabric=state in ('winterboots','iceboots','iceboots_eva')
    if fabric:mat=_material(m,(.49,.47,.97,.81))
    if state=='rain_bow':mat=_material(m,(.12,.20,.90,.67))
    for sign in (-1,1):
        x=sign*3.9
        y=sign*.75
        _ring(m,x,y+.95,[(0,3.15,4.8),(1.35,3.12,4.8)],sole,None,sole)
        _ring(m,x,y+.95,[(1.35,3.0,4.60),(2.50,3.0,4.52),(3.85,2.55,3.20)],
              mat,toe, _crop(m,.35,.06,.92,.68) if state=='rain_bow' else mat,
              side_art=_crop(m,.51,.06,.99,.72) if state=='rain_bow' else None)
        if tall:
            _ring(m,x,y-1.5,[(2.6,2.70,2.70),(7.95,2.92,2.86),(8.7,2.80,2.72)],
                  mat,shaft,cuff,front_band=0,band_materials=(mat,cuff if fabric or lamp else mat))
            # Native boot cuff and state lights occupy outward surfaces.
            m.box(x,y-1.5,8.35,3.5,3.3,.33,'dark')
            if lamp:
                m.box(x,y+1.32,5.25,3.2,.75,1.10,'frame')
                m.box(x,y+1.75,5.48,2.16,.20,.53,_signal(m,state.endswith('1')))
        else:
            for j in range(3):
                color=_rgba(m,.48,.21+j*.18) if state=='rain_bow' else 'frame'
                m.box(x,y+.82-j*.62,3.45,.82*4.7,.36,.32,color)


def _helmet(m,style,state):
    width,dep,height=(7.0,6.3,13.0) if style=='eq_spacehelmet' else (6.1,5.8,10.0)
    main=_material(m,(.13,.04,.87,.48),neutral=state=='syndicate-helm-orange')
    rim=_material(m,(.12,.68,.88,.95),fallback='frame')
    if style=='eq_hardhat':
        main=_material(m,(.24,.03,.76,.40))
        rim=main # illumination must not recolor the brim
    if state.endswith('_atmos'):
        main=_material(m,(.10,.10,.86,.51))
    if style=='eq_hardhat':
        width,dep,height=6.4,5.6,7.2
        _ring(m,0,0,[(0,6.6,6.2),(.65,6.95,6.45),(1.25,6.7,6.1)],rim,None,rim)
    else:
        _ring(m,0,0,[(0,width*.76,dep*.78),(.8,width*.88,dep*.87),
                      (1.45,width*.86,dep*.85)],rim,None,rim)
    _ring(m,0,0,[(1.1,width*.85,dep*.86),(2.3,width,dep),
                   (height-2,width*.95,dep*.95),(height,width*.49,dep*.55)],
          main,None if style=='eq_spacehelmet' else _crop(m,.13,.26,.87,.80),main,
          opening=1 if state.endswith('-novisor') else None)
    if style=='eq_hardhat':
        m.box(0,dep*.86,2.45,2.7,1.8,2.45,'frame',front=_crop(m,.36,.49,.64,.76))
        if state.endswith('_atmos'):
            m.box(0,dep+.33,.10,7.7,1.36,3.05,'frame',front=_crop(m,.19,.60,.81,.98))
    elif state.endswith('-novisor'):
        # An open visor has a real aperture, not a featureless closed capsule.
        m.box(0,dep*.69,2.0,8.8,1.1,.8,rim)
        m.box(0,dep*.64,height-2.1,8.9,1.5,1.2,'frame',front=_crop(m,.21,.24,.79,.42))
        m.box(0,-dep*.25,2.7,8.2,.65,7.2,'dark')
    elif not state.endswith('-novisor'):
        # Faceplate retains its actual live colour/pattern without implying
        # internal volume or making missing or raised visors visible.
        if style=='eq_spacehelmet':
            # Wrap the live visor texture around three physical panels.
            # Width narrows at the ends, and the visor follows the dome
            # rather than painting a second blue plate onto a flat block.
            coords=[(-.72,.72,.11),(-.31,.99,0),(.31,.99,0),(.72,.72,.11)]
            l,t,r,b=_crop(m,.10,.27,.90,.89)
            for i in range(3):
                x0,y0,k0=coords[i]; x1,y1,k1=coords[i+1]
                p=(width*x0,dep*y0+.30,height*(.72-k0))
                q=(width*x1,dep*y1+.30,height*(.72-k1))
                z=(width*x1,dep*y1+.30,height*(.24+k1))
                w=(width*x0,dep*y0+.30,height*(.24+k0))
                a=(x0+.72)/1.44; c=(x1+.72)/1.44
                m.quad((p,q,z,w),(l+(r-l)*a,t,l+(r-l)*c,b))
            m.box(0,0,1.15,width*1.53,dep*1.56,.55,'frame')
        else:
            m.box(0,dep*.88,height*.31,width*1.12,1.36,height*.27,rim,
                  front=_crop(m,.19,.46,.81,.73))
    if state=='helmet_press':
        m.box(0,dep*.80,height*.72,6.6,.65,1.15,'frame',front=_crop(m,.30,.20,.70,.32))
    elif state.startswith('marine') and state!='marine_security':
        for x in (-2.6,2.6):
            m.box(x,.30,height-.35,1.45,2.2,1.80,'frame',
                  front=_crop(m,.28 if x<0 else .57,.02,.43 if x<0 else .72,.29))
    elif state=='spaceold':
        m.box(5.7,-.3,height-3,.85,1.05,4.4,'metal')
    elif state=='syndicate-helm-orange':
        m.box(0,.1,height-.25,1.65,4.2,.42,_rgba(m,.5,.18,'accent'))
        m.box(0,dep*.79,height*.74,1.55,.65,2.05,_rgba(m,.5,.20,'accent'))


def _welding(m,up):
    # Welding hood and raised frame are two visibly different item poses.
    main=_material(m,(.14,.18,.88,.77),neutral=True,fallback='frame')
    _ring(m,0,0,[(0,4.8,4.3),(.8,5.5,5.0),(7.15,5.3,5.1),(8.4,3.8,3.8)],
          main,_crop(m,.12,.21,.88,.83),main)
    if up:
        m.box(0,1.5,8,8,3.0,2.4,main,front=_crop(m,.15,.08,.85,.29))
        m.box(0,3,8.5,6.4,.75,1.1,'frame',front=_crop(m,.26,.08,.74,.22))
    else:
        m.box(0,4.8,1.8,8.6,1.2,7.6,main,front=_crop(m,.14,.15,.86,.91))
        m.box(0,5.45,5.2,6.8,.55,1.55,'frame',front=_crop(m,.26,.40,.74,.53))


def _cap(m,beanie,state):
    mat=_material(m,(.12,.04,.88,.49))
    if beanie and '/beret' in state:
        # A beret is a shallow tilted fabric crown, with the badge only if
        # the observed source actually has one.
        _ring(m,.4,-.3,[(0,4.4,4.1),(.85,5.35,4.45),(2.4,5.8,4.6),(3.25,4.65,3.8)],
              mat,_crop(m,.14,.18,.87,.90),mat,front_band=0)
        if state.endswith(('/sec','caphat/beret','hos/beret')):
            m.box(3.2,3.9,.65,1.50,.65,1.35,'frame',front=_crop(m,.65,.51,.88,.83))
    elif beanie:
        # Separate knit rows sample the actual DMI stripes around the cap.
        rings=[(0,5.1,4.8),(1.05,5.3,5.0),(2.25,5.30,5.0),
               (3.65,4.9,4.6),(5.15,3.7,3.6),(5.7,2.35,2.3)]
        if state=='waldo_hat':
            rings=[(0,5.1,4.8),(1.05,5.1,4.8),(2.25,4.7,4.4),
                   (3.65,4.1,3.8),(5.15,2.6,2.4),(6.2,1.2,1.2)]
        # A solid coloured hood is never substituted for a striped beanie.
        for i in range(len(rings)-1):
            color=_rgba(m,.50,1-(i+.5)/(len(rings)-1),'body')
            _ring(m,0,0,rings[i:i+2],color,None,color,caps=(i==0,i==len(rings)-2))
        if state=='waldo_hat':
            _ring(m,0,0,[(6.15,.70,.70),(6.75,1.05,1.05),(7.45,.65,.65)],
                  _rgba(m,.50,.01,'accent'),None,_rgba(m,.50,.01,'accent'))
    elif state in ('captain','hoscap','hopcap','centcom_cap'):
        # Officers' caps are low peaked hats, not baseball caps.
        band=_material(m,(.12,.55,.88,.95),fallback='frame')
        _ring(m,0,0,[(0,5.5,4.2),(1.1,5.9,4.5),(2.6,6.05,4.5),(4.05,6.75,4.85)],
              mat,_crop(m,.14,.15,.87,.62),mat,front_band=1)
        _ring(m,0,0,[(.25,5.8,4.4),(1.15,6.0,4.55)],band,None,band,caps=(False,False))
        _ring(m,0,3.7,[(.35,5.6,3.2),(1.12,5.5,3.15)],'dark',None,'dark')
        m.box(0,4.35,1.4,3.15,.75,2.2,'frame',front=_crop(m,.35,.17,.65,.83))
    else:
        # Flattened visor projects forward from a fitted fabric crown.
        start=len(m.faces)
        if state.startswith('rainbowsoft'):
            bands=[(0,5.2,4.5),(1.15,5.6,4.7),(2.45,5.6,4.65),(3.75,5.15,4.35),(5.10,4.0,3.8),(5.7,3.2,3.5)]
            for i in range(len(bands)-1):
                color=_material(m,(.17,.02+(4-i)*.18,.83,.21+(4-i)*.18))
                _ring(m,0,0,bands[i:i+2],color,None,color,caps=(i==0,i==len(bands)-2))
        else:
            _ring(m,0,0,[(0,5.2,4.5),(.65,5.6,4.7),(3.0,5.45,4.55),(5.7,3.2,3.5)],
                  mat,_crop(m,.16,.15,.85,.82),mat)
        _ring(m,0,3.6,[(.55,5.7,3.8),(1.20,5.7,3.8),(1.45,5.45,3.65)],
              _material(m,(.10,.75,.89,.98),fallback='frame'),None,_material(m,(.10,.75,.89,.98),fallback='frame'))
        if state.endswith('_flipped'):
            m.rotate_parts(start,0,0,-1,0)


def _mask(m,style,state):
    # Respirator/canister, or soft medical mask. Original transparent straps
    # and eye outlines are kept as artwork on the shaped body/face.
    if style=='eq_clothmask':
        _flat(m,14,.78)
        return
    # A mask lies face-up: its actual thin silhouette includes straps, and
    # only the mouthpiece/eye frames have substantial height. No blank
    # spherical helmet body is invented behind it.
    _flat(m,15,.62)
    mat=_material(m,(.25,.10,.78,.76))
    if style=='eq_breath':
        _ring(m,0,-.65,[(.62,2.05,1.8),(1.25,2.20,2.0),(2.2,1.60,1.50)],
              mat,None,_crop(m,.33,.15,.67,.61))
        m.drum(0,1.25,.62,.92,1.2,'frame',8)
    else:
        # Use the source visor/ocular pixels on two compact lens housings,
        # with a separate filter canister between and below them.
        for sign in (-1,1):
            x=sign*2.42
            uv=_crop(m,.16 if sign<0 else .52,.19,.48 if sign<0 else .84,.56)
            _ring(m,x,-1.1,[(.62,1.65,1.62),(1.25,1.80,1.72),(2.35,1.64,1.58)],
                  'frame',None,uv)
        _ring(m,0,1.65,[(.62,2.05,2.1),(1.25,2.12,2.18),(3.0,1.65,1.65)],
              mat,None,_crop(m,.37,.61,.66,.94))


def build(mesh,style,state,direction):
    if style in ('eq_pack','eq_satchel','eq_messenger','eq_duffel'):
        _bag(mesh,style,state)
    elif style=='eq_case':
        _case(mesh)
    elif style in ('eq_belt','eq_webbing'):
        _belt(mesh,style=='eq_webbing',state)
    elif style=='eq_gloves':
        _flat(mesh,19,.96)
    elif style=='eq_boxing':
        color=_material(mesh,(.10,.32,.91,.96))
        for sign in (-1,1):
            x=sign*3.7
            y=sign*1.05
            _ring(mesh,x,y,[(0,2.45,2.59),(.8,3.05,3.15),(3.55,3.15,3.25),(4.75,2.38,2.42)],
                  color,_crop(mesh,.12 if sign<0 else .51,.45,.49 if sign<0 else .91,.91),color)
            _ring(mesh,x,y-3.0,[(.05,1.90,1.55),(3.05,1.9,1.5)],
                  color,_crop(mesh,.22 if sign<0 else .59,.28,.46 if sign<0 else .82,.62),'frame',front_band=0)
            # A boxing mitt has a separate thumb, not a ball.
            _ring(mesh,x-sign*2.35,y+.2,[(.2,1.35,1.23),(3.25,1.01,.95)],
                  color,None,color)
        cord=_material(mesh,(.26,0,.80,.28),neutral=True,fallback='light')
        _strap(mesh,[(-3.7,-4.27,2.05),(-4.30,-6.2,.45),(-1.0,-7.1,.25),
                     (2.4,-7.05,.25),(4.35,-5.8,.5),(3.7,-2.95,2.05)],.62,cord)
    elif style in ('eq_boots','eq_shoes'):
        _boots(mesh,style=='eq_boots',state)
    elif style in ('eq_hardhat','eq_helmet','eq_spacehelmet'):
        _helmet(mesh,style,state)
    elif style=='eq_welding':
        _welding(mesh,state.endswith('up'))
    elif style in ('eq_cap','eq_beanie'):
        _cap(mesh,style=='eq_beanie',state)
    elif style=='eq_glasses':
        _flat(mesh,15,1.02)
    elif style in ('eq_gasmask','eq_breath','eq_clothmask'):
        _mask(mesh,style,state)
    else:
        raise ValueError('Unknown portable equipment style: '+style)
    return 0 # Loose objects must never become support surfaces.
