# SPDX-License-Identifier: AGPL-3.0-only
"""Exact stock power-cell art rendered as small game-world props.

The cells live in the charger's DMI, but are ordinary /obj/item types, not
machines. Use the actual source-facing UV and sampled coloured terminals.
Charge/status overlays remain composited native layers, never model owners.
No electrical simulation, inventory access, or inferred contents.
"""
import math

ICON = 'icons/obj/machines/cell_charger.dmi'
_PREFIX = '/obj/item/stock_parts/power_store/'
STATES = {
    _PREFIX+'cell':'cell',
    _PREFIX+'cell/high':'hcell',
    _PREFIX+'cell/super':'scell',
    _PREFIX+'cell/hyper':'hpcell',
    _PREFIX+'cell/infinite':'icell',
    _PREFIX+'cell/bluespace':'bscell',
    _PREFIX+'cell/crystal_cell':'crystal_cell',
    _PREFIX+'cell/crap':'aa_cell',
    _PREFIX+'cell/upgraded':'9v_cell',
    _PREFIX+'battery':'cellbig',
    _PREFIX+'battery/high':'hcellbig',
    _PREFIX+'battery/super':'scellbig',
    _PREFIX+'battery/hyper':'hpcellbig',
    _PREFIX+'battery/infinite':'icellbig',
    _PREFIX+'battery/bluespace':'bscellbig',
}
BODIES = frozenset(STATES.values())
CHARGE_LAYERS = frozenset(('cell-standard-o1','cell-standard-o2',
                           'cellbig-standard-o1','cellbig-standard-o2',
                           'grown_wires'))
# These exact loose/overlay states must not inherit kind18 merely because
# their file lives under /obj/machines/. Keep actual charger art unchanged.
LEGACY_EXCLUDED = BODIES | CHARGE_LAYERS
STYLES = frozenset(('power_cell','power_megacell','power_aa','power_9v','power_crystal'))

def items():
    return {p:(ICON,state,'',0,0) for p,state in STATES.items()}

def recipe(path,icon,state):
    if icon!=ICON or STATES.get(path)!=state:return None
    if state=='aa_cell':return 'power_aa'
    if state=='9v_cell':return 'power_9v'
    if state=='crystal_cell':return 'power_crystal'
    return 'power_megacell' if state.endswith('big') else 'power_cell'

def variants(style,initial,states):
    # Charge indicators are separate overlay layers on the exact native canvas.
    return ()

def _visible(m,x,y):
    return m.image.getpixel((x,y))[3]>8

def _sample_near(m,x,y):
    l,t,r,b=m.image.getchannel('A').getbbox()
    p=min(((u,v) for v in range(t,b) for u in range(l,r) if _visible(m,u,v)),
          key=lambda p:((p[0]-x)**2+(p[1]-y)**2,p))
    return m.sample(*p)

def _terminal(m,red):
    # Sample a real coloured terminal, not an invented paint or electrical
    # connection. The source has a compact red and blue/purple accent.
    l,t,r,b=m.image.getchannel('A').getbbox()
    choices=[]
    for y in range(t,t+max(1,(b-t)//2)):
        for x in range(l,r):
            rr,gg,bb,a=m.image.getpixel((x,y))
            if a<=8:continue
            score=(rr-max(gg,bb) if red else bb-max(rr,gg))
            # The actual bright colour is distinct from casing stripes.
            if score>=80:choices.append((score,(rr if red else bb),-y,-x,x,y))
    if not choices:
        return None
    *_,x,y=max(choices)
    return x,y,m.sample(x,y)

def _pack(m,big):
    l,t,r,b=m.image.getchannel('A').getbbox()
    # A native 12px small cell is roughly 6.6 world units wide, not a
    # tile-width box. Keep larger megacell physically distinct without
    # oversizing beyond ordinary loose item scale.
    w=(r-l)*.55
    d=(b-t)*.37
    h=(b-t)*(.38 if big else .40)
    seam=h*.18
    # The pinned authored images have the light upper casing and dark
    # patterned lower front. UVs use the actual opaque rows; sides are
    # material sampled from the right visible face, not a repeated label.
    split=b-(6 if big else 6)
    front=m.region((l,split,r,b),m.palette['body'])
    top=m.region((l+1,t+2,r-1,split),m.palette['light'])
    side=_sample_near(m,r-2,split)
    bottom=_sample_near(m,l+2,b-1)
    m.box(0,0,0,w*.98,d*.98,seam,bottom)
    # Source front is one coherent label rather than one texture per side.
    m.box(0,0,seam,w,d,h-seam,side,front=front,top=top)
    for red in (False,True):
        terminal=_terminal(m,red)
        if terminal:
            x,y,uv=terminal
            px=max(-w*.36,min(w*.36,((x+.5-l)/(r-l)-.5)*w))
            py=max(-d*.31,min(d*.31,((y+.5-t)/max(1,split-t)-.5)*d))
            m.box(px,py,h-.015,w*.085,d*.15,max(.24,h*.13),uv)
    return 0

def _small(m,style):
    l,t,r,b=m.image.getchannel('A').getbbox()
    w=(r-l)*.55;h=(b-t)*.49
    cap=m.sample(l+2,t+1)
    casing=_sample_near(m,l+2,b-3)
    if style=='power_aa':
        # A shallow little cylindrical source prop. Model lies along the
        # horizontal tile, rather than becoming an upright machinery tower.
        radius=w*.46
        m.disk(0,-h*.50,radius,radius,h*.58,casing,8)
        band=_sample_near(m,l+1,t+4)  # authored copper/gold ring
        m.disk(0,h*.08,radius,radius,h*.34,band,8)
        m.disk(0,h*.42,radius,radius*.68,h*.08,cap,8)
    else:
        d=w*.57
        body=h*.72
        front=m.region((l,t+6,r,b-1),m.palette['dark'])
        m.box(0,0,0,w,d,body,casing,front=front)
        m.box(0,0,body,w,d,h*.23,cap,front=m.region((l,t+4,r,t+6),cap))
        # Actual metal pixels in the two authored cap locations.
        for x in (.25,.72):
            uv=_sample_near(m,l+(r-l)*x,t+1)
            m.box(w*(x-.5),0,h*.95,w*.17,d*.31,h*.12,uv)
    return 0

def _crystal(m):
    l,t,r,b=m.image.getchannel('A').getbbox()
    radius=(r-l)*.55*.46
    height=(b-t)*.52
    # Low-poly tapered silhouette retaining real sampled magenta shades.
    # Avoid intersecting caps and keep the bottom grounded.
    rings=[]
    for z,f in [(0,.38),(height*.24,.75),(height*.60,1),(height,.06)]:
        rings.append([(radius*f*math.sin(i*math.tau/8),radius*f*math.cos(i*math.tau/8),z)
                      for i in range(8)])
    for i,(lo,hi) in enumerate(zip(rings,rings[1:])):
        for j in range(8):
            k=(j+1)%8
            c=_sample_near(m,l+(r-l)*(.25 if j in (0,1,2,3) else .72),t+(b-t)*(.22+.26*i))
            m.quad((hi[j],hi[k],lo[k],lo[j]),c,.9-.08*(j%3))
    for ring,reverse in ((rings[0],True),(rings[-1],False)):
        for j in range(1,7,2):
            q=(ring[0],ring[j+2],ring[j+1],ring[j])
            m.quad(q[::-1] if reverse else q,'body')
    return 0

def build(mesh,style,state,direction):
    if style in ('power_cell','power_megacell'):return _pack(mesh,style=='power_megacell')
    if style in ('power_aa','power_9v'):return _small(mesh,style)
    if style=='power_crystal':return _crystal(mesh)
    raise ValueError(f'Unknown cell style {style}')
