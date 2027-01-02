# SPDX-License-Identifier: AGPL-3.0-only
"""Re-decode every non-structural historical Headwear fallback against one
complete pinned source inventory. This is source triage, not a fresh render.

Usage: python check_headwear_coverage_sources.py <pinned-assets> <archive> --output <fresh.json>
Also writes a same-stem CSV with exact input IDs, classifications and spans.
No BYOND/game/server or source mutation.
"""
import argparse
import hashlib
from collections import Counter, defaultdict
from pathlib import Path
import csv,json
import wardrobe_qa as w
from compile_character_layers import verified_backpack_corpus
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('assets',type=Path)
parser.add_argument('archive',type=Path)
parser.add_argument('--output',type=Path,required=True)
args=parser.parse_args()
ROOT=args.assets.resolve();ARCH=args.archive.resolve()
assert verified_backpack_corpus(ROOT)
src=w.Sources(ROOT,ROOT)
with (ARCH/'layers.csv').open(encoding='utf-8-sig',newline='') as f:rows=list(csv.DictReader(f))
q=[r for r in rows if r['role']=='Headwear' and r['status']=='fallback']
assert len(q)==1075
nonstruct={}
errors={}
for r in q:
 if r['reason']=='Structural':
  assert r['state']=='', 'unexpected non-empty structural name'
  continue
 try:
  d='snew'.index(r['direction'])
  _,raw,_,_,_=w.pinned_frame(src,r['icon'],r['state'],int(r['phase']),d)
  assert w.hash32(raw)==r['raw_hash']
  nonstruct[r['case']]=raw
 except (ValueError,KeyError,AssertionError) as e:errors[r['case']]=str(e)[:150]
print('resolved',len(nonstruct),'errors',len(errors),flush=True)
assert not errors, 'original source identity did not reproduce'
aliases,counts=w.global_aliases(src,set(nonstruct.values()))
print('global source scan',counts,flush=True)
records=[]
for r in q:
 case=r['case'];row={k:r[k] for k in ('case','icon','state','phase','direction','raw_hash','reason','dev_gate','alias_count','cross_role_alias_count','alpha_ambiguity','rgb_only_ambiguity')}
 if case not in nonstruct:
  row.update(disposition='structural_unnamed_state' if r['reason']=='Structural' else 'source_reader_mismatch',candidate_count=0,alias_role_conflicts='not_verified')
  records.append(row);continue
 raw=nonstruct[case];d='snew'.index(r['direction']);roster,cross=w.candidate_proof(src,raw,d,'Headwear',aliases)
 assert roster
 all_views=[a for _,a in roster]
 def spans(frames):
  ps=[]
  for side,a in enumerate(frames):
   for y in range(32):
    xs=[x for x in range(32) if a[(32*y+x)*4+3]>8]
    if xs:ps.append((y,min(xs),max(xs)))
  return min(y for y,*_ in ps),max(y for y,*_ in ps)+1,max(hi-lo+1 for y,lo,hi in ps)
 span=spans(all_views[0]);alpha=[len({f[s][3::4] for f in all_views}) for s in range(4)]
 rgba=[len({f[s] for f in all_views}) for s in range(4)]
 all_alias=sorted(aliases[raw]);all_cross=[a for a in all_alias if w.semantic(a[0],a[1])[0]!='Headwear']
 if cross:
  category='role_conflict_same_cardinal'
 elif any(info['dirs']==8 for info,_ in roster):
  category='unsupported_dirs8'
 elif all_alias and all_cross:
  category='other_cardinal_role_conflict'
 elif max(alpha)>1:
  category='hidden_alpha_ambiguous'
 elif max(rgba)>1:
  category='hidden_rgb_ambiguous'
 elif span[0]>=12 or span[1]>17 or span[2]>22:
  category='exact_source_profile_outside'
 elif r['dev_gate']=='ShellProfile':
  category='profile_needs_current_atlas_replay'
 else:
  category='exact_source_replay_candidate'
 row.update(disposition=category,candidate_count=len(roster),alias_role_conflicts=len(cross),global_alias_count=len(all_alias),global_role_conflicts=len(all_cross),candidate_dir_counts=';'.join(map(str,sorted({a['dirs'] for a,_ in roster}))),
            hidden_rgba_alternatives=';'.join(map(str,rgba)),hidden_alpha_alternatives=';'.join(map(str,alpha)),top=span[0],bottom_exclusive=span[1],max_width=span[2],
            source_candidates=[info for info,_ in roster],
            span_scope='all_source_exact' if max(rgba)==1 else 'representative_only')
 records.append(row)
print('disposition',Counter(r['disposition'] for r in records),flush=True)
by=defaultdict(Counter)
for r in records:by[r['disposition']][r['icon']]+=1
for cat,v in by.items():print(cat,v.most_common(14),flush=True)
expected={
 'role_conflict_same_cardinal':421,'hidden_rgb_ambiguous':228,
 'hidden_alpha_ambiguous':114,'structural_unnamed_state':112,
 'exact_source_profile_outside':200}
assert Counter(r['disposition'] for r in records)==Counter(expected)
report={'archive_sha256':hashlib.sha256((ARCH/'layers.csv').read_bytes()).hexdigest(),
        'asset_pin':'756b2da5568a2cc42aa68a8c1c3b505f83e68a93',
        'scope':'Historical fallback IDs re-decoded against source. No new render status measured.',
        'scan':counts,'rows':records,'reader_mismatch':errors}
csv_out=args.output.with_suffix('.csv')
if args.output.exists() or csv_out.exists():raise FileExistsError('Use fresh outputs')
with args.output.open('x',encoding='utf-8') as f:json.dump(report,f,indent=2,ensure_ascii=False)
columns=sorted({k for r in records for k in r if k!='source_candidates'})
with csv_out.open('x',encoding='utf-8',newline='') as f:
 writer=csv.DictWriter(f,fieldnames=columns,extrasaction='ignore')
 writer.writeheader();writer.writerows(records)
