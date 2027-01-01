# SPDX-License-Identifier: AGPL-3.0-only
"""Source-bound wall extinguisher cabinets (not loose extinguisher items).
The visible cabinet state already encodes its contents; geometry never reads
inventory. An optional thin wing samples only the actually supplied open-door
pixels outside the base art, transparent for closed/empty loose source art.
"""
SOURCE='modular_bandastation/aesthetics/extinguisher_cabinet/icons/extinguisher_cabinet.dmi'
BASE='extinguisher'
CONTENTS={'extinguisher_default':(12,11,21,26),
          'extinguisher_advanced':(12,11,21,26),
          'extinguisher_mini':(13,15,20,25),
          'extinguisher_crafted':(13,13,19,25)}
STATES=(BASE,*CONTENTS)
DOORS=('door','door_open')
STYLE='extinguisher_cabinet'


def matches(path,icon,state):
    return (path=='/obj/structure/extinguisher_cabinet' or
            path.startswith('/obj/structure/extinguisher_cabinet/directional')) and icon==SOURCE and state==BASE


def build(m,state):
    """Wall origin is centre of the upper edge; +Y protrudes from the wall."""
    if m.image.size!=(32,32) or m.bounds!=(9,6,23,27) or state not in STATES:
        raise ValueError('Unsupported extinguisher cabinet source bounds/state')
    def cut(x,y,r,b):return x/32,y/32,r/32,b/32
    def panel(x,y,r,b,depth):
        if r>x and b>y:m.panel((x+r)/2-16,depth,6-b,r-x,b-y,cut(x,y,r,b))
    # Actual cabinet casing is neutral metal regardless of visible vessel.
    # Do not let an extinguisher's red/yellow/blue dominate palette sampling.
    casing=m.sample(9,12);casing_top=m.sample(10,8)
    def rim(x,y,r,b):
        m.box((x+r)/2-16,1.78,6-b,r-x,3.35,b-y,casing,front=cut(x,y,r,b),top=casing_top)
    # Thin mounting back, recessed cavity and projecting real rim. Side
    # material is sampled from its own source art, not an invented palette.
    m.box(0,.30,-21,14,.60,21,casing,front=m.sample(11,11),top=casing_top)
    rim(9,6,23,11);rim(9,11,11,26);rim(21,11,23,26);rim(9,26,23,27)
    if state==BASE:
        panel(11,11,21,26,.67)
    else:
        # Actual visible content bounds measured against the empty authored
        # source; preserve every cavity pixel once. A shallow faceted front
        # makes the visible bottle emerge from the recessed backing without
        # duplicating the native image behind it or inventing hidden stock.
        l,t,r,b=CONTENTS[state]
        panel(11,11,21,t,.67);panel(11,b,21,26,.67)
        panel(11,t,l,b,.67);panel(r,t,21,b,.67)
        def flank(x,u,d0,d1):
            if u<=x:return
            m.quad(((x-16,d0,6-t),(u-16,d1,6-t),(u-16,d1,6-b),(x-16,d0,6-b)),cut(x,t,u,b))
        flank(l,l+1,.67,1.86)
        panel(l+1,t,r-1,b,1.86)
        flank(r-1,r,1.86,.67)
    # Open overlay native bounds x21..30; x21..22 overlaps the real rim.
    # The projecting wing samples ONLY the remaining x23..30 pixels. On a
    # bare or closed source those texels are transparent; no ghost door.
    m.quad(((7.0,3.48,-5),(13.5,6.0,-5),(13.5,6.0,-21),(7.0,3.48,-21)),cut(23,11,30,27))
    return 1 # WALL flag: existing native wall-offset/visibility guard
