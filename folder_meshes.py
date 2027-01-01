# SPDX-License-Identifier: AGPL-3.0-only
"""Five exact empty folder appearances from Primera 756b2da, on a loose world tile.

The laminated tab and spine are one thin closed cover. Draw the authored label
once on top; there is no hidden paper, alternate state, duplicate back label or
separate model for the optional native paper overlay.
"""
from asset_utils import fingerprint

ICON = 'icons/obj/service/bureaucracy.dmi'
STYLE = 'portable_folder'
STYLES = frozenset((STYLE,))
# The native single-layer admission guard uses these same known frames.
FRAMES = {
    'folder':        0xc75bc4ad682e9eea,
    'folder_red':    0x7fac218ebb68ac83,
    'folder_blue':   0x6b56c19cfd86be2e,
    'folder_white':  0x97ee72c91627864f,
    'folder_yellow': 0x96e4fc38b6b1abad,
}
TYPES = {'/obj/item/' + state.replace('folder_', 'folder/'): state for state in FRAMES}


def items():
    return {p: (ICON, s, '', 0, 0) for p, s in TYPES.items()}


def recipe(path, icon, state):
    return STYLE if icon == ICON and state in FRAMES and TYPES.get(path) == state else None


def build(mesh, style, state, direction):
    if (style != STYLE or direction != 0 or state not in FRAMES or mesh.image.size != (32, 32)
            or fingerprint(mesh.image) != FRAMES[state]):
        raise ValueError(f'Unreviewed folder frame: {state!r}, direction {direction}')
    # The five originals share a 13 x 14 opaque cover with two clipped corners
    # on the open edge. Partition exactly at those corners and the folded spine.
    # Identical boundary vertices on adjoining faces; material UVs stay native.
    l, t, r, b = mesh.bounds
    xs, ys = (l, l+1, l+2, r-1, r), (t, t+1, b-1, b)
    heights = (.40, .62, .36, .36, .36)  # world units; one game tile is 32
    cells = {(i, j) for i in range(4) for j in range(3)
             if mesh.image.getpixel((xs[i], ys[j]))[3] > 8}
    def point(i, j, top):
        return ((xs[i] - (l+r)*.5)*.59, (ys[j] - (t+b)*.5)*.59,
                heights[i] if top else 0.)
    back = mesh.sample(l, b-2)
    for i, j in sorted(cells):
        x, y, u, v = xs[i], ys[j], xs[i+1], ys[j+1]
        corners = ((i,j), (i+1,j), (i+1,j+1), (i,j+1))
        mesh.quad(tuple(point(a,c,True) for a,c in corners), (x/32,y/32,u/32,v/32))
        mesh.quad(tuple(point(a,c,False) for a,c in reversed(corners)), back, .68)
        # Only exterior edges get thickness. Never create internal walls or
        # bridge either transparent source corner. Use a visible edge texel.
        edges = (((i,j-1), ((x+u-1)//2,y), .78), ((i+1,j), (u-1,(y+v-1)//2), .84),
                 ((i,j+1), ((x+u-1)//2,v-1), .88), ((i-1,j), (x,(y+v-1)//2), .73))
        for k, (other, sample, shade) in enumerate(edges):
            if other in cells:
                continue
            a, c = corners[k], corners[(k+1)%4]
            mesh.quad((point(*c,True), point(*a,True), point(*a,False), point(*c,False)),
                      mesh.sample(*sample), shade)
    return 0  # kind68, no support, occluder or turnable flags
