# SPDX-License-Identifier: AGPL-3.0-only
"""Low-profile floor grates from the actual unary_devices plan artwork.

All geometry stays within its visible source alpha footprint. The square
vent's fixed slats and circular scrubber's rim/hub surround a recessed native
fan texture; no animated geometry, fabricated pipe or opaque added indicator.
Local X/Y is the incoming source orientation, not a canonical upright face.
"""
from math import hypot

SQUARE = {'vent_off','vent_welded','vent_in','vent_out','vent_in-starting',
          'vent_out-starting','vent_in-shutdown','vent_out-shutdown','passive_vent'}
CIRCLE = {'scrub_off','scrub_on','scrub_wide','scrub_purge','scrub_welded'}


def slats_horizontal(image, bounds):
    """Actual fixed stripe orientation; exclude the moving central rotor.

    All pinned vent phases have horizontal stripes S/N and vertical E/W.
    Derive from source pixels rather than re-rotating already directional art.
    """
    l,t,r,b = bounds
    p = image.load()
    light = lambda x,y: 3*p[x,y][0]+6*p[x,y][1]+p[x,y][2]
    gx=gy=0
    for y in range(t+3,b-3):
        for x in range(l+3,r-3):
            if (x-(l+r-1)/2)**2+(y-(t+b-1)/2)**2 < 14: continue
            if x+1<r-3: gx += abs(light(x+1,y)-light(x,y))
            if y+1<b-3: gy += abs(light(x,y+1)-light(x,y))
    return gy > gx


def heights(image, state):
    """Return stable per-pixel heights or None for unsupported source art."""
    if image.size!=(32,32) or state not in SQUARE|CIRCLE: return None
    alpha=image.getchannel('A'); bounds=alpha.getbbox()
    if bounds!=(6,6,25,25): return None # reviewed actual runtime silhouette only
    l,t,r,b=bounds
    horizontal=state in SQUARE and state!='vent_welded' and slats_horizontal(image,bounds)
    rows=[[0.0]*32 for _ in range(32)]
    for y in range(t,b):
        for x in range(l,r):
            if alpha.getpixel((x,y))<=8: continue
            if state in SQUARE:
                rim=min(x-l,r-1-x,y-t,b-1-y)
                if rim==0: z=.52
                elif rim==1: z=1.28
                elif rim==2: z=1.72
                elif state=='vent_welded': z=1.15 # sealed, no fabricated opening
                else:
                    axis=(y-t) if horizontal else (x-l)
                    z=1.46 if axis%2 else .24 # fixed rails, recessed native artwork
            else:
                radius=hypot(x-(l+r-1)/2,y-(t+b-1)/2)
                if radius>=8.6: z=.52
                elif radius>=6.7: z=1.65
                elif state=='scrub_welded': z=1.15
                elif radius<=2.0: z=1.34 # real central hub, no drum hiding its art
                else: z=.32 # actual rotor pixels, not a static invented blade
            rows[y][x]=z
    return rows


def _runs(values):
    i=0
    while i<len(values):
        value=values[i];j=i+1
        while j<len(values) and values[j]==value:j+=1
        if value:yield i,j,value
        i=j


def _tops(rows):
    active={}
    for y,row in enumerate(rows+[[]]):
        present=set(_runs(row))
        for run,top in list(active.items()):
            if run not in present:
                x,r,z=run;yield x,top,r,y,z;del active[run]
        for run in sorted(present):
            if run not in active:active[run]=y


def mesh_heightmap(m, rows):
    """Merged top faces and only exposed risers, no hidden internal boxes.

    Every top pixel retains its original UV and alpha. A lowered dark pixel
    represents the visible native recess, not a see-through hole in the floor.
    """
    ox,oy=m.w/2,m.h/2
    for x,y,r,b,z in _tops(rows):
        m.quad(((x-ox,y-oy,z),(r-ox,y-oy,z),(r-ox,b-oy,z),(x-ox,b-oy,z)),
               (x/m.w,y/m.h,r/m.w,b/m.h))
    # At each grid boundary render only the face of the higher native cell,
    # merged along its run. Side material is sampled from that exact cell.
    for vertical in (False,True):
        n=m.w if vertical else m.h
        span=m.h if vertical else m.w
        for boundary in range(n+1):
            values=[]
            for i in range(span):
                a=(rows[i][boundary-1] if vertical else rows[boundary-1][i]) if boundary>0 else 0
                b=(rows[i][boundary] if vertical else rows[boundary][i]) if boundary<n else 0
                values.append((a,b) if a!=b else None)
            for start,end,(a,b) in _runs(values):
                hi,lo=max(a,b),max(.08,min(a,b))
                sample=(start+end-1)//2
                high_negative=a>b
                pos=boundary-1 if high_negative else boundary
                cx,cy=(pos,sample) if vertical else (sample,pos)
                mat=m.sample(cx,cy)
                if vertical:
                    X=boundary-ox; Y=start-oy; V=end-oy
                    points=((X,Y,hi),(X,V,hi),(X,V,lo),(X,Y,lo))
                    if high_negative:points=points[::-1]
                else:
                    Y=boundary-oy; X=start-ox; U=end-ox
                    points=((X,Y,hi),(U,Y,hi),(U,Y,lo),(X,Y,lo))
                    if not high_negative:points=points[::-1]
                m.quad(points,mat,.78)


def build(m,state):
    rows=heights(m.image,state)
    if rows is None:return False
    mesh_heightmap(m,rows)
    return True


def safe_plate(m):
    """Fallback for changed decorative source, still plan mounted."""
    alpha=m.image.getchannel('A')
    mesh_heightmap(m,[[.65 if alpha.getpixel((x,y))>8 else 0.0
                     for x in range(m.w)] for y in range(m.h)])
