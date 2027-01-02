# SPDX-License-Identifier: AGPL-3.0-only
"""Verify/collate actual offscreen mannequin output and compare same inputs.

Each expected native case must have all 8 distinct observer octants per
requested elevation. Source-level registration, model admission and visible
geometry are separate counts. No screenshot from a live game is implied.
"""
import argparse
from collections import Counter, defaultdict
import csv
import hashlib
from io import BytesIO
import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFile, ImageFont

CELL_W, CELL_H = 160, 204
ROLE_BITS = {'Body':1,'Detail':2,'Uniform':3,'Outer':4,'Shoes':5,'Gloves':6,
             'Headwear':7,'Overlay':8,'Hair':9,'FacialHair':10,'Eyes':11,'Lips':12,'Control':13,
             'Backpack':14,'Headset':15,'Mask':16}
ANGLES = ('S 0 deg','SE 45 deg','E 90 deg','NE 135 deg','N 180 deg','NW 225 deg','W 270 deg','SW 315 deg')
NATIVE_ORDER = {'s':0,'n':4,'e':2,'w':6}
REASONS = ['Model','Disabled','ViewerAmbiguous','OtherPlane','NoChest','Anchor','Pose','LayerLimit',
           'MissingTexture','Matrix','Structural','Dimensions','Alpha','Offset','UnknownArt','Facing','Atlas',
           'Upload','CacheLimit','Bounds','ExactShell','PresetProof','GarmentView']

def rendered_sheet(results,case):
    """QA storage can archive a completed actual BMP as lossless PNG.
    The manifest still requires the same case and original dimensions.
    """
    path=results/(case+'.bmp')
    if not path.is_file():path=results/'lossless-archive'/(case+'.png')
    return path

def load_results(manifest, results):
    data=manifest.parent/'mannequin-input.bin'
    config=json.loads(manifest.read_text(encoding='utf-8'))
    if hashlib.sha256(data.read_bytes()).hexdigest()!=config['input_sha256']:
        raise ValueError('Input binary does not match manifest SHA256')
    expected={c['id']:c for c in config['cases']}
    if len(expected)!=len(config['cases']):raise ValueError('Duplicate IDs')
    rows={}
    with (results/'metrics.tsv').open(newline='',encoding='utf-8') as stream:
        for row in csv.DictReader(stream,delimiter='\t'):
            case=row.pop('case')
            row={k:int(v) for k,v in row.items()}
            key=case,row['elevation'],row['octant']
            if case not in expected or key in rows:raise ValueError(f'Unknown/duplicate camera sample {key}')
            rows[key]=row
    keys={(case,e,s) for case,desc in expected.items()
          for e in range(desc['elevations']) for s in range(8)}
    if set(rows)!=keys:
        raise ValueError(f'Missing/extra camera samples: {len(keys-set(rows))}/{len(set(rows)-keys)}')
    if len(keys)!=config['view_count']:raise ValueError('Manifest camera count inconsistent')
    if ImageFile.LOAD_TRUNCATED_IMAGES:
        raise ValueError('Relaxed truncated image decoding cannot validate QA captures')
    for case,desc in expected.items():
        raw=rendered_sheet(results,case)
        if not raw.is_file():raise ValueError('Missing actual rendered sheet: '+case)
        try:
            # Image.open() is lazy: a half-written BMP or PNG with a missing
            # IEND may still have the exact header dimensions. Verify structure
            # (PNG chunks) and decode all pixels (BMP), even for --no-sheets.
            # Use one byte snapshot for both checks: verify() closes its file.
            encoded=raw.read_bytes()
            with Image.open(BytesIO(encoded)) as pic:
                if pic.size!=(CELL_W*8,CELL_H*desc['elevations']):raise ValueError('Invalid sheet dimensions: '+case)
                if pic.format!={'bmp':'BMP','png':'PNG'}[raw.suffix[1:]]:raise ValueError('Invalid sheet format: '+case)
                pic.verify()
            with Image.open(BytesIO(encoded)) as pic:
                pic.load()
        except (OSError,SyntaxError) as exc:
            raise ValueError('Invalid or incomplete rendered sheet: '+case) from exc
    return config,expected,rows

def audit(config,expected,rows):
    defects=[]; unsupported=[]; profile=[]; counts=Counter()
    def defect(case,angle,text):defects.append({'case':case,'angle':angle,'issue':text})
    for case,desc in expected.items():
        views=[rows[case,e,s] for e in range(desc['elevations']) for s in range(8)]
        model=views[0]['model']
        counts['native_cases']+=1;counts['native_model_cases']+=bool(model);counts['fallback_cases']+=not model
        counts['camera_views']+=len(views);counts['model_camera_views']+=sum(v['model'] for v in views)
        counts['model_opaque_center_picks']+=sum(v['pick'] for v in views if v['model'])
        for v in views:
            if v['model']!=model or v['actual_facing']!=views[0]['actual_facing']:
                defect(case,v['octant'],'camera changed model admission or native facing')
            if not v['visible']:defect(case,v['octant'],'blank rendered image')
        if not model:
            n=views[0]['reason'];unsupported.append({'case':case,'reason':REASONS[n] if n<len(REASONS) else str(n)})
            required=desc['require_model'] or desc['fixture'] in (
                'bare-m','bare-f','diagnostic-arms','captain','labcoat','gas-mask')
            if desc['fixture'] in ('security-visor','safeguard-mod-sealed','safeguard-mod-open','safeguard-sealed-tint') and views[0]['reason']==20:
                required=False # exact unknown adaptive shell is explicitly native; no false profile claim
            if desc['fixture'] in ('security-mod-sealed','security-mod-open','security-sealed-tint'):
                # Native N helmet is an exact sealed/open alias. Do not require
                # a reconstructed 3D visor when its observed source cannot
                # establish that visor. Other exact cardinals are required.
                required=desc['native_direction']!='n'
            if required: defect(case,-1,'required known body/garment fixture fell back')
        elif views[0]['actual_facing'] != 'snew'.index(desc['native_direction']):
            defect(case,-1,'native actor facing was not retained')
        if desc['policy'] in ('profile','custom'):
            target=desc['layers'][-1]
            # Body ordering can place a new control before helmet, etc.; the
            # profile case has the one submitted nonbody/non-eye garment.
            target=next((l for l in desc['layers'] if l['role'] not in ('Body','Eyes')),target)
            role=target['role']
            visible_target=role not in ('Body','Eyes')
            if not visible_target:
                target=next((l for l in desc.get('omitted_blank',[]) if l['role'] not in ('Body','Eyes')),target)
                role=target['role']
            blank_expected=(desc['policy']=='custom' and not visible_target and role not in ('Body','Eyes'))
            if blank_expected:
                if not model or (role in ROLE_BITS and views[0]['roles']&(1<<ROLE_BITS[role])):
                    defect(case,-1,'blank received garment was invented or base mannequin lost')
                counts['custom_blank_views']+=1
                continue
            accepted=bool(visible_target and model and role in ROLE_BITS and views[0]['roles']&(1<<ROLE_BITS[role]))
            profile.append({'case':case,'icon':target['icon'],'state':target['state'],'phase':target['phase'],
                            'role':role,'accepted':accepted,'reason':REASONS[views[0]['reason']] if views[0]['reason']<len(REASONS) else 'unknown'})
            if not accepted:
                counts[desc['policy']+'_unaccepted_cases']+=1
                if desc['policy']=='custom':
                    defect(case,-1,'requested worn source state not admitted with matching model role')
            else:counts[desc['policy']+'_accepted_cases']+=1
        if desc['policy']=='outfit':
            visible_roles={l['role'] for l in desc['layers']} - {'Body','Eyes','Detail','Overlay'}
            missing=sorted(r for r in visible_roles if r not in ROLE_BITS or
                           any(not v['roles']&(1<<ROLE_BITS[r]) for v in views))
            accepted=bool(model and not missing)
            if not accepted:
                defect(case,-1,f'combined native outfit not admitted with modeled roles {missing}')
            if desc.get('assistant_stage'):
                for v in views:
                    if v['require_model']!=1 or not desc['require_model']:
                        accepted=False
                        defect(case,v['octant'],'Assistant required-model fixture flag changed')
                    native='snew'.index(desc['native_direction'])
                    if v['native']!=native:
                        accepted=False
                        defect(case,v['octant'],'Assistant native input direction mismatch')
                    if v['model']!=1 or v['actual_facing']!=native:
                        accepted=False
                        defect(case,v['octant'],'Assistant view did not retain model/native facing')
                    if v['visible']<=0:
                        accepted=False
                        defect(case,v['octant'],'Assistant rendered view is blank')
                    if v['regions']!=0x7e or not v['roles']&(1<<ROLE_BITS['Body']):
                        accepted=False
                        defect(case,v['octant'],'Assistant full known native body geometry missing or extra')
                    # Stock offscreen capture's center ray checks the original
                    # actor Cid, tile/texture bounds and native opaque alpha.
                    # This is a center-pick gate, not arbitrary accessory,
                    # room-occlusion or live in-game click coverage.
                    if v['pick']!=1:
                        accepted=False
                        defect(case,v['octant'],'Assistant opaque center pick failed')
                    # A wholly absent received right headset cannot be added
                    # by camera reconstruction. ID/PDA bases are excluded
                    # from geometry; their dynamic overlays are out of scope.
                    if ('Headset' not in visible_roles and
                            any(l.get('role')=='Headset' for l in desc.get('omitted_blank',[])) and
                            v['roles']&(1<<ROLE_BITS['Headset'])):
                        accepted=False
                        defect(case,v['octant'],'blank received headset was invented')
            if desc.get('clown_stage'):
                native='snew'.index(desc['native_direction'])
                masked=desc.get('mask_on')
                source_mask='Mask' in visible_roles
                source_ear='Headset' in visible_roles
                if (not isinstance(masked,bool) or source_mask!=masked or
                    source_ear!=(not masked and native!=3) or
                    not {'Uniform','Shoes','Backpack'}<=visible_roles or
                    (masked and not any(x.get('role')=='Headset' for x in desc.get('hidden_source_slots',[]))) or
                    (not masked and 'mask' not in desc.get('removed_slots',[]))):
                    accepted=False
                    defect(case,-1,'Clown declared visible mask/headset/source roles inconsistent')
                for v in views:
                    if not desc['require_model'] or v['require_model']!=1 or v['model']!=1 or v['reason']!=0:
                        accepted=False
                        defect(case,v['octant'],'Clown required known model admission failed')
                    if v['native']!=native or v['actual_facing']!=native:
                        accepted=False
                        defect(case,v['octant'],'Clown did not retain exact native input direction')
                    if v['regions']!=0x7e or not v['roles']&(1<<ROLE_BITS['Body']) or v['visible']<=0:
                        accepted=False
                        defect(case,v['octant'],'Clown full known body/visible render missing')
                    if v['pick']!=1:
                        accepted=False
                        defect(case,v['octant'],'Clown opaque center pick failed')
                    if bool(v['roles']&(1<<ROLE_BITS['Mask']))!=source_mask or bool(v['roles']&(1<<ROLE_BITS['Headset']))!=source_ear:
                        accepted=False
                        defect(case,v['octant'],'Clown source mask/headset role missing or invented')
                if accepted:counts['clown_accepted_cases']+=1
            if accepted:counts['outfit_accepted_cases']+=1
        # Distinct diagnostic arm colors prove continuity instead of relying on
        # the similar skin color of a hand or neighbouring chest. Camera-side
        # occlusion is expected in profiles, not in a true front/rear view.
        fixture=desc['fixture']
        front=NATIVE_ORDER[desc['native_direction']]
        if fixture=='diagnostic-arms' and model:
            for side in (front,(front+4)%8):
                v=rows[case,0,side]
                for colour in ('red','blue'):
                    if v[colour]<50: defect(case,side,f'{colour} arm mostly absent ({v[colour]} pixels)')
                    elif v[colour+'_largest']<.80*v[colour]:
                        defect(case,side,f'{colour} arm fragmented ({v[colour+"_largest"]}/{v[colour]})')
        if desc['policy']=='missing-left':
            if model and views[0]['regions']&(1<<3):
                defect(case,-1,'absent left arm granted a body region')
            if any(v['blue']>0 for v in views):
                defect(case,-1,'missing left arm has blue diagnostic pixels')
        # Two separate native eye source colors. Rear level/high/low views of
        # an accepted bare head must never acquire green/cyan eye marks. In
        # an S-facing received bare human both eyes should be visible upfront.
        if fixture.startswith('bare-') or fixture=='diagnostic-arms':
            if model:
                rear=(front+4)%8
                for e in range(desc['elevations']):
                    v=rows[case,e,rear]
                    if v['green'] or v['cyan']:
                        defect(case,rear,'iris visible on rear silhouette')
                for side in range(8):
                    v=rows[case,0,side]
                    cutoff=v['bbox_top']+.40*(v['bbox_bottom']-v['bbox_top'])
                    if v['green'] and v['green_bottom']>cutoff: defect(case,side,'green iris below the head')
                    if v['cyan'] and v['cyan_bottom']>cutoff: defect(case,side,'cyan iris below the head')
                delivered=desc['native_direction']
                v=rows[case,0,0] # fixed native observer, not a synthetic other eye
                if delivered=='s':
                    if not v['green'] or not v['cyan']:defect(case,0,'one observed front iris lost')
                elif delivered=='e':
                    if not v['green'] or v['cyan']:defect(case,0,'observed E profile iris missing or opposite invented')
                elif delivered=='w':
                    if not v['cyan'] or v['green']:defect(case,0,'observed W profile iris missing or opposite invented')
                elif any(v['green'] or v['cyan'] for v in views):
                    defect(case,-1,'native N received no eye but renderer invented an iris')
        if desc['policy']=='sealed-diagnostic':
            # Pinned security/safeguard sealed source composites are opaque
            # over every body skin texel. Diagnostic saturated green skin must
            # never leak through a shell seam (nor green iris underneath).
            if any(v['green'] or v['cyan'] for v in views):
                defect(case,-1,'fully sealed native suit exposed diagnostic skin or iris')
        if fixture=='swat-closed'  and model and desc['native_direction']=='s':
            v=rows[case,0,0]
            if v['green'] or v['cyan']:defect(case,0,'closed native SWAT visor exposed an eye')
        if fixture=='roman-open' and model and desc['native_direction']=='s':
            v=rows[case,0,0]
            if not v['green'] or not v['cyan']:defect(case,0,'open native Roman helmet lost an observed eye')
    # Diagnostic arm area at the same *relative* front/rear azimuth must not
    # depend on which world-facing native body sprite happened to be received.
    # This catches a connected isolated fist (old missing-arm artifact) that
    # a fragmentation-only gate would miss.
    diagnostic=[(case,desc) for case,desc in expected.items() if desc['fixture']=='diagnostic-arms']
    for colour in ('red','blue'):
        for relative in (0,4):
            measurements=[]
            for case,desc in diagnostic:
                side=(NATIVE_ORDER[desc['native_direction']]+relative)%8
                row=rows[case,0,side]
                if row['model']:measurements.append((case,side,row[colour]))
            if len(measurements)>=2:
                best=max(x[2] for x in measurements)
                for case,side,area in measurements:
                    if area<.80*best: defect(case,side,f'{colour} arm silhouette depends on received native direction ({area}/{best} px)')
    return {'counts':dict(counts),'profile_source_counts':config.get('profile_counts',{}),
            'unsupported':unsupported,'profile':profile,'defects':defects}

def font(size,bold=False):
    for name in ('arialbd.ttf' if bold else 'arial.ttf','DejaVuSans-Bold.ttf' if bold else 'DejaVuSans.ttf'):
        try:return ImageFont.truetype(name,size)
        except OSError:
            try:return ImageFont.truetype('C:/Windows/Fonts/'+name,size)
            except OSError:pass
    return ImageFont.load_default()

def view_tile(im,e,side):
    # Identical central crop and identical nearest-neighbour magnification for
    # every native facing, angle and revision. Never crop to each silhouette.
    x=side*CELL_W;y=e*CELL_H
    return im.crop((x+30,y+30,x+130,y+174)).resize((160,230),Image.Resampling.NEAREST)

def sheet(case,desc,rows,results,output,old=None,old_rows=None):
    after=Image.open(rendered_sheet(results,case)).convert('RGB')
    before=Image.open(rendered_sheet(old,case)).convert('RGB') if old else None
    elev=desc['elevations']; step=250; count=elev*(2 if before else 1)
    canvas=Image.new('RGB',(1330,98+count*step+26),'#17212a');draw=ImageDraw.Draw(canvas)
    draw.text((20,12),f"{desc['fixture']} | native {desc['native_direction'].upper()}",font=font(25,True),fill='white')
    draw.text((20,45),'Pinned visible DMI, actual offscreen D3D9 production geometry. Same crop, same camera.',
              font=font(16),fill='#c2d3df')
    labels='Before / After' if before else 'Current renderer'
    for s,label in enumerate(ANGLES):draw.text((26+s*160,75),label,font=font(14,True),fill='white')
    order=[('before',before,old_rows),('after',after,rows)] if before else [(labels,after,rows)]
    slot=0
    for e in range(elev):
        for name,im,metrics in order:
            y=98+slot*step
            result=metrics[case,e,0]
            state='3D' if result['model'] else f"native fallback: {REASONS[result['reason']]}"
            draw.text((20,y),f"{name} | {('level','raised','lowered')[e]} | {state}",font=font(15,True),fill='#92d6b3')
            for side in range(8):
                canvas.paste(view_tile(im,e,side),(20+side*160,y+19))
            slot+=1
    draw.text((20,canvas.height-23),'Source states are worn-art states, not a count of in-game inventory items.',font=font(13),fill='#bdcbd5')
    canvas.save(output/(case+'.png'))

def main(manifest,results,output,baseline=None,strict=False,strict_profile=False,make_sheets=True):
    if output.exists():raise FileExistsError(f'Choose a fresh report output: {output}')
    config,expected,rows=load_results(manifest,results)
    final=audit(config,expected,rows)
    old_rows=None
    if baseline:
        _,_,old_rows=load_results(manifest,baseline)
        final['baseline']=audit(config,expected,old_rows)
    output.mkdir(parents=True,exist_ok=False)
    (output/'report.json').write_text(json.dumps(final,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    if make_sheets:
        cards=output/'turntables';cards.mkdir()
        for case,desc in expected.items():
            sheet(case,desc,rows,results,cards,baseline,old_rows)
    print(json.dumps({'counts':final['counts'],'defects':len(final['defects']),
                      'unsupported':len(final['unsupported']),'profile_source_counts':final['profile_source_counts']},indent=2))
    for d in final['defects'][:30]:print('FAIL',d)
    failed=(strict and final['defects']) or (strict_profile and
             (not config.get('profile') or config.get('profile_limit',0) or
              final['counts'].get('profile_unaccepted_cases',0) or config.get('profile_counts',{}).get('noncardinal_only_phases',0)
              or config.get('profile_counts',{}).get('unsupported_states',0)))
    return 1 if failed else 0

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('manifest',type=Path);p.add_argument('results',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--baseline',type=Path);p.add_argument('--strict',action='store_true')
    p.add_argument('--strict-profile',action='store_true');p.add_argument('--no-sheets',action='store_true')
    a=p.parse_args()
    raise SystemExit(main(a.manifest,a.results,a.output,a.baseline,a.strict,a.strict_profile,not a.no_sheets))
