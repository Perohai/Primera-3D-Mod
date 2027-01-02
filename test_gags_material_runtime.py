# SPDX-License-Identifier: AGPL-3.0-only
"""Exercise the actual C++ matcher without the game or asset catalogue.

Emit a tiny test-only symbolic catalogue; native receipts and hidden-frame
oracles are composed independently in Python using straight RGBA. This tests
the runtime guards themselves; it does NOT assert the real corpus is unique.
Run with python -m unittest test_gags_material_runtime (CXX=c++ by default).
"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parent
WHITE = (255, 255, 255)
INK = (19, 49, 137)
SOUTH, NORTH, EAST, WEST = range(4)
BASE = [(179, 179, 179), (171, 83, 203), (17, 153, 211), (13, 61, 97),
        (31, 47, 89), (239, 61, 173), (21, 191, 101), (169, 103, 11)]


def fnv(data):
    result = 14695981039346656037
    for value in data:
        result = ((result ^ value)*1099511628211) & ((1 << 64)-1)
    return result


def family(start, slots, cut='Uniform', role=3):
    frames = []
    for d in range(4):
        frame = [(start + 15*d, (0, *INK))]
        for slot in slots[d]:
            x = start + 15*d + 2*slot
            frame += [(x, (slot, *WHITE)), (x+1, (slot, 127, 191, 69))]
        frames.append(frame)
    return cut, role, frames


def rendered(g, palettes):
    out = []
    for frame in g[2]:
        img = bytearray(4096)
        for pos, (slot, *base) in frame:
            color = palettes[slot-1] if slot else WHITE
            img[4*pos:4*pos+4] = bytes([*(v*p//255 for v, p in zip(base, color)), 255])
        out.append(bytes(img))
    return out


def build_test_table():
    groups = []
    def make(*args):
        g = family(*args);groups.append(g);return g
    jumpsuit = make(50, [[1]]*4)
    fitted = make(120, [[1]]*4)
    shoes = make(190, [[1, 2]]*4, 'Boots', 5)
    jeans = make(260, [[1, 2, 3]]*4, 'Trousers')
    labcoat = make(330, [[1, 2, 3], [1, 3, 4], [1, 2, 3], [1, 2, 3]], 'Labcoat', 4)
    guarded = make(400, [[1]]*4)
    guarded_rival = make(400, [[1]]*4)
    raw_guard = make(470, [[1]]*4)
    hard_guard = make(540, [[1]]*4)
    alias = make(610, [[1]]*4)
    twin = make(610, [[1]]*4)
    # An identical S/N/E is insufficient to choose which hidden W art to draw.
    twin[2][WEST][0] = (twin[2][WEST][0][0], (0, 19, 49, 138))
    equivalent = make(680, [[1]]*4)
    reverse = make(680, [[1]]*4)
    for d in range(4):
        reverse[2][d].reverse()  # equivalent art, different expression and pixel indices
    wrong_role = make(750, [[1]]*4)
    wrong_role_rival = make(750, [[1]]*4, 'Jacket', 4)
    buttondown = make(820, [[1, 2, 3, 4], [1, 3, 4], [1, 2, 3, 4], [1, 2, 3, 4]])
    # Source-shaped regression: the belt buckle occupies one texel in
    # S/E/W, always with the same non-white base. Its original input hue can
    # be quantized/ambiguous, but the exact shaded output is observable.
    # North omits this slot entirely and must never guess that pigment.
    for d in (SOUTH, EAST, WEST):
        frame = buttondown[2][d]
        slot2 = [p for p, e in frame if e[0] == 2]
        frame[:] = [(p, e) for p, e in frame if e[0] != 2]
        frame.append((slot2[0], (2, 238, 238, 238)))
    fit_owner = make(890, [[1]]*4)
    fit_rival = make(890, [[1]]*4)
    fit_rival[2][WEST].pop()  # equally compatible S/N/E, different opaque W coverage
    eight_channels = make(945, [list(range(1, 9))]*4)
    # A full residual of a differently numbered source (e.g. shirt slot1
    # proved zero; buckle/belt/slacks are 2,3,4 instead of 1,2,3). Compiler
    # owns the proof that this branch is exact and cannot promote by itself.
    pants = make(10, [[1, 2, 3]]*4, 'Trousers')
    residual = make(10, [[1, 2, 3]]*4, 'Trousers')
    def remap_positive_slots(g):
        for frame in g[2]:
            frame[:] = [(p, (e[0]+1, *e[1:]) if e[0] else e) for p,e in frame]
    for g in (residual,guarded_rival,fit_rival):
        remap_positive_slots(g)

    actual = dict(j=jumpsuit, f=fitted, s=shoes, t=jeans, l=labcoat, g=guarded,
                  r=raw_guard, h=hard_guard, a=alias, e=equivalent, o=wrong_role, b=buttondown,
                  v=twin, y=fit_owner, z=fit_rival, c=eight_channels, p=pants)
    # These groups have complete source expressions, but only the positive
    # source may grant a mesh. A same-alpha negative with a differing hidden
    # source view can restrict certainty; a rival-only receipt cannot promote.
    rival_ids = {i for i,g in enumerate(groups,1) if any(g is r for r in (twin,reverse,wrong_role_rival,fit_rival,residual,guarded_rival))}
    alpha = lambda g, d: fnv(rendered(g, BASE)[d][3::4])
    # Only ONE necessary texel for a whole same-alpha negative overlay.
    # If it is compatible, all other received pixels give no further evidence.
    partial = ('None', 0, [[(417, (0, 179, 179, 180))], [], [], []])
    groups.append(partial)

    expr, pixels, desc, entries, rivals = [(0, 0, 0, 0)], [(0, 0)], ['{}'], [], []
    for n, (cut, role, directions) in enumerate(groups, 1):
        off, syms, frames = len(expr), [], []
        for d, frame in enumerate(directions):
            frames.append((len(pixels), len(frame)))
            for pos, e in frame:
                if e not in syms: syms.append(e)
                pixels.append((pos, syms.index(e)))
            if n < len(groups):
                (rivals if n in rival_ids else entries).append((alpha(groups[n-1], d), n, d))
        expr.extend(syms)
        desc.append('{Cut::%s,%d,%d,%d,{%s}}' % (cut, role, off, len(syms),
                    ','.join('{%d,%d}' % f for f in frames)))
    tab = lambda typ, name, values: f'inline constexpr {typ} {name}[]={{'+','.join(values)+'};\n'
    header = '#define PRIMERA_COLOR_RECIPES 1\n'
    header += tab('Expr', 'expressions', ['{%d,%d,%d,%d}' % v for v in expr])
    header += tab('Pixel', 'pixels', ['{%d,%d}' % v for v in pixels])
    header += tab('Group', 'groups', desc)
    header += tab('Entry', 'entries', ['{}'])
    header += tab('Entry', 'colorEntries', ['{}'] + ['{%dull,%d,%d}' % v for v in sorted(entries)])
    header += '#define PRIMERA_COLOR_RIVALS 1\n'
    header += tab('Entry', 'colorRivals', ['{}'] + ['{%dull,%d,%d}' % v for v in sorted(rivals)])
    header += tab('Entry', 'colorGuards', ['{}', '{%dull,%d,0}' % (alpha(guarded, 1), len(groups))])
    header += tab('uint64_t', 'rawVeto', ['0', '%dull' % fnv(rendered(raw_guard, BASE)[0])])
    header += tab('uint64_t', 'colorRawVeto', ['0', '%dull' % fnv(rendered(raw_guard, BASE)[1])])
    header += tab('uint64_t', 'alphaVeto', ['0'] + ['%dull' % v for v in sorted({e[0] for e in entries})])
    header += tab('uint64_t', 'colorAlphaVeto', ['0', '%dull' % alpha(hard_guard, 0)])
    return header, actual


DRIVER = r'''
#include "character_presets.h"
#include <array>
#include <cstdio>
int main() {
    unsigned char nativeSide;
    using F=std::array<unsigned char,4096>;F input{},got{},saved{};std::array<F,4> expected{};
    while(std::fread(&nativeSide,1,1,stdin)==1) {
        if(std::fread(input.data(),1,input.size(),stdin)!=input.size() ||
           std::fread(expected.data(),1,sizeof(expected),stdin)!=sizeof(expected))return 2;
        auto m=CharacterPresets::match(input.data(),32,32,nativeSide);
        bool ok=true;
        for(unsigned d=0;d<4;++d) {
            got.fill(37);saved=got;
            const bool made=CharacterPresets::alternate(m,d,got.data());
            ok &= m?(made && got==expected[d]):(!made && got==saved);
            got=saved;
            const bool projected=CharacterPresets::knownMaterialSide(m,d,got.data());
            ok &= (m.materialSides&(1u<<d))?(projected && got==expected[d]):(!projected && got==saved);
        }
        std::printf("%d %u %u %u %d\n",int(bool(m)),unsigned(m.status),unsigned(m.materialSides),unsigned(m.mask),int(ok));
    }
}
'''


class RuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(); cls.addClassCleanup(cls.tmp.cleanup)
        folder = Path(cls.tmp.name)
        cls.exe = folder / 'proof'
        header, cls.groups = build_test_table()
        for h in ['character_presets.h', 'character_preset_types.h', 'character_gags_material.h']:
            shutil.copy(ROOT / h, folder / h)
        (folder / 'clothing_presets.generated.h').write_text(header, encoding='ascii')
        (folder / 'main.cpp').write_text(DRIVER, encoding='ascii')
        subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-O2', str(folder/'main.cpp'),
                        '-o', str(cls.exe)], check=True)

    def run_cases(self, cases):
        data = bytearray();expected=[]
        for key, palette, d, update, native, valid, status, material in cases:
            frames = rendered(self.groups[key], palette)
            received = bytearray(frames[d]);update(received)
            data += bytes([native]) + bytes(received) + b''.join(frames)
            expected.append((key, d, valid, status, material))
        result = subprocess.run([str(self.exe)], input=data, capture_output=True, check=True)
        rows = result.stdout.splitlines();self.assertEqual(len(rows),len(expected))
        for row, (k, d, v, s, mat) in zip(rows, expected):
            valid,status,sides,mask,exact = map(int, row.split())
            with self.subTest(k=k,d=d,s=s):
                self.assertEqual((valid,status,sides,exact),(v,s,mat,1))
                if valid:self.assertTrue(mask & (1 << d))

    def test_roundtrip_both_fits_all_sides_multichannel_A_B_A(self):
        noop=lambda a: None
        transparent_rgb=lambda a: a.__setitem__(slice(0,3), bytes.fromhex('123456'))
        colors=[(179,179,179),(179,179,180),(101,184,229),(179,179,179)]
        self.run_cases([(k,[c,*BASE[1:]],d,transparent_rgb if d%2 else noop,4,1,3,15)
                        for c in colors for k in 'jfst' for d in range(4)])

    def test_no_hidden_slot_leak_across_actors_or_views(self):
        x=list(BASE);x[3]=(97,31,241)
        old,new=rendered(self.groups['l'],BASE),rendered(self.groups['l'],x)
        self.assertEqual([a!=b for a,b in zip(old,new)],[False,True,False,False])
        self.run_cases([('l',pal,d,lambda a:None,4,0,2,2 if d==1 else 13)
                        for pal in [BASE,x,BASE] for d in [1,0,2,3]])

    def test_quantized_buckle_observed_or_hidden(self):
        # 238*(15)/255 == 238*(16)/255 == 14. Recover exact shaded
        # material without committing to the original, ambiguous input.
        a=list(BASE);a[1]=(15,15,15)
        b=list(a);b[1]=(16,16,16)
        c=list(a);c[1]=(101,184,229)
        self.assertEqual(rendered(self.groups['b'],a),rendered(self.groups['b'],b))
        fa,fc=rendered(self.groups['b'],a),rendered(self.groups['b'],c)
        self.assertEqual([x!=y for x,y in zip(fa,fc)],[True,False,True,True])
        self.run_cases([('b',pal,d,lambda a:None,4,d!=NORTH,2 if d==NORTH else 3,2 if d==NORTH else 15)
                        for pal in (a,b,c,a) for d in (SOUTH,NORTH,EAST,WEST)])

    def test_eight_channel_capacity_and_palette_isolation(self):
        # New regular source families may use up to the existing eight
        # palette channels. Independently change high-numbered channels
        # (beyond all earlier four-slot examples), then return to baseline.
        # The runtime must not clamp, wrap or reuse a lower channel's range.
        palettes=[BASE]
        for slot in range(4, 8):
            q=list(BASE);q[slot]=(101,184,229);palettes.append(q)
        palettes.append(BASE)
        self.run_cases([('c',pal,d,lambda a:None,4,1,3,15)
                        for pal in palettes for d in range(4)])

    def test_complete_residual_compares_rendered_ink_not_slot_ids(self):
        a=list(BASE);b=list(BASE);b[0]=(101,184,229);b[2]=(179,179,180)
        self.run_cases([('p',pal,d,lambda a:None,4,1,3,15)
                        for pal in (a,b,a) for d in range(4)])

    def test_competitors_vetoes_facing_tamper_and_exact_comparison(self):
        noop=lambda a:None
        near=[(179,179,180),*BASE[1:]]
        tamper=lambda a: a.__setitem__(4*50+1,15)
        partial=lambda a: a.__setitem__(4*50+3,190)
        self.run_cases([('g',near,1,noop,4,0,1,0),('g',near,1,noop,1,0,1,0),('g',BASE,1,noop,4,1,3,15),
                        ('r',BASE,0,noop,4,0,1,0),('r',BASE,1,noop,4,0,1,0),
                        ('h',BASE,0,noop,4,0,1,0),('a',BASE,0,noop,4,0,2,7),
                        ('e',BASE,0,noop,4,1,3,15),('o',BASE,2,noop,4,0,1,0),
                        ('a',BASE,0,noop,0,0,2,7),('a',BASE,3,noop,4,1,3,15),
                        ('v',BASE,3,noop,4,0,0,0),
                        ('y',BASE,0,noop,4,0,2,7),('y',BASE,3,noop,4,1,3,15),
                        ('z',BASE,0,noop,4,0,2,7),('z',BASE,3,noop,4,0,0,0),
                        ('j',BASE,0,tamper,4,0,0,0),('j',BASE,0,partial,4,0,0,0),
                        ('j',BASE,0,noop,3,0,0,0)])


if __name__=='__main__': unittest.main()
