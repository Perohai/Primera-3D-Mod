# SPDX-License-Identifier: AGPL-3.0-only
"""World item meshes for common refreshments, tableware and cooked food.

Every registration is a specific type/state in pinned Primera 756b2da.
No cooking/inventory semantics, worn icons, liquid overlay or HUD model.
"""
from math import sin, cos, tau, pi
from collections import Counter

ROWS = {}


def register(base, sheet, style, named):
    for child, state in named:
        path = base + ('/' + child if child else '')
        ROWS[path] = ('icons/obj/' + sheet, state, style)


CUP = '/obj/item/reagent_containers/cup'
register(CUP + '/soda_cans', 'drinks/soda.dmi', 'food_can', (
    ('cola','cola'), ('tonic','tonic'), ('sodawater','sodawater'), ('lemon_lime','lemon-lime'),
    ('sol_dry','sol_dry'), ('space_up','space-up'), ('starkist','starkist'),
    ('space_mountain_wind','space_mountain_wind'), ('dr_gibb','dr_gibb'),
    ('pwr_game','purple_can'), ('grey_bull','energy_drink'), ('beer','space_beer'),
    ('melon_soda','melon_soda'), ('thirteenloko','thirteen_loko'), ('monkey_energy','monkey_energy'),
    ('volt_energy','volt_energy'), ('shamblers','shamblers'), ('wellcheers','wellcheers')))
register(CUP + '/glass', 'drinks/coffee.dmi', 'food_paper_cup', (
    ('coffee','coffee'), ('coffee/no_lid','coffee_empty')))
register(CUP + '/glass', 'drinks/coffee.dmi', 'food_mug', (
    ('mug','tea_empty'), ('mug/tea','tea'), ('mug/nanotrasen','mug_nt_empty'),
    ('coffee_cup','coffee_cup_e')))
register(CUP + '/glass', 'drinks/bottles.dmi', 'food_bottle', (
    ('waterbottle','smallbottle'), ('waterbottle/large','largebottle'),
    ('bottle','glassbottle'), ('bottle/small','glassbottlesmall'),
    ('bottle/beer','beer'), ('bottle/beer/light','litebeer')))
register(CUP + '/glass', 'drinks/bottles.dmi', 'food_flask', (
    ('flask','flask'),))
register(CUP + '/glass', 'drinks/bottles.dmi', 'food_shaker', (
    ('shaker','shaker'),))
register(CUP + '/glass', 'drinks/drinks.dmi', 'food_glass', (
    ('drinkingglass','glass_empty'), ('ice','icecup')))
register(CUP + '/glass', 'drinks/drinks.dmi', 'food_paper_cup', (
    ('sillycup','water_cup_e'),))
register(CUP + '/glass', 'drinks/boxes.dmi', 'food_carton', (
    ('bottle/juice/smallcarton','juicebox'),))
register('/obj/item/plate', 'service/kitchen.dmi', 'food_plate',
         (('','plate'), ('large','plate_large'), ('small','plate_small'), ('iron','plate_metal')))
register('/obj/item/food/burger', 'food/burgerbread.dmi', 'food_burger',
         (('plain','hburger'), ('appendix','appendixburger'), ('fish','fishburger'),
          ('tofu','tofuburger'), ('roburger','roburger')))
register('/obj/item/food/bread', 'food/burgerbread.dmi', 'food_loaf',
         (('plain','bread'), ('meat','meatbread'), ('banana','bananabread'), ('tofu','tofubread')))
register('/obj/item/food/breadslice', 'food/burgerbread.dmi', 'food_slice',
         (('plain','breadslice'), ('moldy','moldybreadslice'), ('meat','meatbreadslice'),
          ('banana','bananabreadslice'), ('tofu','tofubreadslice')))
register('/obj/item/food/baguette', 'food/burgerbread.dmi', 'food_baguette',
         (('','baguette'),))
register('/obj/item/food/donut', 'food/donuts.dmi', 'food_donut',
         (('plain','donut'), ('chaos','donut_chaos'), ('meat','donut_meat'), ('berry','donut_pink'),
          ('trumpet','donut_purple'), ('apple','donut_green'), ('caramel','donut_beige'),
          ('choco','donut_choc'), ('blumpkin','donut_blue'), ('bungo','donut_yellow'),
          ('matcha','donut_olive'), ('laugh','donut_laugh')))
register('/obj/item/food/pizza', 'food/pizza.dmi', 'food_pizza',
         (('margherita','pizzamargherita'), ('meat','meatpizza'),
          ('mushroom','mushroompizza'), ('vegetable','vegetablepizza')))
register('/obj/item/food/pizzaslice', 'food/pizza.dmi', 'food_pizza_slice',
         (('margherita','pizzamargheritaslice'), ('meat','meatpizzaslice'),
          ('mushroom','mushroompizzaslice'), ('vegetable','vegetablepizzaslice')))
register('/obj/item/pizzabox', 'food/containers.dmi', 'food_pizza_box', (('','pizzabox'),))

STYLES = frozenset(row[2] for row in ROWS.values())


def items():
    return {path: [icon, state, '', 0, 0] for path, (icon, state, _) in ROWS.items()}


def recipe(path, icon, state):
    row = ROWS.get(path)
    return row[2] if row and row[:2] == (icon, state) else None


def variants(style, initial, states):
    # Literal, in-game update_icon_state variants only; no liquid overlay,
    # cooked/raw substitutions, slices, broken glass or open pizza-box art.
    for state in {
        ('food_paper_cup','coffee'): ('coffee_empty','coffee_full'),
        ('food_paper_cup','coffee_empty'): ('coffee_full',),
        ('food_paper_cup','water_cup_e'): ('water_cup',),
        ('food_mug','tea_empty'): ('tea',),
        ('food_mug','mug_nt_empty'): ('mug_nt',),
        ('food_mug','coffee_cup_e'): ('coffee_cup',),
    }.get((style, initial), ()):
        if state in states:
            yield state, False


def band_uv(m, a=.18, b=.8):
    l,t,r,bottom = m.bounds
    x0 = l + max(1, (r-l)//5)
    x1 = r - max(1, (r-l)//5)
    return m.region((x0, t+int((bottom-t)*a), x1, t+int((bottom-t)*b)), 'body')


def sample_at(m, x, y, predicate=None):
    """Pick a real opaque texel near the specified point in visible art."""
    l,t,r,b = m.bounds
    px,py = l+x*(r-l-1), t+y*(b-t-1)
    candidates = [(i,j) for j in range(t,b) for i in range(l,r)
                  if m.image.getpixel((i,j))[3] >= 170 and
                  (predicate is None or predicate(m.image.getpixel((i,j))))]
    if not candidates:
        return 'body'
    i,j = min(candidates, key=lambda ij: (ij[0]-px)**2+(ij[1]-py)**2)
    return m.sample(i,j)


def label_rect(m, y0=.2, y1=.88):
    """Find the widest fully visible central rectangle, respecting alpha."""
    l,t,r,b = m.bounds
    lo,hi = t+round((b-t)*y0), t+round((b-t)*y1)
    if hi <= lo:
        return None
    x0,x1 = l,r
    # Narrow only the edges of the selected label band.
    for y in range(lo,hi):
        opaque = [x for x in range(l,r) if m.image.getpixel((x,y))[3]>8]
        if not opaque:
            return None
        x0,x1 = max(x0,min(opaque)), min(x1,max(opaque)+1)
    if x1<=x0 or m.image.crop((x0,lo,x1,hi)).getchannel('A').getextrema()[0]<=8:
        return None
    return x0/m.w,lo/m.h,x1/m.w,hi/m.h


def dominant_label_color(m, y0=.3, y1=.88):
    l,t,r,b=m.bounds
    points=[(x,y) for y in range(t+round((b-t)*y0),t+round((b-t)*y1))
            for x in range(l,r) if m.image.getpixel((x,y))[3]>=170]
    if not points:
        return 'body'
    pixels=m.image.load()
    chromatic=[p for p in points if max(pixels[p][:3])-min(pixels[p][:3])>55]
    candidates=chromatic if len(chromatic)>len(points)*.35 else points
    colors=Counter(pixels[p] for p in candidates)
    chosen=colors.most_common(1)[0][0]
    return m.sample(*next(p for p in candidates if pixels[p]==chosen))


def labelled_side(m, radius, z, height, rect, back='body', sides=12, taper=1.):
    # One continuous front label, not a copy on every polygon (the latter
    # turned soda-can lettering and cup logos into a vertical barcode).
    # The unseen rear is a sampled body colour, not fabricated new artwork.
    for i in range(sides):
        a,b = -pi/2+i*tau/sides, -pi/2+(i+1)*tau/sides
        mat = back
        if rect is not None and i<sides//2:
            u,v,x,y = rect
            a0,a1 = i/(sides//2),(i+1)/(sides//2)
            mat = (u+(x-u)*a0,v,u+(x-u)*a1,y)
        m.quad(((radius*taper*sin(a),radius*taper*cos(a),z+height),
                (radius*taper*sin(b),radius*taper*cos(b),z+height),
                (radius*sin(b),radius*cos(b),z),(radius*sin(a),radius*cos(a),z)),
               mat,.82+.13*cos(a))


def flat_food(m, width, depth, height, edge='body'):
    """Extrude the *observed* top alpha silhouette rather than a solid box.

    Separate side faces trace the four-neighbour edge of visible source pixels,
    top UVs use the original full frame crop. This preserves the actual slice
    shape, including pointed pizza slices and curved bread crusts.
    """
    l,t,r,b = m.bounds
    w,h = r-l,b-t
    solid = {(x,y) for y in range(t,b) for x in range(l,r)
             if m.image.getpixel((x,y))[3]>8}
    # Isolated crumbs/mould speckles in sprite art remain visible on the
    # textured top but do not get extruded into detached vertical pillars.
    remaining=set(solid)
    islands=[]
    while remaining:
        first=remaining.pop()
        stack=[first]
        component={first}
        while stack:
            x,y=stack.pop()
            for neighbour in ((x-1,y),(x+1,y),(x,y-1),(x,y+1)):
                if neighbour in remaining:
                    remaining.remove(neighbour)
                    stack.append(neighbour)
                    component.add(neighbour)
        islands.append(component)
    solid=max(islands, key=len)
    def pos(x,y,z):
        return (width*((x-l)/w-.5),depth*((y-t)/h-.5),z)
    m.quad((pos(l,t,height),pos(r,t,height),pos(r,b,height),pos(l,b,height)),'art')
    for x,y in sorted(solid):
        mat=m.sample(x,y) if m.image.getpixel((x,y))[3]>100 else edge
        for dx,dy,first,last in ( (0,-1,(x,y),(x+1,y)), (1,0,(x+1,y),(x+1,y+1)),
                                  (0,1,(x+1,y+1),(x,y+1)), (-1,0,(x,y+1),(x,y)) ):
            if (x+dx,y+dy) not in solid:
                m.quad((pos(*first,height),pos(*last,height),pos(*last,0),pos(*first,0)),mat,.82)
    # Bottom fill as row runs, bounded by source pixels, keeps an enclosed
    # low-poly shape even when viewed from below on a raised table.
    for y in range(t,b):
        start=None
        for x in range(l,r+1):
            if (x,y) in solid and start is None:
                start=x
            if (x,y) not in solid and start is not None:
                m.quad((pos(start,y,0),pos(start,y+1,0),pos(x,y+1,0),pos(x,y,0)),edge,.65)
                start=None


def loaf(m,length,width,state):
    crust=sample_at(m,.78,.48)
    top=sample_at(m,.66,.18,lambda c:c[0]>c[2]*1.2)
    crumb=sample_at(m,.24,.55)
    # Rounded cross section with separate cut end, brown crust on top.
    # +Y is the front: show the source's visible cut cross section there.
    profile=[(-width/2,0),(width/2,0),(width/2,4.4),(width*.36,6.8),
             (0,7.5),(-width*.36,6.8),(-width/2,4.4)]
    for i,(x,z) in enumerate(profile):
        u,v=profile[(i+1)%len(profile)]
        m.quad(((x,-length/2,z),(x,length/2,z),(u,length/2,v),(u,-length/2,v)),
               top if z+v>=8 else crust,.86)
    # Two rectangular lower/upper face pieces map the actual cut-end art.
    l,t,r,b=m.bounds
    front=m.region((l+1,t+1,l+max(2,(r-l)//2),b-1),crumb)
    m.quad(((-width/2,length/2,4.4),(width/2,length/2,4.4),
            (width/2,length/2,0),(-width/2,length/2,0)),front)
    m.quad(((-width*.36,length/2,6.8),(width*.36,length/2,6.8),
            (width/2,length/2,4.4),(-width/2,length/2,4.4)),crumb)
    m.quad(((-width*.1,length/2,7.49),(width*.1,length/2,7.49),
            (width*.36,length/2,6.8),(-width*.36,length/2,6.8)),top)
    # The source's cut-end crumb/spiral is at the left of the side-view art.
    # Attach it to the rounded front backing without requiring a completely
    # opaque rectangular crop.
    u,v=l/m.w,t/m.h
    x,y=(l+max(2,round((r-l)*.55)))/m.w,b/m.h
    m.quad(((-width/2,length/2+.04,7.25),(width/2,length/2+.04,7.25),
            (width/2,length/2+.04,0),(-width/2,length/2+.04,0)),(u,v,x,y))
    for z0,z1,half0,half1 in ((0,4.4,width/2,width/2),(4.4,6.8,width/2,width*.36),
                             (6.8,7.49,width*.36,width*.1)):
        m.quad(((-half0,-length/2,z0),(half0,-length/2,z0),
                (half1,-length/2,z1),(-half1,-length/2,z1)),crust)


def baguette(m,length,width):
    # Four rounded sections taper to closed ends, with three scored bands
    # sampled from the bright slashes actually present in the bread art.
    positions=(-length/2,-length*.36,length*.36,length/2)
    radii=(width*.18,width*.5,width*.5,width*.18)
    crust=sample_at(m,.60,.56)
    bright=sample_at(m,.52,.42,lambda c:c[0]>175 and c[1]>125)
    for index,(x0,x1) in enumerate(zip(positions,positions[1:])):
        r0,r1=radii[index:index+2]
        for k in range(8):
            a,b=k*tau/8,(k+1)*tau/8
            def v(x,r,angle):
                return x,r*cos(angle),(r*sin(angle)+width*.5)*.75
            m.quad((v(x0,r0,a),v(x1,r1,a),v(x1,r1,b),v(x0,r0,b)),crust,.80+.17*sin(a))
    for x,radius,side in ((positions[0],radii[0],-1),(positions[-1],radii[-1],1)):
        m.box(x,0,(width-radius*2)*.375,.12,radius*2,radius*1.5,'frame')
    z=width*.75
    for x in (-length*.22,0.,length*.22):
        m.quad(((x-.65,-width*.22,z+.03),(x+.25,-width*.22,z+.03),
                (x+.9,width*.16,z+.03),(x,width*.16,z+.03)),bright)


def ring(m, outer, inner, z, height, mat='body', sides=10, px=0, py=0, rect=None,
         inner_mat='dark', top_mat='light'):
    """A cup wall/plate lip/donut ring with actual top opening."""
    for i in range(sides):
        a,b = -pi/2+i*tau/sides, -pi/2+(i+1)*tau/sides
        def pt(radius, angle, h):
            return (px+radius*sin(angle), py+radius*cos(angle), h)
        side_mat=mat
        if rect is not None and i<sides//2:
            u,v,x,y=rect
            side_mat=(u+(x-u)*i/(sides//2),v,u+(x-u)*(i+1)/(sides//2),y)
        m.quad((pt(outer,a,z+height), pt(outer,b,z+height),
                pt(outer,b,z), pt(outer,a,z)), side_mat, .78+.15*cos(a))
        m.quad((pt(inner,b,z+height), pt(inner,a,z+height),
                pt(inner,a,z), pt(inner,b,z)), inner_mat)
        m.quad((pt(outer,a,z+height), pt(inner,a,z+height),
                pt(inner,b,z+height), pt(outer,b,z+height)), top_mat)
        m.quad((pt(outer,b,z), pt(inner,b,z), pt(inner,a,z), pt(outer,a,z)), 'frame')


def build(m, style, state, direction=0):
    l,t,r,b = m.bounds
    w,h = r-l,b-t
    # Height and footprint derive from the visible art, within a small
    # 32-pixel tile. The renderer may fit a prop to an existing item slot.
    radius, height = min(5.5, max(1.8,w*.48)), min(19., max(3.,h*.92))
    label = band_uv(m)
    if style == 'food_can':
        cap=sample_at(m,.5,.10,lambda c:max(c[:3])-min(c[:3])<35)
        body=dominant_label_color(m)
        m.drum(0,0,0,radius,.7,cap,12)
        labelled_side(m,radius,.7,height-1.4,label_rect(m,.20,.90),body)
        m.drum(0,0,height-.7,radius,.7,cap,12,.92)
        m.box(.8,0,height,1.7,2,.35,cap)
    elif style == 'food_bottle':
        cap=sample_at(m,.5,.06)
        body=sample_at(m,.30,.37)
        m.drum(0,0,0,radius,.35,body,12)
        labelled_side(m,radius,.35,height*.57-.35,label_rect(m,.46,.90),body)
        m.drum(0,0,height*.57,radius,height*.17,body,12,.56)
        m.drum(0,0,height*.74,radius*.56,height*.16,body,12)
        m.drum(0,0,height*.9,radius*.64,height*.1,cap,12)
        if state in ('smallbottle','largebottle'):
            rib=sample_at(m,.5,.62)
            for f in (.18,.32,.46):
                labelled_side(m,radius+.06,height*f,.38,None,rib)
    elif style == 'food_flask':
        m.box(0,0,0,min(w,12),min(w*.55,6),height*.83,'body',front=label)
        m.drum(0,0,height*.83,1.9,height*.17,'metal',8)
    elif style == 'food_shaker':
        m.drum(0,0,0,radius,.35,'metal',10)
        labelled_side(m,radius,.35,height*.72-.35,label_rect(m,.35,.9),'metal',taper=1.06)
        m.drum(0,0,height*.72,radius*1.06,height*.18,'metal',10,.67)
        m.drum(0,0,height*.9,radius*.71,height*.1,'edge',10)
    elif style in ('food_mug','food_glass','food_paper_cup'):
        if style == 'food_mug':
            radius = max(2., radius*.82)
            height = min(11.,max(4.,height))
        body=dominant_label_color(m,.43,.92)
        rim=sample_at(m,.5,.08)
        inner=max(1.,radius-.55)
        m.drum(0,0,0,radius,.7,body,12)
        ring(m,radius,inner,.7,height-.7,body,12,rect=label_rect(m,.43,.95),
             inner_mat=sample_at(m,.50,.20),top_mat=rim)
        filled=state in ('tea','mug_nt','coffee_cup','coffee_full','water_cup','icecup')
        if filled:
            fill=sample_at(m,.50,.20)
            m.drum(0,0,height*.94,inner,.18,fill,12)
        if style == 'food_mug':
            m.box(radius+1.1,0,height*.72,2.3,1.35,1.0,'body')
            m.box(radius+2.2,0,height*.27,1.1,1.35,height*.48,'body')
            m.box(radius+1.1,0,height*.25,2.3,1.35,1.,'body')
        elif style == 'food_paper_cup' and state == 'coffee':
            m.drum(0,0,height,radius+.2,.85, rim,12)
    elif style == 'food_carton':
        rect=label_rect(m,.28,.93) or label
        m.box(0,0,0,min(w,10),min(w*.75,7),height*.78,'body',front=rect)
        m.box(0,0,height*.78,min(w,10),min(w*.65,6),height*.12,'light')
        m.box(0,0,height*.9,2.7,min(w*.65,6),height*.1,'frame')
        straw=sample_at(m,.22,.09,lambda c:min(c[:3])>170)
        m.box(-2.,0,height,0.8,0.8,3.3,straw)
        m.box(-2.9,0,height+3.0,2.3,.8,.8,straw)
    elif style == 'food_plate':
        radius=min(12.,max(4.,w*.48))
        m.drum(0,0,0,radius*.8,.75,'body',12)
        ring(m,radius,radius*.78,.75,.6,'light',12)
    elif style == 'food_burger':
        radius=min(8.,max(4.,w*.47))
        bun=sample_at(m,.48,.26)
        bottom=bun
        filling=sample_at(m,.48,.66)
        green=sample_at(m,.48,.72,lambda c:c[1]>c[0]*1.3 and c[1]>c[2]*1.3)
        if green!='body':
            filling=green
        m.drum(0,0,0,radius,2.2,bottom,12,1.04)
        m.drum(0,0,2.2,radius*1.04,1.6,'dark',12)
        m.drum(0,0,3.8,radius*1.07,.6,filling,12)
        m.drum(0,0,4.4,radius,2.7,bun,12,.75)
        m.drum(0,0,7.1,radius*.75,.8,sample_at(m,.48,.13),12,.6)
        if state=='roburger':
            light=sample_at(m,.55,.06,lambda c:c[0]>100 and c[0]>c[1]*1.5 and c[0]>c[2]*1.5)
            if light!='body':
                m.box(1.1,0,7.9,.4,.4,1.7,'metal')
                m.box(1.1,0,9.6,.8,.8,.55,light)
    elif style == 'food_loaf':
        loaf(m,min(19.,w),min(11.,w*.6),state)
    elif style == 'food_slice':
        flat_food(m,min(13.,w),min(11.,max(4.,h)),1.7,sample_at(m,.06,.5))
    elif style == 'food_baguette':
        baguette(m,min(24.,w+6),min(6.,w*.45))
    elif style == 'food_donut':
        radius=min(7.5,max(3.,w*.45))
        dough=sample_at(m,.5,.86)
        glaze=sample_at(m,.5,.18)
        ring(m,radius,radius*.35,0,1.9,dough,12,inner_mat=dough,top_mat=dough)
        ring(m,radius*.96,radius*.35,1.9,1.3,glaze,12,inner_mat=dough,top_mat=glaze)
    elif style == 'food_pizza':
        size=min(26.,max(10.,w*.96))
        flat_food(m,size,size,1.55,sample_at(m,.12,.5))
    elif style == 'food_pizza_slice':
        flat_food(m,min(14.,w*.85),min(13.,max(6.,h*1.15)),1.35,sample_at(m,.2,.3))
    elif style == 'food_pizza_box':
        width=min(28.,max(15.,w))
        m.box(0,0,0,width,width*.85,2.4,'body',front=label,top='art')
    else:
        raise ValueError(style)
    return 0
