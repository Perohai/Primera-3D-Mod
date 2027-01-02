# SPDX-License-Identifier: AGPL-3.0-only
"""Small independent tests for source-state wardrobe audit bookkeeping."""
from pathlib import Path
from tempfile import TemporaryDirectory
import json
import csv
import unittest
from argparse import Namespace
from contextlib import redirect_stdout
from io import StringIO
from PIL import Image
import wardrobe_qa as qa

def image(*entries):
    raw=bytearray(4096)
    for i,rgba in entries:raw[i*4:i*4+4]=bytes(rgba)
    return bytes(raw)

class WardrobeAuditTests(unittest.TestCase):
    def test_common_rgba_never_keeps_ambiguous_pixel(self):
        a=image((3,(1,2,3,255)),(17,(4,5,6,255)),(31,(1,0,0,128)))
        b=image((3,(1,2,3,255)),(17,(4,5,9,255)),(31,(1,0,0,255)))
        self.assertEqual(qa.common([a,b]),image((3,(1,2,3,255))))
        self.assertEqual(qa.common([a]),a)
        self.assertEqual(qa.common([]),qa.EMPTY)

    def test_layout_preserves_phase_and_direction(self):
        refs=[(s,(0,0,32,32)) for phase in range(3) for s in range(1,5)]
        self.assertEqual(qa.layout(refs),(4,3))
        self.assertEqual(qa.layout([(0,(0,0,32,32))]*2),(1,2))
        self.assertEqual(qa.layout([(s,(0,0,32,32)) for s in range(1,9)]),(8,1))
        with self.assertRaises(ValueError):qa.layout(refs[:-1])

    def test_checked_in_priority_rosters_are_source_metadata_only(self):
        root=Path(__file__).resolve().parent/'tests'
        priority=json.loads((root/'wardrobe_qa_priority.json').read_text(encoding='utf-8'))
        self.assertEqual(priority['source_asset_commit'],qa.PIN)
        self.assertEqual(len(priority['select']),11)
        self.assertEqual(len(priority['outfits']),4)
        risk=json.loads((root/'wardrobe_qa_risk.json').read_text(encoding='utf-8'))
        self.assertEqual(len(risk),457)
        self.assertEqual(len({x['hash'] for x in risk}),95)
        self.assertTrue(all(x['path'].startswith(('icons/','modular_bandastation/')) and len(x['hash'])==16 for x in risk))

    def test_source_evidence_requires_all_eight_angles(self):
        with TemporaryDirectory() as p:
            path=Path(p)/'metrics.tsv'
            fields=('case','elevation','octant','model')
            with path.open('w',newline='') as f:
                w=csv.DictWriter(f,fields,delimiter='\t');w.writeheader()
                for o in range(8):w.writerow({'case':'wardrobe-outer-0-l08-s','elevation':0,'octant':o,'model':1})
            self.assertEqual(len(qa.read_table(path,{'wardrobe-outer-0-l08-s':{}},True)),8)
            with path.open('a') as f:f.write('wardrobe-outer-0-l08-s\t0\t7\t1\n')
            with self.assertRaises(ValueError):qa.read_table(path,{'wardrobe-outer-0-l08-s':{}},True)

    def test_baseline_delta_distinguishes_fallback_from_issue_fix(self):
        def row(case,model,issues):
            return {'case':case,'icon':'x','state':'x','phase':0,'direction':'e','role':'Outer',
                    'model':model,'reason':'Model' if model else 'ExactShell','issues':issues}
        before=[row('x',1,'s:side'),row('y',0,''),row('z',1,'')]
        after=[row('x',1,''),row('y',1,''),row('z',0,'')]
        _,stats=qa.compare_findings(before,after)
        self.assertEqual(dict(stats),{'matched_cases':3,'gained_model_cases':1,'lost_model_cases':1,
            'cleared_issue_cases':1,'new_issue_cases':0})

    def test_strict_exit_status(self):
        self.assertEqual(qa.audit_exit_status(True,0,[]),0)
        self.assertEqual(qa.audit_exit_status(True,0,[1]),1)
        self.assertEqual(qa.audit_exit_status(True,1,[]),1)
        self.assertEqual(qa.audit_exit_status(False,1,[1]),0)

    def _audit_alternate(self, exact, actual, *, model=True, kind='isolated'):
        """Exercise the real audit entry point with controlled TSV evidence.

        A tiny synthetic garment has exact native/side art. The provided
        sidecar can represent an omitted alternate (not an actual GPU run).
        """
        c='wardrobe-uniform-0000000-l08-s'
        native=qa.hash32(image((3,(10,20,30,255))))
        alternate=qa.hash32(image((17,(20,30,40,255))))
        empty=f'{qa.EMPTY_HASH:016x}'
        def evidence(h, common=None):
            return {'exact':h,'common':h if common is None else common,
                    'approved_neutral':None,'same_alpha':True,'eye_opaque':{}}
        expected=[evidence(native),evidence(exact,alternate if exact is None else exact),
                  evidence(native),evidence(native)]
        alias={'icon':'icons/mob/clothing/under/test.dmi','state':'exact_test',
               'phase':0,'direction':0,'dirs':4,'role':'Uniform'}
        roster=[alias] if exact is not None else [alias,{**alias,'state':'alternate_test'}]
        target={'icon':alias['icon'],'state':'exact_test',
                'phase':0,'role':'Uniform','index':8,'native_hash':native,
                'kind':kind,'expected_sides':expected,'alias_roster':roster,
                'cross_role_aliases':[]}
        with TemporaryDirectory() as tmp:
            root=Path(tmp);plan=root/'plan';results=root/'results';report=root/'report'
            batch='batch-0000';p=plan/batch;r=results/batch
            p.mkdir(parents=True);r.mkdir(parents=True)
            payload=p/'mannequin-input.bin'
            payload.write_bytes(b'synthetic analyzer fixture; not native MNQ1')
            (p/'mannequin-input.json').write_text(json.dumps(
                {'input_sha256':qa.file_digest(payload),'cases':[{'id':c,'native_direction':'s','target':target}]}))
            (plan/'plan.json').write_text(json.dumps(
                {'pinned_asset_commit':qa.PIN,'batches':[{'name':batch,'cases':1,'views':8}],
                 'counts':{'native_cases':1,'observer_views':8}}))
            (results/'mode.json').write_text(json.dumps({'mode':'synthetic analyzer regression'}))
            row={'case':c,'native':'s','model':int(model),'reason':qa.REASONS.index('Model' if model else 'ExactShell'),
                 'facing':0,'roles':1<<qa.ROLE_BITS['Uniform'],'raw_hash':native,
                 'row_valid':int(model),'native_mismatch':0,'atlas_s':native,
                 'atlas_n':actual,'atlas_e':native,'atlas_w':native,'faces':24,
                 'geometry_hash':'1234','eye_other':0,'backing_mismatch':0}
            def write(path,records):
                with path.open('w',newline='') as f:
                    wr=csv.DictWriter(f,fieldnames=records[0].keys(),delimiter='\t')
                    wr.writeheader();wr.writerows(records)
            write(r/'wardrobe.tsv',[row])
            write(r/'metrics.tsv',[{'case':c,'elevation':0,'octant':d,'model':int(model),
                                  'actual_facing':0,'visible':1,'pick':int(model)} for d in range(8)])
            with redirect_stdout(StringIO()):
                status=qa.audit(Namespace(plan=plan,results=results,output=report,
                                          strict=True,baseline_results=None))
            data=json.loads((report/'report.json').read_text())
            with (report/'all-cases.csv').open(encoding='utf-8-sig',newline='') as f:
                finding=next(csv.DictReader(f))
            return status,data['counts'],finding

    def test_strict_exact_non_native_material_missing_is_an_issue(self):
        exact=qa.hash32(image((17,(20,30,40,255))))
        empty=f'{qa.EMPTY_HASH:016x}'
        status,counts,row=self._audit_alternate(exact,empty)
        self.assertEqual(status,1,'strict audit must reject loss of known opaque source art')
        self.assertEqual(counts['automated_issue_cases'],1)
        self.assertIn('n:exact_alternate_missing',row['issues'])
        self.assertNotIn('n:safe_omission',row['notes'])

    def test_strict_preserves_exact_blank_unknown_omission_and_fallback(self):
        exact=qa.hash32(image((17,(20,30,40,255))))
        empty=f'{qa.EMPTY_HASH:016x}'
        for h,actual,kind,model,want_note in (
                (exact,exact,'isolated',True,''),
                (empty,empty,'isolated',True,''),
                (None,empty,'isolated',True,'n:safe_omission'),
                (exact,empty,'outfit',True,''),
                (exact,empty,'isolated',False,'')):
            with self.subTest(h=h,actual=actual,kind=kind,model=model):
                status,counts,row=self._audit_alternate(h,actual,kind=kind,model=model)
                self.assertEqual(status,0)
                self.assertEqual(counts['automated_issue_cases'],0)
                self.assertFalse(row['issues'])
                self.assertEqual(row['notes'],want_note)

    def test_paired_source_consensus_exact_and_common(self):
        class Source:
            # Two four-direction states, E exact aliases and distinct S/N.
            def __init__(self):
                self.frames={}
                self.refs={}
                self.im=Image.new('RGBA',(4*32,2*32))
                exact=image((1,(10,20,30,255)))
                s=image((5,(4,6,8,255)),(10,(3,4,5,255)))
                alt=image((5,(4,6,8,255)),(10,(8,9,10,255)))
                n=image((3,(5,6,7,255)));w=image((5,(7,6,5,255)))
                for y,(name,rs) in enumerate((('first',(s,n,exact,w)),('second',(alt,n,exact,w)))):
                    self.refs[name]=[]
                    for d,raw in enumerate(rs):
                        box=(d*32,y*32,(d+1)*32,(y+1)*32)
                        self.im.paste(Image.frombytes('RGBA',(32,32),raw),box[:2])
                        self.refs[name].append((d+1,box))
                self.exact=exact
                self.n=n;self.w=w;self.common_s=image((5,(4,6,8,255)))
            def sheet(self,path):return self.im,self.refs,'x'
        source=Source();icon='icons/mob/clothing/suits/armor.dmi'
        aliases={source.exact:{(icon,'first',0,2,4),(icon,'second',0,2,4)}}
        exp,roster,cross=qa.expected_sides(source,source.exact,2,'Outer',aliases)
        self.assertEqual(len(roster),2)
        self.assertIsNone(exp[0]['exact']);self.assertTrue(exp[0]['same_alpha'])
        self.assertEqual(exp[0]['common'],qa.hash32(source.common_s))
        self.assertEqual(exp[1]['exact'],qa.hash32(source.n))
        self.assertEqual(exp[2]['exact'],qa.hash32(source.exact))
        self.assertEqual(exp[3]['exact'],qa.hash32(source.w))
        self.assertFalse(cross)

if __name__=='__main__':unittest.main()
