# SPDX-License-Identifier: AGPL-3.0-only
"""Reproduce the source-only contour descriptors for reviewed compact hair cuts.

No image pixels or colour are shipped here. Each descriptor contains four
normalized raw hashes and half-open horizontal alpha bounds from one exact
pinned 32px source state, used only for geometry. Runtime additionally verifies
sole aligned Hair source, exact four-view decoding and unchanged visible alpha.
"""
import argparse
import hashlib
import re
from pathlib import Path

from asset_utils import fingerprint
from hair_eye_cover import STOCK, MODULAR, PIN, _selected, _normalized, exclusive

STATES = {
    STOCK: ('hair_medfade','hair_highfade','hair_buzzcut','hair_trimmed',
            'hair_bowlcut_over_eyes','hair_d','hair_poofy','hair_bedheadv4',
            'hair_bigflattop','hair_crewcut','hair_bobcurl','hair_ombre',
            'hair_bob2','hair_lowfade','hair_nofade','hair_volaju'),
    # messy_chop kept generic: actual D3D native clear profile iris disappears.
    MODULAR: ('coffee_house','volaju','stride'),
}


def semantic_table(path):
    source = Path(path).read_text(encoding='ascii')
    groups = [tuple(int(x,16) for x in re.findall(r'0x([0-9a-f]+)ull',line))
              for line in source.split('viewHashes[][4] = {',1)[1].split('};',1)[0].splitlines()
              if line.startswith('{')]
    return {int(k,16):((role,region),int(mask),groups[int(group)])
            for k,role,region,mask,group in re.findall(
                r'\{0x([0-9a-f]+)ull,\{Role::(\w+),Region::(\w+),(\d+),(\d+)\}',source)}


def collect(root,table):
    root=Path(root)
    records=[];proof={}
    for source,names in STATES.items():
        path=root/source
        if hashlib.sha256(path.read_bytes()).hexdigest()!=PIN[source]:
            raise ValueError(f'Pinned source changed: {source}')
        selected=_selected(path,set(names))
        if set(selected)!=set(names):raise ValueError(f'Missing exact source: {source}')
        for name in names:
            frames=selected[name]
            keys=tuple(fingerprint(f) for f in frames)
            for side,(key,frame) in enumerate(zip(keys,frames)):
                entry=table.get(key)
                if not entry or entry[0]!=('Hair','None') or not entry[1]&(1<<side) or entry[2]!=keys:
                    raise ValueError(f'Incomplete exact Hair proof: {source}#{name} dir {side}')
                expected={(source,name,0,side,4,1)}
                if key in proof:
                    raise ValueError('Unexpected shared raw key within reviewed cuts')
                proof[key]=((key,),frame.getchannel('A').tobytes(),_normalized(frame),expected)
            rows=[]
            for y in range(32):
                by_side=[]
                for f in frames:
                    xs=[x for x in range(32) if f.getpixel((x,y))[3]>8]
                    by_side.append((min(xs),max(xs)+1) if xs else (0,0))
                rows.append(tuple(by_side))
            visible=[y for y,row in enumerate(rows) if any(r>l for l,r in row)]
            top,bottom=min(visible),max(visible)+1
            if bottom>13 or bottom-top<2 or len(visible)!=bottom-top:
                raise ValueError(f'Unsupported non-compact/disconnected row span: {name}')
            records.append((source,name,keys,top,bottom,tuple(rows[top:bottom])))
    passed,scanned=exclusive(root,proof)
    if set(passed)!=set(proof):
        raise ValueError('Raw source alias roster changed; no generated descriptor may be used')
    return records,scanned


def render(records):
    lines=['// SPDX-License-Identifier: AGPL-3.0-only',
           '// Reproducible: generate_hair_compact_catalog.py over pinned exact source.',
           '// Review-approved compact styles only. No native RGB or alpha pixels.',
           'inline constexpr CompactData compactCuts[] = {']
    for source,name,keys,top,bottom,rows in records:
        lines.append(f'    // {source}#{name}')
        lines.append('    {{{'+','.join(f'0x{k:016x}ull' for k in keys)+'}},')
        lines.append(f'     {top},{bottom},{{')
        for row in rows:
            lines.append('        {'+','.join('{'+str(l)+','+str(r)+'}' for l,r in row)+'},')
        lines.append('     }},')
    lines.append('};')
    return '\n'.join(lines)+'\n'


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--assets',type=Path,required=True)
    ap.add_argument('--metadata',type=Path,default=Path('character_layers.generated.h'))
    ap.add_argument('--output',type=Path,default=Path('character_hair_compact_catalog.h'))
    ap.add_argument('--check',action='store_true')
    args=ap.parse_args()
    records,scanned=collect(args.assets,semantic_table(args.metadata))
    data=render(records).encode('ascii')
    if args.check:
        if args.output.read_bytes().replace(b'\r\n',b'\n')!=data:raise SystemExit('Compact catalog differs from exact source')
    else:
        args.output.write_bytes(data)
    print(f'{len(records)} exact compact cuts, {4*len(records)} raw native views, {scanned} pinned DMI frames verified.')


if __name__=='__main__':main()
