# SPDX-License-Identifier: AGPL-3.0-only
"""Tile-wide lattice cube and thin plank infill from the four native sprites.

PrimEra's one-direction 32x32 art shows either an X timber frame or three
irregular boards. The former is a free-standing full-tile cube with shared
corner posts, four X walls and an open X top. The latter remains three
separate thin boards across the native opening plane. Reuse the actual art
and geometry holes, preserve the original semantic kind and game behaviour.
"""
from collections import defaultdict

SOURCE = 'icons/obj/structures.dmi'
STYLE = 'wooden_barricade'
STYLES = frozenset((STYLE,))
ROOT = '/obj/structure/barricade/wooden'
STATES = {
    ROOT: 'woodenbarricade',
    ROOT+'/snowed': 'woodenbarricade_snow',
    ROOT+'/crude': 'plankbarricade',
    ROOT+'/crude/snow': 'plankbarricade_snow',
}


def items():
    return {}  # existing structure definitions, not extra items


def kinds():
    return {STYLE:54}  # same non-support free-standing prop as old partition


def recipe(path, icon, state):
    return STYLE if icon==SOURCE and STATES.get(path)==state else None


def source_support(image):
    alpha=image.getchannel('A')
    return {(x,y) for y in range(32) for x in range(32) if alpha.getpixel((x,y))>8}


def cube_masks(image):
    """Full tile source wall and top support, without duplicating its posts.

    The only inferred volume is the owner's explicitly requested cube, with
    equivalent one-direction authored X art on its four sides and open top.
    A changed source that no longer has the two solid native posts is not
    proof for this template; leave that image on the legacy relief path.
    """
    if image.size!=(32,32): return ()
    support=source_support(image)
    posts={(x,y) for y in range(32) for x in (*range(4),*range(28,32))}
    if not posts<=support: return ()
    wall=support-posts
    top={(x,y) for x,y in wall if 4<=y<28}
    return (frozenset(wall),frozenset(top)) if wall and top else ()


def split_boards(image, state):
    """Three closed plank pieces, using only actual source opacity.

    This single-direction sprite provides no independent doorway or facing
    evidence. Keep the existing native plane/anchor, not a guessed door.
    Snow remains real sprite material rather than a fabricated white cover.
    """
    if image.size!=(32,32) or state not in ('plankbarricade','plankbarricade_snow'):
        return ()
    support=source_support(image)
    top,middle,bottom=(set() for _ in range(3))
    sets=(top,middle,bottom)
    for x,y in support:
        # Observed sloping plank centres; actual alpha clips every end.
        distances=(abs(y-(7.7-.145*x)),abs(y-(11.+.148*x)),abs(y-(26.-.175*x)))
        nearest=min(range(3),key=distances.__getitem__)
        sets[nearest].add((x,y))
        for i,d in enumerate(distances):
            # At an opaque junction a hidden plank end may continue, but
            # never across a transparent native gap.
            if i!=nearest and d<=3.5 and distances[nearest]<=3.5:
                sets[i].add((x,y))
    boards=((top,1.2,4.2),(middle,-.85,4.4),(bottom,.3,4.4))
    return tuple((frozenset(mask),center,depth) for mask,center,depth in boards if mask)


def runs(values):
    """Inclusive integer runs, as half-open intervals."""
    values=sorted(values)
    if not values: return
    a=b=values[0]
    for x in values[1:]:
        if x!=b+1:
            yield a,b+1
            a=x
        b=x
    yield a,b+1


def rectangles(mask):
    """Coalesce equal horizontal spans along adjacent scanlines."""
    active={}
    for y in range(33):
        spans=set(runs(x for x,yy in mask if yy==y))
        for span,top in sorted(active.items()):
            if span not in spans:
                yield span[0],top,span[1],y
                del active[span]
        for span in sorted(spans):
            if span not in active:
                active[span]=y


def edge_runs(mask, dx, dy):
    edges=defaultdict(list)
    for x,y in mask:
        if (x+dx,y+dy) not in mask:
            edges[y if dy else x].append(x if dy else y)
    for line,coords in sorted(edges.items()):
        for a,b in runs(coords):
            yield line,a,b


def extrude_board(mesh, mask, center, depth, emit=None, compact=False):
    """Closed source-shaped board with sampled front/side/back wood art.

    Front/back faces are merged opaque scanline rectangles. For the full
    cube, an exact source-alpha cutout may replace those redundant spans;
    existing render and picking alpha tests preserve all real holes. Side walls close the complete
    outline and sample the board's actual edge (inward wood where supported).
    A separate Y offset is retained for every board, unlike a flat relief.
    """
    emit=emit or mesh.quad
    l,t,r,b=mesh.bounds
    mid=(l+r)/2
    back,front=center-depth/2,center+depth/2
    spans=rectangles(mask)
    if compact:
        x0,x1=min(x for x,y in mask),max(x for x,y in mask)+1
        y0,y1=min(y for x,y in mask),max(y for x,y in mask)+1
        # A whole rectangle is safe ONLY when its exact native alpha is
        # precisely the supplied mask. The legacy relief and native CPU
        # picking both alpha-test the actual sprite, so transparent texels
        # cannot acquire visible surfaces or clickable coverage. This cuts
        # hundreds of redundant rasterized quads in the tile-wide cube.
        if mask=={(x,y) for x,y in source_support(mesh.image) if x0<=x<x1 and y0<=y<y1}:
            spans=((x0,y0,x1,y1),)
    for x0,y0,x1,y1 in spans:
        a,c=x0-mid,x1-mid
        z0,z1=b-y1,b-y0
        u,v,s,q=x0/32,y0/32,x1/32,y1/32
        emit(((a,front,z1),(c,front,z1),(c,front,z0),(a,front,z0)),(u,v,s,q))
        emit(((c,back,z1),(a,back,z1),(a,back,z0),(c,back,z0)),(s,v,u,q),.87)

    pixels=mesh.image.load()
    def material(line,a,c,dx,dy):
        # Sample a continuous real texel run. Prefer interior wood one texel
        # inward (not the black sprite outline); don't replace observed snowy
        # edges, and never sample transparent/pixels outside this board.
        coords=[(i,line) if dy else (line,i) for i in range(a,c)]
        def snowy(p):
            rgb=pixels[p][:3]
            return min(rgb)>=145 and max(rgb)-min(rgb)<40
        inward=[(x-dx,y-dy) for x,y in coords]
        use=inward if all(p in mask for p in inward) and not any(snowy(p) for p in coords) else coords
        x,y=use[0]; u,v=use[-1]
        return ((x+.5)/32,(y+.5)/32,(u+.5)/32,(v+.5)/32)

    for dx,dy in ((0,-1),(0,1),(-1,0),(1,0)):
        for line,a,c in edge_runs(mask,dx,dy):
            uv=material(line,a,c,dx,dy)
            if dy:
                z=b-(line+(dy>0)); x0,x1=a-mid,c-mid
                if dy<0:
                    points=((x0,back,z),(x1,back,z),(x1,front,z),(x0,front,z))
                    shade=1.
                else:
                    points=((x0,front,z),(x1,front,z),(x1,back,z),(x0,back,z))
                    shade=.60
            else:
                x=line+(dx>0)-mid; z0,z1=b-c,b-a
                if dx<0:
                    points=((x,back,z1),(x,front,z1),(x,front,z0),(x,back,z0));shade=.83
                else:
                    points=((x,front,z1),(x,back,z1),(x,back,z0),(x,front,z0));shade=.76
            emit(points,uv,shade)


def rotated_emitter(mesh, quarter):
    # Exact cardinal rotation; do not introduce floating-point corner seams.
    def emit(points,mat,shade=1.,alpha=1.):
        def turn(x,y,z):
            return ((x,y,z),(-y,x,z),(-x,-y,z),(y,-x,z))[quarter]
        mesh.quad(tuple(turn(*p) for p in points),mat,shade,alpha)
    return emit


def corner_post(mesh,emit):
    """Shared post at the junction of +Y and -X outer cube faces.

    Both outward faces use the exact left/right source post strips. The two
    inward faces use the same observed wood, and real snow remains on the
    authored top rows. One post per corner avoids coplanar overlapping X
    wall posts at the joins.
    """
    x0,x1,y0,y1=-16.,-12.,12.,16.
    emit(((x0,y1,32),(x1,y1,32),(x1,y1,0),(x0,y1,0)),(0,0,4/32,1),1.)
    emit(((x1,y1,32),(x1,y0,32),(x1,y0,0),(x1,y1,0)),(4/32,0,0,1),.78)
    emit(((x1,y0,32),(x0,y0,32),(x0,y0,0),(x1,y0,0)),(1,0,28/32,1),.78)
    emit(((x0,y0,32),(x0,y1,32),(x0,y1,0),(x0,y0,0)),(28/32,0,1,1),1.)
    emit(((x0,y0,32),(x1,y0,32),(x1,y1,32),(x0,y1,32)),(0,0,4/32,4/32))
    emit(((x0,y1,0),(x1,y1,0),(x1,y0,0),(x0,y0,0)),(0,28/32,4/32,1),.60)


def cube(mesh):
    masks=cube_masks(mesh.image)
    if not masks:return False
    wall,top=masks
    for q in range(4):
        emit=rotated_emitter(mesh,q)
        corner_post(mesh,emit)
        # The shared posts occupy the two outer columns. The X and rails
        # only occupy their native interior source pixels, depth 4, exactly
        # meeting the posts at x=+/-12. Thus each cube side is genuinely
        # volumetric and closed, without corner-wall z fighting.
        extrude_board(mesh,wall,14.,4.,emit,compact=True)
    def roof(points,mat,shade=1.,alpha=1.):
        # Right-handed rotation placing the local front at z=32. The
        # original top-frame X silhouette is now visible overhead, with
        # the genuine open triangular gaps; no invented solid top panel.
        mesh.quad(tuple((x,16-z,30+y) for x,y,z in points),mat,shade,alpha)
    extrude_board(mesh,top,0.,4.,roof,compact=True)
    return True


def build(mesh,style,state,direction):
    if state in ('woodenbarricade','woodenbarricade_snow'):
        if not cube(mesh):mesh.relief(2)
    else:
        boards=split_boards(mesh.image,state)
        if not boards:
            mesh.relief(2)  # unknown future variant: preserve native legacy art
        else:
            for mask,center,depth in boards:
                extrude_board(mesh,mask,center,depth)
    return 0  # preserve native anchor, kind, facing and no support flags
