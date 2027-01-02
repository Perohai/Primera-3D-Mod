# SPDX-License-Identifier: AGPL-3.0-only
"""Independent pinned-source oracle for bounded Messenger overprint ownership.

This does not render a mannequin or validate a 3D admission. It proves the
candidate set, exact versus disputed source texels, and the real underlying
garment in the disputed N-mask coordinates. No game, server or DLL needed.
Usage: python check_messenger_alias_ownership.py <pinned-assets> --output oracle.json
"""
import argparse
import json
from collections import Counter
from pathlib import Path

from compile_character_layers import verified_backpack_corpus
from prepare_assistant_stage_qa import static_frames
from prepare_clown_stage_qa import assemble, DEFAULT_PLAN, UNIFORMS, BAG_ICON, MASK_ICON
from prepare_gags_qa import Sources
from wardrobe_qa import global_aliases, candidate_proof, hash32


BAGS=('messenger','messenger_clown','messenger_hydroponics')
MASKS=('cards','sexyclown')
DIRECTIONS='snew'
EQUIPMENT=(('icons/mob/clothing/feet.dmi','laceups','Shoes'),
           ('icons/mob/clothing/suits/armor.dmi','armoralt','Outer'))


def check(assets):
    assets=assets.resolve()
    if not verified_backpack_corpus(assets):
        raise ValueError('Exact full pinned visual corpus needed')
    source=Sources(assets,assets)
    bag={s:tuple(static_frames(source,BAG_ICON,s)[0]) for s in BAGS}
    mask={s:tuple(static_frames(source,MASK_ICON,s)[0]) for s in MASKS}
    equip={s:tuple(static_frames(source,p,s)[0]) for p,s,_ in EQUIPMENT}
    frames={**bag,**mask,**equip}
    aliases,stats=global_aliases(source,{b for fs in frames.values() for b in fs})
    groups={}
    for label,group in frames.items():
        role=next((r for _,s,r in EQUIPMENT if s==label),'Detail')
        rows=[]
        for d,raw in enumerate(group):
            candidates,cross=candidate_proof(source,raw,d,role,aliases)
            assert len(candidates)==len(aliases[raw]), 'unexpected non-native cardinal alias'
            assert not cross and all(info['dirs']==4 and info['direction']==d
                                     and info['phase']==0 for info,_ in candidates)
            assert all(alt[d]==raw for _,alt in candidates)
            if label in BAGS and d==0:
                assert {info['state'] for info,_ in candidates}==set(BAGS)
                assert {alt for _,alt in candidates}==set(bag.values())
            else:
                assert all(alt==group for _,alt in candidates)
                assert len(candidates)==(2 if label=='laceups' else 1)
            rows.append({'direction':DIRECTIONS[d],'hash':hash32(raw),
                         'roster':[info for info,_ in candidates]})
        groups[label]=rows

    def pixel(raw,x,y):
        i=4*(32*y+x)
        return tuple(raw[i:i+4])

    ownership={s:{} for s in MASKS}
    stats_by_side={}
    for d,side in enumerate(DIRECTIONS):
        counts=Counter()
        for s in MASKS:
            ownership[s][side]={'common_exact':[],'rgb_disputed':[],'alpha_disputed':[]}
        for y in range(32):
            for x in range(32):
                pts=[pixel(b[d],x,y) for b in bag.values()]
                if not any(p[3] for p in pts):continue
                assert y>=10, 'bag enters facial zone'
                assert all(p[3] in (0,255) for p in pts), 'unexpected translucent bag'
                counts['union']+=1
                category=('alpha_disputed' if len({p[3] for p in pts})>1 else
                          'rgb_disputed' if len(set(pts))>1 else 'common_exact')
                counts[category]+=1
                for s,m in mask.items():
                    pm=pixel(m[d],x,y)
                    if not pm[3]:continue
                    assert pm[3]==255
                    ownership[s][side][category].append({'xy':[x,y],'bag':pts,'mask':pm})
        stats_by_side[side]=counts
    assert [[v.get(k,0) for k in ('union','common_exact','rgb_disputed','alpha_disputed')]
            for v in stats_by_side.values()]==[[15,15,0,0],[75,5,60,10],[24,7,14,3],[30,14,13,3]]
    assert [[len(v[k]) for k in ('common_exact','rgb_disputed','alpha_disputed')]
            for v in ownership['sexyclown'].values()]==[[2,0,0],[0,0,0],[0,0,0],[2,0,0]]
    assert [[len(v[k]) for k in ('common_exact','rgb_disputed','alpha_disputed')]
            for v in ownership['cards'].values()]==[[8,0,0],[5,3,5],[1,0,0],[10,0,0]]

    # Use actual pinned outfit recipes and the source layer order; verify
    # which nonbag material owns the missing-alpha sites for both fits.
    records,body=assemble(source,json.loads(DEFAULT_PLAN.read_text(encoding='utf-8')))
    contested=[x['xy'] for x in ownership['cards']['n']['alpha_disputed']]
    assert contested==[[15,11],[16,11],[17,11],[16,12],[17,12]]
    below=[]
    for fit in 'mf':
        for uniform in UNIFORMS:
            layers=body[fit]+[uniform+'-'+('raw' if fit=='m' else 'fitted'),'shoes','belt','id']
            layers=sorted((records[k] for k in layers),key=lambda r:r['layer'])
            row={'fit':fit,'uniform':uniform,'pixels':[]}
            for x,y in contested:
                last=next((r for r in reversed(layers) if pixel(r['raw'][1],x,y)[3]),None)
                assert last and last['role']=='Uniform' and pixel(last['raw'][1],x,y)[3]==255
                row['pixels'].append({'xy':[x,y],'role':'Uniform','rgba':pixel(last['raw'][1],x,y)})
            below.append(row)

    # The cap uses the first modal opaque native S texel, not the color of
    # an unknown alternative. Both masks paint that exact coordinate.
    front=bag[BAGS[0]][0]
    colors=Counter(pixel(front,x,y) for y in range(32) for x in range(32) if pixel(front,x,y)[3])
    modal=max(colors.values())
    cap=next((x,y) for y in range(32) for x in range(32)
             if pixel(front,x,y)[3] and colors[pixel(front,x,y)]==modal)
    assert cap==(19,10)
    assert pixel(front,*cap)==(65,57,52,255)
    cap_paint={s:pixel(m[0],*cap) for s,m in mask.items()}
    assert all(px[3]==255 and px!=pixel(front,*cap) for px in cap_paint.values())
    return {'scan':stats,'artefact_rosters':groups,'side_counts':stats_by_side,
            'ownership':ownership,'cards_alternative_underlay':below,
            'cap':{'xy':cap,'source':pixel(front,*cap),'paint':cap_paint},
            'source_safe_mask':'sexyclown',
            'held_mask':'cards',
            'scope':'Source ownership only; no new 3D body, hair depth, or pick results here.'}


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('assets',type=Path)
    parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    result=check(args.assets)
    print('Source ownership verified:',result['scan'])
    print('All 14 original underlays are Uniform at the 5 disputed N texels.')
    if args.output:
        args.output.write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
