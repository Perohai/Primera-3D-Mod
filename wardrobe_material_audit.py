# SPDX-License-Identifier: AGPL-3.0-only
"""Offline source audit for ambiguous wardrobe rows; never selects an atlas or changes rendering.

Compare all byte-identical incoming tiles at the same native cardinal, including
single-direction/unknown-role matches. Retain the role-restricted projection only
as a diagnostic counterfactual. No source artwork is emitted.
"""
import argparse
import csv
import hashlib
import json
from collections import Counter, defaultdict
from pathlib import Path
import subprocess

from wardrobe_qa import (DIRECTIONS, PIN, Sources, candidate_proof, global_aliases,
                         hash32, pinned_frame, semantic)

ROOTS = ('icons', 'modular_bandastation')


def verify_corpus(root, repo):
    """A partial sparse checkout or changed *nonmatching* sprite must not prove exclusivity."""
    listing = subprocess.check_output(
        ['git', '-C', str(repo), 'ls-tree', '-rz', '--full-tree', PIN, '--', *ROOTS])
    pinned = {}
    for record in listing.split(b'\0'):
        if not record:
            continue
        meta, name = record.split(b'\t', 1)
        path = name.decode('utf-8')
        if not path.endswith('.dmi'):
            continue
        mode, kind, oid = meta.split(b' ')
        if mode not in (b'100644', b'100755') or kind != b'blob' or len(oid) != 40:
            raise ValueError(f'Unsupported DMI Git entry: {path}')
        pinned[path] = oid.decode('ascii')
    if not pinned:
        raise ValueError('Pinned DMI inventory is empty')
    local = {p.relative_to(root).as_posix() for r in ROOTS for p in (root / r).rglob('*.dmi')}
    if local != set(pinned):
        raise ValueError(f'DMI inventory differs: missing={sorted(pinned.keys()-local)[:5]}, '
                         f'extra={sorted(local-pinned.keys())[:5]}')
    for path, expected in pinned.items():
        file = root / path
        if file.is_symlink() or not file.is_file() or not file.resolve().is_relative_to(root.resolve()):
            raise ValueError(f'Not a local pinned DMI: {path}')
        data = file.read_bytes()
        # The normal Git object ID verifies the complete source file, including DMI metadata.
        if hashlib.sha1(f'blob {len(data)}\0'.encode('ascii') + data).hexdigest() != expected:
            raise ValueError(f'DMI does not match pinned bytes: {path}')
    return len(pinned)


def split_pixels(options, palette):
    """Partition 1024 normalized RGBA texels; alpha *values*, not just occupancy, must agree."""
    variants = tuple(dict.fromkeys(options))
    if not variants or any(len(frame) != 4096 for frame in variants):
        raise ValueError('Expected at least one complete 32x32 RGBA tile')
    exact_clear = exact_ink = rgb_only = alpha_unknown = 0
    palette_all = palette_some = palette_none = 0
    for i in range(0, 4096, 4):
        pixels = {f[i:i+4] for f in variants}
        if len(pixels) == 1:
            if next(iter(pixels))[3]:
                exact_ink += 1
            else:
                exact_clear += 1
        elif len({p[3] for p in pixels}) > 1:
            alpha_unknown += 1
        else:
            rgb_only += 1
            known = [p[:3] in palette for p in pixels]
            if all(known):
                palette_all += 1
            elif any(known):
                palette_some += 1
            else:
                palette_none += 1
    return dict(alternatives=len(variants), exact_visible=exact_ink, exact_clear=exact_clear,
                same_alpha_different_rgb=rgb_only, uncertain_alpha=alpha_unknown,
                rgb_options_all_observed=palette_all, rgb_options_some_observed=palette_some,
                rgb_options_none_observed=palette_none)


def analyze_key(raw, native, role, roster):
    if not roster or any(alts[native] != raw for _, alts in roster):
        raise ValueError('Missing exact incoming source')
    matching = [alts for info, alts in roster if info['role'] == role]
    if not matching:
        raise ValueError('No same-role source for target')
    palette = {raw[i:i+3] for i in range(0, 4096, 4) if raw[i+3]}
    sides = {}
    for d, name in enumerate(DIRECTIONS):
        all_sides = [alts[d] for _, alts in roster]
        same_role = {alts[d] for alts in matching}
        partition = split_pixels(all_sides, palette)
        # Never use the role-only result as evidence to admit a side at runtime.
        sides[name] = {**partition, 'role_only_alternatives':len(same_role)}
    return dict(alias_count=len(roster), cross_role_alias_count=len(roster)-len(matching),
                alias_roster=[info for info, _ in roster], sides=sides,
                alpha_ambiguity=any(s['uncertain_alpha'] for s in sides.values()),
                rgb_only_ambiguity=any(not s['uncertain_alpha'] and s['same_alpha_different_rgb']
                                       for s in sides.values()))


def issue_sides(value):
    suffix = ':unproven_alternate_or_side_texture'
    return [s[:1] for s in value.split(';') if s.endswith(suffix) and s[:1] in DIRECTIONS]


def run(assets, repo, csv_path):
    root = assets.resolve()
    sheet_count = verify_corpus(root, repo)
    source = Sources(root, repo)
    with csv_path.open(encoding='utf-8-sig', newline='') as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise ValueError('Empty audit shortlist')
    groups = defaultdict(list)
    raw_by_key = {}
    for row in rows:
        file, state, phase, role = row['icon'], row['state'], int(row['phase']), row['role']
        if phase < 0 or semantic(file, state)[0] != role:
            raise ValueError(f'Bad source role or phase: {file}::{state}')
        d = DIRECTIONS.index(row['direction'])
        _, raw, _, _, _ = pinned_frame(source, file, state, phase, d)
        key = (row['raw_hash'], d, role)
        if not any(raw[3::4]) or hash32(raw) != key[0] or raw_by_key.setdefault(key, raw) != raw:
            raise ValueError(f'Raw hash/source mismatch: {file}::{state}:{phase}:{d}')
        groups[key].append(row)

    aliases, scan = global_aliases(source, set(raw_by_key.values()))
    checks = Counter()
    mismatches = []
    results = []
    unmarked = []
    for key, records in sorted(groups.items()):
        h, d, role = key
        raw = raw_by_key[key]
        roster, _ = candidate_proof(source, raw, d, role, aliases)
        result = analyze_key(raw, d, role, roster)
        mode = 'alpha_changes' if result['alpha_ambiguity'] else (
            'only_rgb_changes' if result['rgb_only_ambiguity'] else 'identical')
        checks[mode] += 1
        results.append(dict(raw_hash=h, direction=DIRECTIONS[d], role=role, rows=len(records),
                            classification=mode, **result))
        for row in records:
            for field in ('alias_count','cross_role_alias_count','alpha_ambiguity','rgb_only_ambiguity'):
                if int(row[field]) != result[field]:
                    mismatches.append(dict(raw_hash=h, direction=DIRECTIONS[d], source=row['icon'],
                        state=row['state'], phase=row['phase'], field=field, csv=row[field], source_value=result[field]))
            if row['status']=='model' and not row['borrowed_sides'] and row['issues']:
                sides = issue_sides(row['issues'])
                unmarked.append(dict(icon=row['icon'], state=row['state'], phase=row['phase'],
                    direction=DIRECTIONS[d], role=role, raw_hash=h, flagged_sides=';'.join(sides),
                    same_role_candidates=result['alias_count']-result['cross_role_alias_count'],
                    cross_role_candidates=result['cross_role_alias_count'],
                    only_cross_role_disagrees=';'.join(s for s in sides
                        if result['sides'][s]['alternatives'] > 1 and result['sides'][s]['role_only_alternatives']==1)))
    summary = dict(source_asset_commit=PIN, shortlist_sha256=hashlib.sha256(csv_path.read_bytes()).hexdigest(),
                   verified_dmi_files=sheet_count, scanned_frames=scan['source_frames'], rows=len(rows),
                   groups=len(groups), groups_by_evidence=dict(checks),
                   unmarked_model_issue_rows=len(unmarked), csv_source_mismatches=len(mismatches),
                   mode='source_evidence_only_no_render')
    return summary, results, unmarked, mismatches


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('assets', type=Path)
    p.add_argument('repo', type=Path, help='Git repo containing the pinned Primera commit')
    p.add_argument('output', type=Path, help='New directory for metadata only')
    p.add_argument('--shortlist', type=Path,
                   default=Path(__file__).resolve().parent/'docs'/'WARDROBE_AUDIT.csv')
    args = p.parse_args(argv)
    if args.output.exists():
        p.error('output already exists; use a fresh directory')
    summary, groups, unmarked, mismatches = run(args.assets, args.repo, args.shortlist)
    args.output.mkdir(parents=True, exist_ok=False)
    for filename, data in [('summary.json',summary), ('groups.json',groups), ('mismatches.json',mismatches)]:
        (args.output/filename).write_text(json.dumps(data, indent=2, ensure_ascii=False)+'\n', encoding='utf-8')
    fields=('icon','state','phase','direction','role','raw_hash','flagged_sides','same_role_candidates',
            'cross_role_candidates','only_cross_role_disagrees')
    with (args.output/'unmarked.csv').open('w', encoding='utf-8', newline='') as f:
        w=csv.DictWriter(f, fields); w.writeheader(); w.writerows(unmarked)
    print(json.dumps(summary, indent=2))
    return int(bool(mismatches))


if __name__ == '__main__':
    raise SystemExit(main())
