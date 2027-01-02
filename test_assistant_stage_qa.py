# SPDX-License-Identifier: AGPL-3.0-only
"""Source fixture and strict analyzer regression tests; no actual render claims."""
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image

import mannequin_qa
import prepare_assistant_stage_qa as qa


class FakePinnedSources:
    """Tiny binary endpoint source stand-in; no external assets or game."""
    def __init__(self, *, bad_mask=False):
        self.bad_mask=bad_mask

    @staticmethod
    def rgba(seed):
        color=hashlib.sha256(seed.encode()).digest()
        raw=bytearray(4096)
        raw[0:4]=color[:3]+bytes([255])
        raw[4:8]=color[3:6]+bytes([255])
        return bytes(raw)

    def tile(self,icon,state,d):
        if icon==qa.MASK_ICON:
            pixels=bytearray(bytes([255])*4096)
            pixels[:4]=bytes(4)
            if self.bad_mask:pixels[7]=127
            raw=bytes(pixels)
        elif state=='nothing' or icon==qa.SLOT_SOURCES['ear'][0] and d==3:
            raw=bytes(4096)
        else:
            raw=self.rgba(f'{icon}:{state}:{d}')
        return Image.frombytes('RGBA',(32,32),raw),hashlib.sha256(icon.encode()).hexdigest()

    def compose(self,icon,config,state,palette):
        return [self.rgba(f'{icon}:{config}:{state}:{palette}:{d}') for d in range(4)],{'state':state,'palette':palette}


def synthetic_plan(src):
    p=json.loads(qa.DEFAULT_PLAN.read_text(encoding='utf-8'))
    for row in p['uniforms']:
        if 'config' in row:
            raw,_=src.compose(row['icon'],row['config'],row['state'],row['palette'])
        else:
            raw=[src.tile(row['icon'],row['state'],d)[0].tobytes() for d in range(4)]
        # Independently fixed mask semantics of this stand-in: first pixel
        # removed, second pixel unchanged, no actual engine mask assertion.
        row['raw_keys']=qa.source_keys(raw)
        row['fitted_keys']=qa.source_keys([bytes(4)+x[4:] for x in raw])
    for row in p['slots'].values():
        if 'config' in row:
            raw,_=src.compose(row['icon'],row['config'],row['state'],row['palette'])
        else:
            raw=[src.tile(row['icon'],row['state'],d)[0].tobytes() for d in range(4)]
        row['keys']=qa.source_keys(raw)
    return p


class AssistantStageTests(unittest.TestCase):
    def test_plan_and_smoke_cover_all_pairs(self):
        plan=json.loads(qa.DEFAULT_PLAN.read_text(encoding='utf-8'))
        uniforms=qa.validate_plan(plan)
        full=qa.matrix(uniforms,False);smoke=qa.matrix(uniforms,True)
        self.assertEqual((len(full),len(smoke)),(1360,272))
        self.assertEqual(len(set(smoke)),272)
        self.assertTrue(set(smoke)<=set(full))
        qa.verify_pairwise(smoke,uniforms)
        self.assertEqual(smoke,qa.matrix(reversed(list(uniforms)),True))
        with self.assertRaisesRegex(ValueError,'coverage'):
            qa.verify_pairwise([row for row in smoke if row[0]!=smoke[0][0]],uniforms)

    def test_source_key_fit_and_blank_contract(self):
        src=FakePinnedSources();plan=synthetic_plan(src)
        records,body=qa.assemble_records(src,plan)
        self.assertEqual(len([x for x in records if x.endswith('-fitted')]),34)
        self.assertEqual(len(body['m']),10);self.assertEqual(len(body['f']),10)
        self.assertEqual(records['ear']['role'],'Headset')
        self.assertFalse(any(records['ear']['raw'][3][3::4]))
        self.assertTrue(all(any(x[3::4]) for x in records['ear']['raw'][:3]))
        self.assertEqual(records['bag_backpack']['role'],'Backpack')
        self.assertTrue(all(not any(x[3::4]) for k in ('id','belt') for x in records[k]['raw']))
        with self.assertRaisesRegex(ValueError,'binary'):
            qa.assemble_records(FakePinnedSources(bad_mask=True),plan)

    def test_fail_closed_plan_source_and_fit_keys(self):
        src=FakePinnedSources();good=synthetic_plan(src)
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);plan_path=root/'plan.json';out=root/'out'
            for variant in ('pin','roster','raw','fitted','bag','headset','blank_id'):
                plan=deepcopy(good)
                if variant=='pin':plan['asset_pin']='0'*40
                elif variant=='roster':plan['uniforms'].pop()
                elif variant=='raw':plan['uniforms'][0]['raw_keys'][0]='0'*16
                elif variant=='fitted':plan['uniforms'][0]['fitted_keys'][2]='0'*16
                elif variant=='bag':plan['slots']['bag_backpack']['keys'][1]='0'*16
                elif variant=='headset':plan['slots']['ear']['keys'][3]='0'*16
                else:plan['slots']['id']['keys'][0]='0'*16
                plan_path.write_text(json.dumps(plan),encoding='utf-8')
                with self.subTest(variant=variant),patch.object(qa,'Sources',return_value=src):
                    with self.assertRaises(ValueError):
                        qa.prepare(root,root,out,plan_path,smoke=True)
                self.assertFalse(out.exists())

    def test_prepare_smoke_binary_and_manifest(self):
        src=FakePinnedSources();plan=synthetic_plan(src)
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);path=root/'plan.json';path.write_text(json.dumps(plan),encoding='utf-8')
            out=root/'fixtures'
            with patch.object(qa,'Sources',return_value=src):
                manifest=qa.prepare(root,root,out,path,smoke=True)
            self.assertEqual(manifest['matrix_mode'],'pairwise-smoke')
            self.assertEqual((len(manifest['cases']),manifest['view_count']),(272,2176))
            self.assertEqual(manifest['source_plan_sha256'],hashlib.sha256(path.read_bytes()).hexdigest())
            binary=memoryview((out/'mannequin-input.bin').read_bytes())
            self.assertEqual(qa.SHA(binary),manifest['input_sha256'])
            self.assertEqual(struct.unpack_from('<4sI',binary,0),(b'MNQ1',272))
            offset=8;names=set()
            for case in manifest['cases']:
                length,d,elev,required,count=struct.unpack_from('<HBBBB',binary,offset);offset+=6
                name=bytes(binary[offset:offset+length]).decode();offset+=length
                self.assertEqual(name,case['id']);self.assertNotIn(name,names);names.add(name)
                self.assertEqual((elev,required,case['policy'],case['require_model']),(1,1,'outfit',True))
                self.assertEqual(qa.DIRECTIONS[d],case['native_direction'])
                self.assertEqual(count,len(case['layers']))
                roles={layer['role'] for layer in case['layers']}
                self.assertTrue({'Uniform','Backpack','Shoes','Body'}<=roles)
                self.assertEqual('Headset' in roles,d!=3)
                blanks={x['slot'] for x in case['omitted_blank']}
                self.assertTrue({'id','belt'}<=blanks)
                self.assertEqual('ear' in blanks,d==3)
                self.assertEqual([x['layer'] for x in case['layers']],
                                 sorted(x['layer'] for x in case['layers']))
                for rec in case['layers']:
                    w,h,tint,key=struct.unpack_from('<HHIQ',binary,offset);offset+=16
                    raw=bytes(binary[offset:offset+w*h*4]);offset+=w*h*4
                    self.assertEqual((w,h,tint,key),(32,32,int(rec['tint'],16),int(rec['hash'],16)))
                    self.assertEqual(qa.raw_hash(raw),key)
                    self.assertTrue(any(raw[3::4]))
            self.assertEqual(offset,len(binary))
            with self.assertRaisesRegex(FileExistsError,'Fresh output'):
                qa.prepare(root,root,out,path,smoke=True)

    def test_outfit_mode_requires_roles_and_never_invents_blank_headset(self):
        case={'id':'source-test','fixture':'source-test','native_direction':'s','elevations':1,
              'policy':'outfit','require_model':True,'assistant_stage':True,
              'layers':[{'role':x} for x in ('Body','Uniform','Shoes','Backpack','Headset')],
              'omitted_blank':[]}
        roles=sum(1<<mannequin_qa.ROLE_BITS[x['role']] for x in case['layers'])
        def views():
            return {(case['id'],0,d):{'model':1,'reason':0,'actual_facing':0,
                'roles':roles,'require_model':1,'pick':1,'visible':10,'octant':d,'regions':126,'native':0}
                    for d in range(8)}
        cfg={};expected={case['id']:case}
        report=mannequin_qa.audit(cfg,expected,views());self.assertFalse(report['defects']);self.assertEqual(report['counts']['outfit_accepted_cases'],1)
        rows=views();rows[case['id'],0,4]['roles'] &= ~(1<<mannequin_qa.ROLE_BITS['Headset'])
        self.assertTrue(any('Headset' in x['issue'] for x in mannequin_qa.audit(cfg,expected,rows)['defects']))
        rows=views();rows[case['id'],0,1]['require_model']=0
        report=mannequin_qa.audit(cfg,expected,rows);self.assertTrue(any('flag changed' in x['issue'] for x in report['defects']));self.assertFalse(report['counts'].get('outfit_accepted_cases',0))
        rows=views();rows[case['id'],0,2]['native']=1;rows[case['id'],0,3]['regions']=62
        report=mannequin_qa.audit(cfg,expected,rows);self.assertTrue(any('direction mismatch' in x['issue'] for x in report['defects']));self.assertTrue(any('body geometry missing' in x['issue'] for x in report['defects']));self.assertFalse(report['counts'].get('outfit_accepted_cases',0))
        # Even if stale roles/geometry survive in metrics, one failed view
        # cannot be counted as a passing outfit.
        for bad,msg in (({'pick':0},'center pick failed'),({'model':0},'retain model/native facing'),
                        ({'actual_facing':1},'retain model/native facing'),
                        ({'regions':254},'body geometry missing or extra'),
                        ({'visible':0},'rendered view is blank')):
            rows=views();rows[case['id'],0,5].update(bad)
            report=mannequin_qa.audit(cfg,expected,rows)
            self.assertTrue(any(msg in x['issue'] for x in report['defects']))
            self.assertFalse(report['counts'].get('outfit_accepted_cases',0))
        case['native_direction']='w';case['layers'].pop();case['omitted_blank']=[{'slot':'ear','role':'Headset'}]
        rows=views()
        for r in rows.values():r.update(actual_facing=3,native=3)
        self.assertTrue(any('invented' in x['issue'] for x in mannequin_qa.audit(cfg,expected,rows)['defects']))
        for r in rows.values():r['roles'] &= ~(1<<mannequin_qa.ROLE_BITS['Headset'])
        self.assertFalse(mannequin_qa.audit(cfg,expected,rows)['defects'])
        for r in rows.values():r.update(model=0,reason=20,roles=0)
        self.assertTrue(any('required known' in x['issue'] for x in mannequin_qa.audit(cfg,expected,rows)['defects']))


if __name__=='__main__':
    unittest.main()
