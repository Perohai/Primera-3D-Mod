# SPDX-License-Identifier: AGPL-3.0-only
"""Rasterize exactly the quads dumped by check_character3d --dump (synthetic colours, not a game screenshot)."""
import argparse
import math
from pathlib import Path
import subprocess

from PIL import Image, ImageDraw, ImageFont


def read_faces(exe):
    proc = subprocess.run([str(Path(exe).resolve()), '--dump'], check=True, text=True, stdout=subprocess.PIPE)
    faces = []
    for line in proc.stdout.splitlines():
        layer, part, side, shade, *raw = line.split()
        posuv = list(map(float, raw))
        if len(posuv) != 20:
            raise ValueError("Expected a quad with x y z u v per vertex")
        faces.append((layer, int(part), int(side), float(shade), [posuv[i:i+5] for i in range(0,20,5)]))
    if not faces:
        raise ValueError("No geometry")
    return faces


def sample(layer, side, u, v):
    """Original 32 px directional test patterns, sampled at the production mesh's UVs."""
    x = max(0,min(31,int(u*32)))
    y = max(0,min(31,int(v*32)))
    colours = {
        'body': (202,153,118), 'uniform': (32,125,134), 'outer': (49,70,94),
        'gloves': (155,108,54), 'shoes': (62,61,66), 'headwear': (47,102,112),
        'eyes': (52,84,66), 'nose': (202,153,118), 'mouth': (132,95,80), 'control': (49,70,94),
    }
    c = colours[layer]
    if layer == 'body':
        if side == 0 and y==8 and x in (15,16): c=(170,104,95)
        delta = (x//3+y//4)%2 * 3
    elif layer == 'eyes':
        # The fitted detailed eye material is synthetic anatomical shading;
        # this schematic uses a neutral example iris rather than game art.
        glyph = ("...OOOOO...", "..OWIIIWO..", ".OWWIPIWWO.",
                 "OWWIIPIIWWO", ".OWWIPIWWO.", "..OWIIIWO..", "...OOOOO...")
        left = x <= 11
        gx = x - (1 if left else 17)
        gy = y - 12
        if not 0 <= gx < 11 or not 0 <= gy < 7:
            return None
        ch = glyph[gy][gx]
        if ch == '.': return None
        c = {'W':(232,222,204),'P':(28,24,22),'O':(96,68,56),'I':(52,84,66)}[ch]
        delta=0
    elif layer == 'nose':
        # Same observed skin material, represented by the schematic's
        # synthetic skin sample. Geometry supplies the nose shading.
        delta=0
    elif layer == 'mouth':
        # Neutral face glyph (schematic synthetic skin color).
        glyph=("...........","...UUUUU...",".UCCCCCCCU.","..LLLLLLL..","....LLL....")
        gx,gy=x-11,y-22
        if not 0 <= gx < 11 or not 0 <= gy < 5:
            return None
        ch=glyph[gy][gx]
        if ch=='.': return None
        c={'U':(160,104,83),'C':(111,84,65),'L':(186,125,99)}[ch]
        delta=0
    elif layer == 'control':
        c=(103,126,145) if y in (10,18) else (49,70,94)
        delta = 4*((x//2+y//3)%2)
    elif layer == 'outer':
        # Transparent open jacket front. It exposes the actual uniform shell beneath.
        if y >= 24 or (side == 0 and 14 <= x <= 17 and y < 22):
            return None
        if x in (12,19) or y in (14,15): c=(106,161,169)
        if 17 <= y <= 18 and x in (12,13): c=(233,172,77)
        delta = 4*((x//2+y//3)%2)
    elif layer == 'uniform':
        if y in (19,20): c=(39,73,80)
        if x in (13,18) and 12<y<22: c=(205,172,105)
        delta = 5*((x//3+y//3)%2)
    elif layer == 'headwear':
        if y >= 6: return None
        if y == 5: c=(38,59,68)
        if side==0 and 14<=x<=16 and y in (4,5): c=(229,167,76)
        delta = 3*((x//4+y//3)%2)
    else:
        if (layer == 'shoes' and y < 28) or (layer == 'gloves' and y < 18): return None
        delta=8*int(y%5==1)
    return tuple(min(255,a+delta) for a in c)


def raster(faces, angle, dressed, width=208, height=228):
    im=Image.new('RGB',(width,height),'#172632'); draw=ImageDraw.Draw(im)
    draw.ellipse((38,height-23,width-38,height-11),fill='#11202b')
    pix=im.load(); depths=[-1e30]*(width*height)
    yaw=math.radians(angle); tilt=math.radians(8)
    sy,cy,st,ct=math.sin(yaw),math.cos(yaw),math.sin(tilt),math.cos(tilt)
    sc=6.3
    for layer,_,side,shade,verts in faces:
        if layer not in ('body','eyes','nose','mouth') and not dressed: continue
        # Match the renderer's outward-face rule, in particular don't show
        # a projected back-facing eye facet at a rear camera angle.
        a,b,d=verts[0],verts[1],verts[3]
        ax,ay,az=(b[i]-a[i] for i in range(3))
        bx,by,bz=(d[i]-a[i] for i in range(3))
        nx,ny,nz=ay*bz-az*by,az*bx-ax*bz,ax*by-ay*bx
        if nx*sy*ct+ny*cy*ct+nz*st < -1e-7: continue
        points=[]
        for x,y,z,u,v in verts:
            across=x*cy-y*sy; toward=x*sy+y*cy
            points.append((width/2+across*sc,height-18-(z*ct-toward*st)*sc,toward*ct+z*st,u,v))
        for ids in ((0,1,2),(0,2,3)):
            a,b,c=(points[i] for i in ids)
            d=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1])
            if abs(d)<1e-8: continue
            x0=max(0,math.floor(min(a[0],b[0],c[0]))); x1=min(width-1,math.ceil(max(a[0],b[0],c[0])))
            y0=max(0,math.floor(min(a[1],b[1],c[1]))); y1=min(height-1,math.ceil(max(a[1],b[1],c[1])))
            for j in range(y0,y1+1):
                for i in range(x0,x1+1):
                    x,y=i+.5,j+.5
                    w0=((b[1]-c[1])*(x-c[0])+(c[0]-b[0])*(y-c[1]))/d
                    w1=((c[1]-a[1])*(x-c[0])+(a[0]-c[0])*(y-c[1]))/d
                    w2=1-w0-w1
                    if min(w0,w1,w2)<-1e-6:continue
                    z=w0*a[2]+w1*b[2]+w2*c[2]; idx=j*width+i
                    if z <= depths[idx]: continue
                    u=w0*a[3]+w1*b[3]+w2*c[3]; v=w0*a[4]+w1*b[4]+w2*c[4]
                    rgb=sample(layer,side,u,v)
                    if rgb is None: continue
                    pix[i,j]=tuple(round(q*shade) for q in rgb); depths[idx]=z
    if max(depths)<=-1e29: raise AssertionError("Empty preview")
    return im


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('checker',type=Path,help='Compiled check_character3d executable')
    ap.add_argument('output',type=Path,help='Output PNG')
    args=ap.parse_args(); faces=read_faces(args.checker)
    canvas=Image.new('RGB',(672,565),'#101b24'); draw=ImageDraw.Draw(canvas)
    try:
        title=ImageFont.truetype("DejaVuSans.ttf",20)
        note=ImageFont.truetype("DejaVuSans.ttf",13)
    except OSError:
        try:
            title=ImageFont.truetype("segoeui.ttf",20)
            note=ImageFont.truetype("segoeui.ttf",12)
        except OSError:
            title=note=ImageFont.load_default()
    draw.text((16,11),"PrimEra 3D  /  character geometry",font=title,fill='#e1eff0')
    draw.text((16,38),"Synthetic 32 px textures  |  source meshes, not a DreamSeeker capture",font=note,fill='#97b5bf')
    for row,dress in enumerate((False,True)):
        for col,(angle,name) in enumerate(((0,"Front"),(44,"Three-quarter"),(165,"Rear"))):
            ox,oy=16+col*216,65+row*248
            canvas.paste(raster(faces,angle,dress),(ox,oy))
            draw.text((ox+8,oy+4),name,font=note,fill='#9bb9bd')
        draw.text((16,oy+229),"BODY + GARMENTS" if dress else "BODY ONLY",font=note,fill='#eac68a')
    canvas.save(args.output)


if __name__=='__main__':
    main()
