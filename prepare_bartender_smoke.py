# SPDX-License-Identifier: AGPL-3.0-only
"""Pinned *subset* of Bartender acceptance: service buttondown, then add actual
laceups + armor vest. Two default human bodies, four native directions. Does
not invent a spawn, backpack selection, sex-specific dye, or role-specific code.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
from PIL import Image
from asset_utils import fingerprint
from prepare_gags_qa import PIN,Sources,norm,git_bytes
from prepare_mannequin_qa import base,layer_order,WHITE,DIRECTIONS

PALETTE='#EEEEEE#CBDBFC#17171B#222227'
JOB='code/modules/jobs/job_types/bartender.dm'
CLOTHES='code/modules/clothing/under/costume.dm'
CONFIG='code/datums/greyscale/config_types/greyscale_configs/greyscale_clothes.dm'
def block(src,filename,dm_type):
    code=git_bytes(src.repo,filename).decode('utf-8')
    m=re.search('^'+re.escape(dm_type)+r'[ \t]*(?://[^\n]*)?\r?\n((?:^[ \t][^\n]*\n|^\s*\n)*)',code,re.M)
    if not m:raise ValueError(f'missing pinned DM type: {filename} {dm_type}')
    return m.group(1)
def verify(src):
    defs=[(JOB,'/datum/outfit/job/bartender',
        ['uniform = /obj/item/clothing/under/costume/buttondown/slacks/service','suit = /obj/item/clothing/suit/armor/vest','shoes = /obj/item/clothing/shoes/laceup']),
        (CLOTHES,'/obj/item/clothing/under/costume/buttondown',['female_sprite_flags = NO_FEMALE_UNIFORM']),
        (CLOTHES,'/obj/item/clothing/under/costume/buttondown/slacks',['post_init_icon_state = "buttondown_slacks"',
            'greyscale_config_worn = /datum/greyscale_config/buttondown_slacks/worn']),
        (CLOTHES,'/obj/item/clothing/under/costume/buttondown/slacks/service',[f'greyscale_colors = "{PALETTE}"']),
        (CONFIG,'/datum/greyscale_config/buttondown_slacks/worn',["icons/mob/clothing/under/shorts_pants_shirts.dmi","buttondown_slacks_worn.json"]),
        ('code/modules/clothing/suits/armor.dm','/obj/item/clothing/suit/armor',["icons/mob/clothing/suits/armor.dmi"]),
        ('code/modules/clothing/suits/armor.dm','/obj/item/clothing/suit/armor/vest',['icon_state = "armoralt"']),
        ('code/modules/clothing/shoes/laceup.dm','/obj/item/clothing/shoes/laceup',['icon_state = "laceups"'])]
    for path,type_name,checks in defs:
        chunk=block(src,path,type_name)
        if any(s not in chunk for s in checks):raise ValueError('unexpected pinned source '+type_name)
    return [x[0]+'#'+x[1] for x in defs]
def make(assets,out,repo=None):
    src=Sources(assets,repo or assets);refs=verify(src);payload=bytearray();cases={}
    outfit,origin=src.compose('icons/mob/clothing/under/shorts_pants_shirts.dmi','buttondown_slacks_worn','buttondown_slacks',PALETTE)
    for sex in 'mf':
        for d,side in enumerate(DIRECTIONS):
            parts=[]
            for rec in base(sex):
                im,_=src.tile(rec[0],rec[1],d)
                if im.getchannel('A').getbbox():parts.append((layer_order(rec),im,rec[2],False))
            for stage in ('uniform','core'):
                target=Image.frombytes('RGBA',(32,32),outfit[d])
                layers=parts+[(30,target,WHITE,True)]
                if stage=='core':
                    for order,icon,state in [(60,'feet.dmi','laceups'),(70,'suits/armor.dmi','armoralt')]:
                        im,_=src.tile('icons/mob/clothing/'+icon,state,d)
                        if not im.getchannel('A').getbbox():raise ValueError(f'blank pinned garment {state}-{side}')
                        layers.append((order,im,WHITE,False))
                layers.sort(key=lambda l:l[0])
                i=next(i for i,l in enumerate(layers) if l[3])
                name=f'wardrobe-uniform-bartender-smoke-{stage}-{sex}-l{i:02d}-{side}';tag=name.encode('ascii')
                payload.extend(struct.pack('<HBBBB',len(tag),d,1,0,len(layers))+tag)
                for _,im,tint,_ in layers:
                    payload.extend(struct.pack('<HHIQ',32,32,tint,fingerprint(im))+norm(im.tobytes()))
                cases[name]={'sex':sex,'side':side,'stage':stage,'uniform_hash':f'{fingerprint(target):016x}'}
    data=struct.pack('<4sI',b'MNQ1',len(cases))+payload
    out.mkdir(parents=True,exist_ok=False);(out/'mannequin-input.bin').write_bytes(data)
    with (out/'bartender-smoke.json').open('x',encoding='utf-8') as f:
        json.dump({'pin':PIN,'sha256':hashlib.sha256(data).hexdigest(),'scope':__doc__,'dm_sources':refs,'worn_recipe':origin,
                   'not_in_scope':['accessories','neck','eyes equipment','ear','ID','PDA','bag','spawn/post_equip','live BYOND'],
                   'cases':cases},f,indent=2);f.write('\n')
    print(len(cases),'source receipts. Body admission is not measured by this generator.')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('assets',type=Path);p.add_argument('output',type=Path);p.add_argument('--pinned-repo',type=Path)
    a=p.parse_args();make(a.assets,a.output,a.pinned_repo)
