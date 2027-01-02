# SPDX-License-Identifier: AGPL-3.0-only
"""Cold CPU material check for real pinned DMI, independent of mannequin/Direct3D.

Usage:
  python check_backpack_overprint_sources.py /path/to/pinned/Primera --output material.tsv

The Git worktree supplies the exact pinned DMI bytes and role catalogue. Only
temporary generated metadata and fixture frames are written, not game files.
Requires g++/clang++ (CXX) and Pillow. No server, renderer or native game.
"""
import argparse
import csv
import io
import os
from pathlib import Path
import subprocess
import tempfile

from compile_character_layers import compile_character_layers, verified_backpack_corpus
from prepare_assistant_stage_qa import static_frames
from prepare_clown_stage_qa import BAG_ICON, MASK_ICON
from prepare_gags_qa import Sources

HERE = Path(__file__).resolve().parent
BAGS = ('backpack', 'satchel-norm', 'satchel-leather', 'duffel', 'messenger',
        'messenger_clown', 'messenger_hydroponics', 'backpack-clown', 'duffel-clown')
MASKS = ('clown', 'cards', 'sexyclown', 'joker', 'rainbow')


def run(assets, output, catalog=None):
    if not verified_backpack_corpus(assets):
        raise ValueError('The exact, complete reviewed DMI corpus is required')
    sources = Sources(assets, assets)
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        header = (catalog or HERE) / 'character_layers.generated.h'
        if catalog and not header.is_file():
            raise ValueError(f'Missing generated layer catalogue: {header}')
        if not header.is_file():
            header = root / header.name
            compile_character_layers(assets, header)
        if '#define PRIMERA_BACKPACK_CORPUS_VERIFIED 1' not in header.read_text(encoding='utf-8'):
            raise ValueError('Generated catalogue does not certify the whole reviewed DMI corpus')
        fixture = root / 'bag-source.bin'
        raw = b''.join(b''.join(static_frames(sources, icon, state)[0])
                       for icon, group in ((BAG_ICON, BAGS), (MASK_ICON, MASKS)) for state in group)
        if len(raw) != 14*4*4096:
            raise ValueError('Source frame count or dimensions changed')
        fixture.write_bytes(raw)
        executable = root / ('material.exe' if os.name == 'nt' else 'material')
        subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++17', '-O2', '-I'+str(header.parent),
                        '-I'+str(HERE), str(HERE/'tests/check_backpack_overprint_sources.cpp'),
                        '-o', str(executable)], check=True)
        report = subprocess.check_output([str(executable), str(fixture)], text=True)
    rows = list(csv.DictReader(io.StringIO(report), delimiter='\t'))
    gained = [r for r in rows if r['stage1']=='0' and r['new']=='1']
    lost = [r for r in rows if r['stage1']=='1' and r['new']=='0']
    if len(rows)!=160 or len({(r['bag_group'],r['native'],r['mask']) for r in rows})!=160:
        raise ValueError('Incomplete source material matrix')
    held = {(r['bag_group'], r['native'], r['mask']) for r in rows if r['new']=='0'}
    expected_held = {(b, 's', m) for b in ('messenger', 'messenger_clown')
                     for m in ('cards',)}
    if lost or len(gained)!=2 or held!=expected_held or any(
            r['new']=='0' and r['row_policy']!='bounded-no-split' for r in rows):
        raise ValueError('Lost old success or changed exact/ambiguous surface contract')
    if output:
        output.write_text(report, encoding='utf-8')
    print(f"CPU material only: {sum(int(r['old']) for r in rows)} -> "
          f"{sum(int(r['stage1']) for r in rows)} -> "
          f"{sum(int(r['new']) for r in rows)}/{len(rows)}; gained {len(gained)}, lost {len(lost)}")


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('assets',type=Path)
    parser.add_argument('--output',type=Path)
    parser.add_argument('--catalog',type=Path,help='reuse an existing generated catalogue directory')
    args=parser.parse_args()
    run(args.assets.resolve(),args.output,args.catalog.resolve() if args.catalog else None)
