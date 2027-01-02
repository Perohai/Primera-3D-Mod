# SPDX-License-Identifier: AGPL-3.0-only
"""Advance expected cut for source-qualified previously rejected IDs only.

No migration permission for any previously admitted geometry. Requires
actual D3D baseline report and pinned immutable receipt hashes. This is
strict QA metadata for *the same* received bytes, never renderer policy.
"""
import argparse
import json
from pathlib import Path
import shutil
from gags_material_matrix import read_manifest,write_json,SHA
from gags_qa import CUTS


def prepare(fixture,review_path,baseline,out):
    original=read_manifest(fixture);review=json.loads(review_path.read_text());before=json.loads(baseline.read_text())
    if review.get('schema')!=1 or review.get('source_sha256')!=original['source_sha256']:
        raise ValueError('review does not bind this exact raw corpus')
    if (before.get('suite')!='d3d9-offscreen-body' or before.get('source_sha256')!=original['source_sha256'] or
            before.get('mannequin_sha256')!=original['mannequin_sha256'] or before.get('defects') or
            set(before['cases'])!=set(original['cases'])):raise ValueError('actual prior native baseline required')
    changes=review['cases']
    if not changes or not set(changes)<=set(original['cases']):raise ValueError('unrecognized cut review IDs')
    for name,change in changes.items():
        c=original['cases'][name]
        if (before['cases'][name]['accepted'] or c['expected_role']!=change['role'] or
                c['expected_cut']!=change['from_cut'] or change['to_cut'] not in CUTS or
                change['to_cut']==change['from_cut'] or not change.get('reason')):raise ValueError('review would alter a previous model or unbound receipt '+name)
        c['expected_cut']=change['to_cut']
    for name,key in [('matrix.gpm','source_sha256'),('mannequin-input.bin','mannequin_sha256')]:
        if SHA((fixture/name).read_bytes())!=original[key]:raise ValueError('immutable receipt bytes changed')
    original['expected_cut_review_sha256']=SHA(review_path.read_bytes())
    out.mkdir(parents=True,exist_ok=False)
    for name in ('matrix.gpm','mannequin-input.bin'):shutil.copyfile(fixture/name,out/name)
    write_json(out/'matrix.json',original)
    print(len(changes),'previously rejected exact receipt cuts advanced; no prior-model migration permission')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('fixture',type=Path);p.add_argument('review',type=Path)
    p.add_argument('baseline',type=Path);p.add_argument('out',type=Path);a=p.parse_args();prepare(a.fixture,a.review,a.baseline,a.out)
