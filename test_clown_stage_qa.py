# SPDX-License-Identifier: AGPL-3.0-only
import copy,json,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
import mannequin_qa as qa
import prepare_clown_stage_qa as c

class ClownQA(unittest.TestCase):
    def setUp(self):self.plan=json.loads(c.DEFAULT_PLAN.read_text())
    def test_roster_full_and_smoke(self):
        c.validate_plan(self.plan)
        full=c.matrix();smoke=c.matrix(True);c.verify_coverage(full,False);c.verify_coverage(smoke,True)
        self.assertEqual((len(full),len(smoke)),(896,224));self.assertEqual(sum(r[0]=='clown' for r in smoke),128);self.assertTrue(set(smoke)<=set(full))
    def test_duplicate_uniform_rejected(self):
        self.plan['uniforms'][1]=self.plan['uniforms'][0]
        with self.assertRaises(ValueError):c.validate_plan(self.plan)
    def test_held_mask_cannot_admit(self):
        self.plan['mask_styles']['sexyclown']['runtime_gate']='required_core'
        with self.assertRaises(ValueError):c.validate_plan(self.plan)
    def test_source_role_allowlist(self):
        self.plan['slots']['ear']['state']='srv_headset_left'
        with self.assertRaises(ValueError):c.validate_plan(self.plan)
    def test_forbidden_blank_source(self):
        self.plan['slots']['ear']['keys'][3]='1'*16
        with self.assertRaises(ValueError):c.validate_plan(self.plan)
    def test_exact_frame_hash(self):
        f=bytes([1,2,3,255])*1024;r={'icon':'x','state':'x','keys':c.source_keys([f]*4),'sha256':[c.SHA(f)]*4};c.require_exact([f]*4,r)
        r['sha256'][0]='0'*64
        with self.assertRaises(ValueError):c.require_exact([f]*4,r)
    def test_fresh_output(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)
            with self.assertRaises(FileExistsError):c.prepare(p,p,p)
    def synthetic(self,mode,side):
        name='clown-test';masked=mode=='mask';native='snew'.index(side);roles={'Body','Uniform','Shoes','Backpack'}
        if masked:roles.add('Mask')
        elif side!='w':roles.add('Headset')
        desc={'id':name,'fixture':'clown-clown','clown_stage':True,'require_model':True,'native_direction':side,'policy':'outfit','elevations':1,'mask_on':masked,'layers':[{'role':r,'icon':'fixture','state':'source','phase':0,'slot':'mask' if r=='Mask' else 'body'} for r in roles],'hidden_source_slots':[{'role':'Headset','slot':'ear'}] if masked else [],'removed_slots':[] if masked else ['mask'],'omitted_blank':[]}
        metrics={k:0 for k in ('red','red_largest','blue','blue_largest','green','green_largest','green_top','green_bottom','cyan','cyan_top','cyan_bottom','bbox_top','bbox_bottom')}
        rows={(name,0,o):dict(metrics,native=native,elevation=0,octant=o,model=1,reason=0,actual_facing=native,regions=126,roles=sum(1<<qa.ROLE_BITS[r] for r in roles),require_model=1,pick=1,visible=2500) for o in range(8)}
        return name,desc,rows
    def audit(self,name,desc,rows):return qa.audit({}, {name:desc},rows)
    def test_mask_ear_controls(self):
        for mode in ('mask','no-mask'):
            for side in 'snew':
                with self.subTest(mode=mode,side=side):
                    name,d,r=self.synthetic(mode,side);a=self.audit(name,d,r);self.assertFalse(a['defects']);self.assertEqual(a['counts']['clown_accepted_cases'],1)
    def test_stale_view_fail(self):
        for field,value in [('model',0),('reason',20),('native',1),('actual_facing',1),('regions',127),('visible',0),('pick',0),('require_model',0)]:
            with self.subTest(field=field):
                n,d,r=self.synthetic('mask','s');r[n,0,7][field]=value;a=self.audit(n,d,r);self.assertTrue(a['defects']);self.assertFalse(a['counts'].get('clown_accepted_cases'));self.assertFalse(a['counts'].get('outfit_accepted_cases'))
    def test_headset_not_invented(self):
        for mode,side in [('mask','s'),('no-mask','w')]:
            n,d,r=self.synthetic(mode,side);r[n,0,7]['roles']|=1<<qa.ROLE_BITS['Headset'];a=self.audit(n,d,r);self.assertTrue(a['defects']);self.assertFalse(a['counts'].get('clown_accepted_cases'))
    def test_mask_not_invented(self):
        n,d,r=self.synthetic('no-mask','n');r[n,0,4]['roles']|=1<<qa.ROLE_BITS['Mask'];a=self.audit(n,d,r);self.assertTrue(a['defects']);self.assertFalse(a['counts'].get('clown_accepted_cases'))
    def test_missing_mask_and_body(self):
        for role in ('Mask','Body','Backpack'):
            n,d,r=self.synthetic('mask','s');r[n,0,4]['roles']&=~(1<<qa.ROLE_BITS[role]);a=self.audit(n,d,r);self.assertTrue(a['defects']);self.assertFalse(a['counts'].get('clown_accepted_cases'))

if __name__=='__main__':unittest.main()
