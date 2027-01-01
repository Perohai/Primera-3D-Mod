# SPDX-License-Identifier: AGPL-3.0-only
"""Index actual directional frames and positive directionless-art proof."""

import argparse
from functools import lru_cache
from itertools import groupby
from pathlib import Path
import re
import struct
import warnings

from PIL import Image

from asset_utils import default_assets_root, fingerprint

# Existing DMI1 record width and offsets are unchanged. A dirs=0 entry is
# not a directional view hint; it carries ONLY positive source-art proof.
RECORD = struct.Struct('<QIHHBBH')
SINGLE_ART = 1


def encode_frame(rgba):
    """Lossless runs of identical pixels, including transparent margins."""
    runs = bytearray()
    for pixel, repeated in groupby(memoryview(rgba).cast('I')):
        count = sum(1 for _ in repeated)
        while count:
            length = min(255, count)
            runs.extend(struct.pack('<BI', length, pixel))
            count -= length
    return struct.pack('<I', len(runs)) + runs


@lru_cache(maxsize=4096)
def _frame_hash(raw, width, height):
    # Preserve the exact transparent-RGB normalization in asset_utils, and
    # share the result for identical pixels reused across directions/states.
    return fingerprint(Image.frombytes('RGBA', (width, height), raw))


def _number(block, name, default):
    vals = re.findall(rf'^\s*{name}\s*=\s*([^\r\n]*)$', block, re.M)
    if not vals:
        return default
    if len(vals) != 1 or not re.fullmatch(r'\s*\d+\s*', vals[0]):
        raise ValueError(f'Invalid DMI {name}')
    n = int(vals[0])
    if n <= 0:
        raise ValueError(f'Invalid DMI {name}')
    return n


def _sheet_description(meta, size):
    blocks = re.split(r'^state\s*=', meta, flags=re.M)
    if len(blocks) < 2:
        raise ValueError('Missing DMI states')
    width, height = (_number(blocks[0], name, 32) for name in ('width', 'height'))
    if not (0 < width <= 1024 and 0 < height <= 1024):
        raise ValueError('Invalid DMI frame dimensions')
    if size[0] % width or size[1] % height or size[0] < width or size[1] < height:
        raise ValueError('Invalid DMI image dimensions')
    states = [(_number(state, 'dirs', 1), _number(state, 'frames', 1))
              for state in blocks[1:]]
    columns = size[0] // width
    if sum(dirs * frames for dirs, frames in states) > columns * (size[1] // height):
        raise ValueError('DMI states exceed image cells')
    return width, height, columns, states


def collect_views(root, *, with_art=False):
    """Return legacy (hints, data); with_art also returns proof and counts.

    Directional alternates use exactly the previous frame ordering/encodings.
    A hash is eligible for face-player mode only when EVERY source state
    containing it is directionless. For an animated state the proof covers
    every phase, not merely the current frame. A single distinct or blank vs
    visible direction vetoes ALL hashes of that state, including phases with
    identical art. Aliases across source sheets obey the same negative rule.
    """
    # Offsets are relative to the pixel block. Offset zero is a blank overlay.
    data = bytearray(4)
    offsets = {}
    groups = {}
    hints = {}
    single_candidates, directional_or_unknown = set(), set()
    # Without known cell layout a malformed sheet could contain any alias.
    # Preserve directional rendering for well-formed sheets, but disable
    # positive proof globally rather than guessing what the broken sheet meant.
    incomplete = []
    stats = {'files': 0, 'states': 0, 'single_states': 0,
             'directional_or_unknown_states': 0, 'frames': 0}
    _frame_hash.cache_clear()
    try:
        for folder in ('icons', 'modular_bandastation'):
            for path in sorted((root / folder).rglob('*.dmi')):
                try:
                    with Image.open(path) as image:
                        meta = image.info.get('Description', '')
                        if not with_art and not re.search(r'^\s*dirs\s*=\s*[48]\s*$', meta, re.M):
                            continue
                        width, height, columns, states = _sheet_description(meta, image.size)
                        sheet = image.convert('RGBA')
                except (OSError, ValueError) as exc:
                    if with_art:
                        incomplete.append(path)
                        warnings.warn(f'{path}: {exc}; directionless-art proof disabled')
                    continue

                stats['files'] += 1
                index = 0
                for dirs, frames in states:
                    stats['states'] += 1
                    if not with_art and dirs not in (4, 8):
                        index += dirs * frames
                        continue

                    # Unsupported dirs still have a known source layout, so
                    # mark those exact art keys unknown (never promote them).
                    could_be_single = dirs in (1, 4, 8)
                    state_keys = set()
                    for _ in range(frames):
                        hashes, views = [], []
                        for _direction in range(dirs):
                            x, y = index % columns * width, index // columns * height
                            index += 1
                            stats['frames'] += 1
                            tile = sheet.crop((x, y, x + width, y + height))
                            if not tile.getchannel('A').getbbox():
                                hashes.append(None)
                                views.append(0)
                                continue
                            raw = tile.tobytes()
                            key = (_frame_hash(raw, width, height) if len(raw) <= 16384
                                   else fingerprint(tile), width, height)
                            hashes.append(key)
                            if with_art:
                                state_keys.add(key)
                            if dirs in (4, 8):
                                # Only actual multi-direction source frames
                                # enter the pre-existing encoded-art block.
                                # No 1-dir/per-proof pixels are appended.
                                if key not in offsets:
                                    offsets[key] = len(data)
                                    data.extend(encode_frame(raw))
                                views.append(offsets[key])

                        if len(set(hashes)) != 1:
                            could_be_single = False
                        if dirs not in (4, 8) or len(set(views)) == 1:
                            continue
                        group = tuple(views)
                        if group not in groups:
                            groups[group] = len(data)
                            data.extend(struct.pack(f'<{dirs}I', *views))
                        for key in set(hashes) - {None}:
                            mask = sum(1 << i for i, other in enumerate(hashes) if key == other)
                            # Preserve the established selection policy for
                            # true directional view hints and encoded groups.
                            if key not in hints or hints[key][2].bit_count() > mask.bit_count():
                                hints[key] = (groups[group], dirs, mask)
                    if with_art:
                        if could_be_single:
                            single_candidates.update(state_keys)
                            stats['single_states'] += 1
                        else:
                            directional_or_unknown.update(state_keys)
                            stats['directional_or_unknown_states'] += 1
    finally:
        _frame_hash.cache_clear()
    if not with_art:
        return hints, data
    # An actual alternate can never be both a directional view hint and a
    # positive marker. Aliases with a malformed source also fail closed.
    veto = single_candidates & directional_or_unknown
    singles = single_candidates - directional_or_unknown - hints.keys() if not incomplete else set()
    stats.update(single_candidates=len(single_candidates),
                 alias_veto=len(veto), directional_keys=len(directional_or_unknown),
                 incomplete_sheets=len(incomplete), proven_single=len(singles),
                 directional_groups=len(groups), encoded_frames=len(offsets))
    return hints, data, singles, stats


def compile_views(root, output):
    hints, data, singles, stats = collect_views(root, with_art=True)
    if not hints and not singles:
        raise ValueError(f'No usable DMI frames in {root}')
    with output.open('wb') as stream:
        stream.write(struct.pack('<4sI', b'DMI1', len(hints) + len(singles)))
        for key, w, h in sorted(hints.keys() | singles):
            if (key,w,h) in hints:
                group, dirs, mask = hints[key,w,h]
                stream.write(RECORD.pack(key, group, w, h, dirs, mask, 0))
            else:
                stream.write(RECORD.pack(key, 0, w, h, 0, 0, SINGLE_ART))
        stream.write(data)
    print(f'{len(hints)} directional images, {len(singles)} proven directionless, '
          f'{stats["alias_veto"]} exact-art alias vetoes, '
          f'{output.stat().st_size:,} bytes -> {output}')
    print('DMI source proof:', stats)
    return stats


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-root', type=Path, default=default_assets_root(__file__))
    args = parser.parse_args()
    compile_views(args.assets_root, Path(__file__).with_name('views.generated.bin'))
