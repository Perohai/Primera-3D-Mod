# SPDX-License-Identifier: AGPL-3.0-only
"""Source-backed Primera GAGS pilot. Reads local DM/JSON/DMI; never executes DM.

Only the mapping from a reviewed worn *type and state* to a mesh is policy.
Ordered source layers, channel IDs, literal detail, and masks come from Primera.
Incomplete inventories can never authorize an override of a legacy silhouette veto.
"""
from collections import defaultdict
from functools import lru_cache
from itertools import product
from pathlib import Path
import hashlib
import json
import re

from PIL import Image

ROOT_TYPE = '/datum/greyscale_config/'
DECL = re.compile(r'^/datum/greyscale_config/([\w/]+)\s*$')
ASSIGN = re.compile(r'^\s+(icon_file|json_config|parent_type)\s*=\s*(.+?)\s*$')
LITERAL = re.compile(r"'([\w/.\-]+)'")
# Shape policy, not pigment recipes. Includes the independently identical orange
# sneaker state; 'sneakers_chained' is not this state. Digitigrade remains excluded.
PILOT = {
    ('jumpsuit/worn','jumpsuit'): (3,'Uniform','/obj/item/clothing/under/color'),
    ('jumpsuit/worn','jumpskirt'): (3,'Skirt','/obj/item/clothing/under/color/jumpskirt'),
    ('sneakers/worn','sneakers'): (5,'Boots','/obj/item/clothing/shoes/sneakers'),
    ('sneakers_orange/worn','sneakers'): (5,'Boots','/obj/item/clothing/shoes/sneakers/orange'),
    ('jeans/worn','jeans'): (3,'Trousers','/obj/item/clothing/under/pants/jeans'),
    ('labcoat/worn','labcoat_job'): (4,'Labcoat','/obj/item/clothing/suit/toggle/labcoat/genetics'),
    ('buttondown_slacks/worn','buttondown_slacks'): (3,'Uniform','/obj/item/clothing/under/costume/buttondown/slacks'),
    ('slacks/worn','slacks'): (3,'Trousers','/obj/item/clothing/under/pants/slacks'),
    ('shorts/worn','shorts'): (3,'Trousers','/obj/item/clothing/under/shorts'),
    ('jeanshorts/worn','jeanshorts'): (3,'Trousers','/obj/item/clothing/under/shorts/jeanshorts'),
    ('buttondown_shorts/worn','buttondown_shorts'): (3,'Uniform','/obj/item/clothing/under/costume/buttondown/shorts'),
    ('sweater/worn','sweater'): (4,'Jacket','/obj/item/clothing/suit/toggle/jacket/sweater'),
    ('sweater/worn','sweater_t'): (4,'Jacket','/obj/item/clothing/suit/toggle/jacket/sweater'),
    ('blazer/worn','blazer'): (4,'Jacket','/obj/item/clothing/suit/jacket/blazer'),
    ('jacket_oversized/worn','jacket_oversized'): (4,'Jacket','/obj/item/clothing/suit/jacket/oversized'),
    ('trenchcoat/worn','trenchcoat'): (4,'DrapedCoat','/obj/item/clothing/suit/toggle/jacket/trenchcoat'),
    ('trenchcoat/worn','trenchcoat_t'): (4,'DrapedCoat','/obj/item/clothing/suit/toggle/jacket/trenchcoat'),
    ('fancy_coat/worn','fancy_coat'): (4,'Labcoat','/obj/item/clothing/suit/jacket/fancy'),
    ('sneakers_marisa/worn','sneakers'): (5,'Boots','/obj/item/clothing/shoes/sneakers/marisa'),
    ('lizard_shoes/worn','lizardboots'): (5,'Boots','/obj/item/clothing/shoes/cowboy/lizard'),
    ('sneakers_orange/worn','sneakers_chained'): (5,'LinkedFootwear','/obj/item/clothing/shoes/sneakers/orange'),
    ('wellworn_shirt/worn','wellworn_shirt'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt'),
    ('wellworn_shirt/worn','wornout_shirt'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt/wornout'),
    ('wellworn_shirt/worn','messyworn_shirt'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt/messy'),
    ('hawaiian_shirt/worn','hawaiian_shirt'): (4,'Shirt','/obj/item/clothing/suit/costume/hawaiian'),
    ('jumpsuit/prison/worn','jumpsuit'): (3,'Uniform','/obj/item/clothing/under/rank/prisoner'),
    ('jumpsuit/prison/worn','jumpskirt'): (3,'Skirt','/obj/item/clothing/under/rank/prisoner/skirt'),
    ('wellworn_shirt_skub/worn','wellworn_shirt_pro_skub'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt/skub'),
    ('wellworn_shirt_skub/worn','wellworn_shirt_anti_skub'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt/skub/anti'),
    ('wellworn_shirt_graphic/worn','wellworn_shirt_gamer'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt/graphic'),
    ('wellworn_shirt_graphic/worn','wellworn_shirt_ian'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt/graphic/ian'),
    ('wornout_shirt_graphic/worn','wornout_shirt_gamer'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt/wornout/graphic'),
    ('wornout_shirt_graphic/worn','wornout_shirt_ian'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt/wornout/graphic/ian'),
    ('messyworn_shirt_graphic/worn','messyworn_shirt_gamer'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt/messy/graphic'),
    ('messyworn_shirt_graphic/worn','messyworn_shirt_ian'): (4,'Tee','/obj/item/clothing/suit/costume/wellworn_shirt/messy/graphic/ian'),
    ('trek/worn','trek_ent'): (3,'Uniform','/obj/item/clothing/under/trek/command/ent'),
    ('trek/worn','trek_next'): (3,'Uniform','/obj/item/clothing/under/trek/command/next'),
    ('trek/worn','trek_tos'): (3,'Uniform','/obj/item/clothing/under/trek/medsci'),
    ('trek/worn','trek_tos_com'): (3,'Uniform','/obj/item/clothing/under/trek/command'),
    ('trek/worn','trek_tos_sec'): (3,'Uniform','/obj/item/clothing/under/trek/engsec'),
    ('trek/worn','trek_voy'): (3,'Uniform','/obj/item/clothing/under/trek/command/voy'),
    ('gi/worn','martial_arts_gi'): (3,'Uniform','/obj/item/clothing/under/costume/gi'),
    ('gi/worn','martial_arts_gi_goku'): (3,'Uniform','/obj/item/clothing/under/costume/gi/goku'),
    ('jacket_lawyer/worn','jacket_lawyer'): (4,'Jacket','/obj/item/clothing/suit/toggle/lawyer/greyscale'),
    ('jacket_lawyer/worn','jacket_lawyer_t'): (4,'Jacket','/obj/item/clothing/suit/toggle/lawyer/greyscale'),
    ('hoodie_pullover/worn','pullover'): (4,'Jacket','/obj/item/clothing/suit/hooded/wintercoat/pullover'),
    ('hoodie_zipup/worn','zipup'): (4,'Jacket','/obj/item/clothing/suit/hooded/wintercoat/zipup'),
    ('buttondown_skirt/worn','buttondown_skirt'): (3,'Skirt','/obj/item/clothing/under/costume/buttondown/skirt'),
}
# Current meshes can build these legacy roles but lose a distinctive or
# substantial amount of source pigment. Do not broaden palette admission
# until the geometry is reviewed. Existing legacy proof is untouched.
DEFERRED_GEOMETRY = {
    ('hoodie_pullover/worn','pullover'): 'hood extent missing from generic jacket UV: 106/585 total, 44 hood source samples not represented',
    ('jacket_lawyer/worn','jacket_lawyer'): 'open-panel generic jacket omits two entire connected source components (28/390 samples)',
    ('buttondown_skirt/worn','buttondown_skirt'): 'actual hem includes y25, outside reviewed contiguous short-skirt profile y18 through y24',
    ('jacket_oversized/worn','jacket_oversized'): 'oversized sleeve/torso sweep; 265/795 source samples absent in existing profile',
    ('fancy_coat/worn','fancy_coat'): 'long/wide coat; 127/566 source samples absent in existing profile',
}
DEFERRED_ITEMS = {key:PILOT.pop(key) for key in DEFERRED_GEOMETRY}

# Same reviewed Cut::Labcoat in the legacy source policy, opposite toggle
# of the real item. This review does not authorize a standalone new match:
# it only permits an actual same-role/cut alternative to restrict consensus.
RIVAL_STATES = {('labcoat/worn','labcoat_job_t'): ('labcoat/worn','labcoat_job')}
# These two pinned GAGS stacks can leave a literal trousers recipe if the
# shirt channel is mathematically forced transparent. Their adjusted states
# are still NOT positive uniforms. Only comparison branches can use this.
RESIDUAL_SOURCES = {('buttondown_slacks/worn','buttondown_slacks'),
                    ('buttondown_slacks/worn','buttondown_slacks_d'),
                    ('buttondown_shorts/worn','buttondown_shorts'),
                    ('buttondown_shorts/worn','buttondown_shorts_d')}

# The official rust-g 7.0.0 Cargo.lock pins iconforge 1.0.3. Its
# core/blending.rs uses B + trunc_toward_zero((F-B)*alpha/255) over
# an opaque background; see runtime exact mixed solver. Require pinned
# build options and Rust-G version metadata, not an assumed BYOND blend.
MIXED_SOURCE_FILES = {
    'dependencies.sh': '2f5c23eada1e3a5b9effdd5f3dd1ac775d18a8a9cb436c3367d517da36327a04',
    'code/_compile_options.dm': '057d9e0ba327b95b985c98cb5eff661d28249f632cdac9c9a4637afed8920328',
}
MIXED_SOURCE_KEYS = {(cfg+'/worn',state) for cfg,states in (
    ('wellworn_shirt_graphic',('wellworn_shirt_gamer','wellworn_shirt_ian')),
    ('wornout_shirt_graphic',('wornout_shirt_gamer','wornout_shirt_ian')),
    ('messyworn_shirt_graphic',('messyworn_shirt_gamer','messyworn_shirt_ian')),
) for state in states}

def mixed_source_guard(root):
    try:
        for name,sha in MIXED_SOURCE_FILES.items():
            path=root/name
            if path.is_symlink() or hashlib.sha256(path.read_bytes().replace(b'\r\n',b'\n')).hexdigest()!=sha:return False
        return True
    except OSError:return False

# This inventory includes declarations OUTSIDE the conventional config_types
# roots (resomi, cloaks, mask, stickers, telephones, airlocks) and the actual JSON
# they reference. A changed shader, declaration, or fit implementation revokes
# range proofs; partial checkouts still have the ordinary (non-override) path.
REGISTRY_PIN = 'ebaa528db1c022d20358e732f99aad50dfca01c6abe4a874fcc9ece3114a842f'
ENGINE_FILES = ('code/datums/greyscale/_greyscale_config.dm','code/datums/greyscale/layer.dm',
                'code/datums/greyscale/json_reader.dm','code/__DEFINES/species_clothing_paths.dm',
                'code/modules/clothing/under/pants.dm','code/modules/clothing/under/color.dm',
                'code/modules/clothing/under/_under.dm','code/modules/clothing/shoes/sneakers.dm',
                'code/modules/clothing/suits/labcoat.dm','code/modules/clothing/under/costume.dm',
                'code/modules/clothing/under/shorts.dm','code/modules/clothing/suits/jacket.dm',
                'code/modules/clothing/suits/shirt.dm','code/modules/clothing/suits/costume.dm',
                'code/modules/clothing/shoes/cowboy.dm','code/modules/clothing/suits/toggles.dm',
                'code/datums/components/toggle_suit.dm','code/modules/clothing/under/jobs/security.dm',
                'code/controllers/subsystem/processing/greyscale.dm',
                'code/modules/clothing/under/trek.dm','code/modules/clothing/suits/jobs.dm',
                'code/modules/clothing/suits/wintercoats.dm')
ALL = (1 << 1024)-1
_OCCUPIED = bytes([0]+[255]*255)

def mask_bits(alpha):
    """A bitset of *nonzero* support; faster than per-pixel Python set unions."""
    return int.from_bytes(Image.frombytes('L',(32,32),alpha.translate(_OCCUPIED))
                          .convert('1',dither=Image.Dither.NONE).tobytes(),'little')

def json_object(pairs):
    result={}
    for key,value in pairs:
        if key in result:raise ValueError('Duplicate GAGS key: '+key)
        result[key]=value
    return result

def load_sources(root):
    """Resolve DM type inheritance, including changes to just the parent sheet/JSON."""
    files={}
    defs={}; tree=defaultdict(dict); duplicate_sheets=defaultdict(set)
    raw=(root/'code/__DEFINES/species_clothing_paths.dm').read_text(encoding='utf-8-sig')
    for k,v in re.findall(r"^#define\s+(\w+)\s+'([^']+)'",raw,re.M):defs[k]=v

    def add_file(p):
        key=p.relative_to(root).as_posix()
        if key not in files:files[key]=p.read_bytes().replace(b'\r\n',b'\n')
    for p in root.rglob('*.dm'):
        if '.git' in p.parts:continue
        data=p.read_bytes()
        if b'\n/datum/greyscale_config/' not in data and not data.startswith(b'/datum/greyscale_config/'):continue
        cur=None
        for line in data.decode('utf-8-sig').splitlines():
            line=line.split('//')[0]
            if line.startswith('/'):
                m=DECL.fullmatch(line);cur=m[1] if m else None
                if cur:tree[cur]
            if cur and (m:=ASSIGN.fullmatch(line)):
                if m[1] in tree[cur] and tree[cur][m[1]]!=m[2]:
                    if m[1]!='icon_file':raise ValueError('Conflicting GAGS field: '+cur)
                    duplicate_sheets[cur].update((m[2],tree[cur][m[1]]))
                tree[cur][m[1]]=m[2]
        add_file(p)
    for name in ENGINE_FILES:add_file(root/name)
    def resolve(k,key):
        seen=set()
        while k:
            if k in seen:raise ValueError('Cyclic DM config inheritance')
            seen.add(k);d=tree.get(k,{})
            if key in d:
                value=d[key];lit=LITERAL.fullmatch(value)
                if lit:return lit[1]
                if value in defs:return defs[value]
                raise ValueError(f'Unsupported DM asset expression: {k}.{key}={value}')
            parent=d.get('parent_type')
            if parent and not parent.startswith(ROOT_TYPE):raise ValueError('Unknown config parent: '+parent)
            k=parent[len(ROOT_TYPE):] if parent else k.rpartition('/')[0]
        raise ValueError('Missing asset binding: '+key)
    registry={}; payload={}
    for k in sorted(tree):
        sheet=resolve(k,'icon_file'); path=resolve(k,'json_config')
        for name in (sheet,path):
            if Path(name).is_absolute() or '..' in Path(name).parts:raise ValueError('Nonlocal GAGS asset path')
        if path not in payload:
            p=root/path;add_file(p);payload[path]=json.loads(files[path],object_pairs_hook=json_object)
        registry[k]=sheet,path
        if k in duplicate_sheets:
            if (any(s.startswith(k+'/') for s in tree) or any(x[0]==k for x in PILOT)):
                raise ValueError('Overridden positive/inherited sheet')
            for i,other in enumerate(sorted(duplicate_sheets[k])):
                match=LITERAL.fullmatch(other)
                if not match:raise ValueError('Nonliteral override')
                registry[f'{k}@variant{i}']=match[1],path
    digest=hashlib.sha256()
    for key,data in sorted(files.items()):
        digest.update(key.encode()+b'\0'+hashlib.sha256(data).digest())
    return registry,payload,digest.hexdigest()

def simple_layers(nodes):
    """Exact supported operation: ICON_MULTIPLY by one RGB slot (or no tint),
    followed by ordered ICON_OVERLAY. Unknown operators are *not* flattened."""
    if not isinstance(nodes,list) or not nodes:return None
    out=[]
    for n in nodes:
        if (not isinstance(n,dict) or n.get('type')!='icon_state' or
            n.get('blend_mode')!='overlay' or not isinstance(n.get('icon_state'),str) or
            set(n)-{'type','blend_mode','icon_state','color_ids'}):return None
        ids=n.get('color_ids',[])
        if not isinstance(ids,list) or (ids and (len(ids)!=1 or type(ids[0]) is not int or not 1<=ids[0]<=8)):return None
        out.append((n['icon_state'],ids[0] if ids else 0))
    return tuple(out)

def item_fields(root, paths):
    """Extract literal declarations for evidence, not arbitrary runtime DM.
    Duplicate/complex declarations are preserved as sets; no implicit guess
    about map edits, variants assigned at runtime or externally changed art.
    """
    fields=defaultdict(dict)
    for path in paths:
        current=None
        for line in (root/path).read_text(encoding='utf-8-sig').splitlines():
            line=line.split('//')[0]
            if line.startswith('/'):
                name=line.strip()
                current=name if re.fullmatch(r'/obj/item/[\w/]+',name) else None
            m=re.fullmatch(r'\s*(greyscale_config_worn|post_init_icon_state|icon_state|parent_type)\s*=\s*(.+?)\s*',line)
            if current and m:
                fields[current].setdefault(m[1],set()).add((m[2],path))
    return fields

def inherited_field(fields,item,key):
    visited=set()
    while item:
        if item in visited:raise ValueError('Cyclic worn item inheritance')
        visited.add(item)
        props=fields.get(item,{})
        if key in props:return props[key]
        parents={value for value,_ in props.get('parent_type',set())}
        if len(parents)>1:raise ValueError('Ambiguous worn item parent')
        item=next(iter(parents)) if parents else item.rpartition('/')[0]
    return set()

def pilot_item_binding(root,fields,key,item):
    """Require a real pinned item binding plus an exact literal source state.
    Supported derived toggles/chains are separately source-pinned. Do not
    turn a mere JSON state, or a similar-looking DMI, into a garment claim.
    """
    config,state=key
    bindings=inherited_field(fields,item,'greyscale_config_worn')
    if {x[0] for x in bindings}!={ROOT_TYPE+config}:
        raise ValueError('Pilot item has no unique worn binding: '+item)
    states=inherited_field(fields,item,'post_init_icon_state') or inherited_field(fields,item,'icon_state')
    names={x[0].strip('"') for x in states}
    if names=={state}:return 'literal_worn_item'
    if (item.startswith('/obj/item/clothing/suit/toggle/') and len(names)==1 and
            state==next(iter(names))+'_t' and
            '[icon_state_to_use]_t' in (root/'code/datums/components/toggle_suit.dm').read_text()):
        return 'pinned_toggle'
    if (key==('sneakers_orange/worn','sneakers_chained') and names=={'sneakers'} and
            'icon_state = inhand_icon_state = "sneakers_chained"' in
            (root/'code/modules/clothing/shoes/sneakers.dm').read_text()):
        return 'pinned_chained_state'
    raise ValueError('Pilot item state not proved: '+item+' '+state)

def item_fit(root, item):
    """Primera's female crop is applied by update_worn_undersuit only. Resolve the
    actual type's inherited flag, not the fact that a body happens to be female."""
    if not item.startswith('/obj/item/clothing/under/'):return 'native'
    fields={};current=None
    for rel in ('code/modules/clothing/under/_under.dm','code/modules/clothing/under/pants.dm','code/modules/clothing/under/color.dm',
                'code/modules/clothing/under/costume.dm','code/modules/clothing/under/shorts.dm',
                'code/modules/clothing/under/jobs/security.dm','code/modules/clothing/under/trek.dm'):
        for line in (root/rel).read_text(encoding='utf-8-sig').splitlines():
            line=line.split('//')[0]
            if line.startswith('/'):current=line.strip() if re.fullmatch(r'/[\w/]+',line.strip()) else None
            m=re.match(r'\s*(?:var/)?female_sprite_flags\s*=\s*(\w+)\s*$',line)
            if current and m:fields[current]=m[1]
    while item and item not in fields:item=item.rpartition('/')[0]
    flags={'NO_FEMALE_UNIFORM':'native','FEMALE_UNIFORM_FULL':'female_full','FEMALE_UNIFORM_TOP_ONLY':'female_top'}
    if fields.get(item) not in flags:raise ValueError('Unknown fitted garment flag')
    return flags[fields[item]]

def group_from_rows(role,cut,rows,label):
    expr=sorted({e for row in rows for _,e in row})
    if len(expr)>192:raise ValueError('Source expression cap')
    ids={e:i for i,e in enumerate(expr)}
    frames=tuple(tuple((p,ids[e]) for p,e in row) for row in rows)
    masks=[]
    for row in rows:
        a=bytearray(1024)
        for p,_ in row:a[p]=255
        masks.append(bytes(a))
    return (role,cut,expr,frames,tuple(masks),label)

def pixel_rows(layers,side,keep,partial=frozenset(),off=frozenset()):
    rgb={}
    for raw,slot in layers:
        if slot and slot in off:continue
        data=raw[side];k=keep
        for i,a in enumerate(data[3::4]):
            if not a or (k is not None and not k[i]):continue
            # A partially tinted top pixel may be an arbitrary mix: discard
            # its old constraint. A later opaque overlay may replace it.
            if slot and slot in partial:rgb.pop(i,None)
            else:rgb[i]=(slot,*data[i*4:i*4+3])
    return tuple(sorted(rgb.items()))

def compatible_masks(mode, available):
    """For *negative* undersuit alternatives, every pinned female mask is
    possible until disproved; other slots never go through wear_female_version."""
    return ('native',*available) if mode else ('native',)

def _is_under(sheet):
    return ('/clothing/under/' in sheet or '/clothing/uniform' in sheet or
            '/clothing/generated/under_' in sheet)

def read_stack(root,sheet):
    """Read each DMI once, including animation/diagonals for negative reasoning."""
    from compile_views import _sheet_description
    with Image.open(root/sheet) as im:
        meta=im.info.get('Description','')
        w,h,cols,layout=_sheet_description(meta,im.size)
        if (w,h)!=(32,32):return {}
        rgba=im.convert('RGBA')
    states={};off=0
    for b,(ds,fs) in zip(re.split(r'^state\s*=',meta,flags=re.M)[1:],layout):
        name=b.splitlines()[0].strip().strip('"');arr=[]
        for j in range(off,off+ds*fs):
            x,y=32*(j%cols),32*(j//cols);arr.append(rgba.crop((x,y,x+32,y+32)).tobytes())
        # BYOND moving states / duplicate names are never positive. Retain all
        # their alternatives for the conservative competitor inventory.
        off+=ds*fs
        if name in states:
            arr=states[name][2]+arr;ds,fs=1,len(arr)
        states[name]=(ds,fs,arr)
    return states

def _source_class(nodes):
    if not isinstance(nodes,list):raise ValueError('Invalid GAGS stack')
    for n in nodes:
        if isinstance(n,list):yield from _source_class(n)
        elif isinstance(n,dict):yield n
        else:raise ValueError('Invalid GAGS layer')

def _regular_stack(sheet,nodes):
    """Return exact native source views; animated/nonbinary stacks use conservative witnesses."""
    simple=simple_layers(nodes)
    if not simple:return None
    out=[]
    for name,slot in simple:
        ds,fs,raw=sheet[name]
        if ds not in (1,4) or fs!=1 or any(x[3::4].translate(_PARTIAL).strip(b'\0') for x in raw):return None
        out.append((tuple(raw[i%ds] for i in range(4)),slot))
    return tuple(out)

_PARTIAL=bytes([0]+[1]*254+[0])
def _flat_leaves(registry,payload,read,config,state,stack=()):
    """Closure of all pointwise inputs of the output. We don't treat OR, ADD,
    SUBTRACT, MULTIPLY, nested stacks, animated layers or references as overlays."""
    if (config,state) in stack:raise ValueError('Recursive GAGS reference')
    sheet,path=registry[config]; art=read(sheet)
    result=[]
    for n in _source_class(payload[path][state]):
        if n.get('blend_mode') not in ('overlay','underlay','multiply','or','add','subtract'):
            raise ValueError('Unknown GAGS blend; cannot bound it as pointwise')
        if n['type']=='icon_state':
            if not art:result.append(None)
            else:result.append(art[n['icon_state']])
        elif n['type']=='reference':
            ref=n['reference_type']
            if not isinstance(ref,str) or not ref.startswith(ROOT_TYPE):raise ValueError('Unknown GAGS reference')
            result.extend(_flat_leaves(registry,payload,read,ref[len(ROOT_TYPE):],
                                       n.get('icon_state',''),stack+((config,state),)))
        else:raise ValueError('Unknown GAGS layer; no pointwise assumption')
    if not result:raise ValueError('Empty GAGS input closure')
    return result

def _equality_guard(frames,keep,targets):
    """Sound necessary witness for *any* pinned pointwise channel operation:
    identical vectors of RGBA inputs must yield identical RGBA outputs. Include
    every animation frame that might be selected. A differing alpha bit within
    such a class disproves the candidate without guessing a blend formula.
    Outside all source layers alpha is zero for all allowed modes.
    """
    cols=[memoryview(f).cast('I') for f in frames]
    classes=defaultdict(list)
    for p,v in enumerate(zip(*cols)):
        if keep is not None and not keep[p]:continue
        if any(f[4*p+3] for f in frames):classes[v].append(p)
    union=bytearray(1024)
    for positions in classes.values():
        for p in positions:union[p]=255
    cover=mask_bits(bytes(union))
    for bits,a in targets.items():
        if bits & ~cover:continue
        nonempty=[]
        for positions in classes.values():
            b=a[positions[0]]
            if any(a[p]!=b for p in positions[1:]):break
            if b and len(positions)>1:nonempty.append(positions)
        else:
            # An entire class shares a single unknown pigment. Eight largest
            # equality classes are enough for a *necessary*, never sufficient,
            # condition; each unknown is independent and may be any RGB byte.
            rows=[]
            for i,positions in enumerate(sorted(nonempty,key=lambda x:(-len(x),x[0]))[:8],1):
                rows.extend((p,(i,255,255,255)) for p in positions)
            yield bits,tuple(sorted(rows))

def _sources_for_side(leaves,side):
    return [f for ds,fs,raw in leaves for f in (raw[side%ds::ds] if ds in (1,4) else raw)]

def _shapes(stack,side,keep):
    mask=ALL if keep is None else mask_bits(keep)
    return tuple(mask_bits(raw[side][3::4]) & mask for raw,slot in stack)

def projected_guards(stack,side,keep,target,approved,residual=None,shapes=None,mixed=None):
    """Consider slot alphas 0, 255 or in (0,255). Exclusive source pixels
    force that slot opaque in a binary received frame. Otherwise a partially
    mixed pixel is unknown, not an assumed grayscale. Only the positive's
    *entirely invisible* slots can be left to the matcher's hidden-slot veto.
    Assumes binary straight native source alpha, no scene-level tint.
    """
    shapes=_shapes(stack,side,keep) if shapes is None else shapes
    fixed=0; masks=defaultdict(int)
    for m,(_,slot) in zip(shapes,stack):
        if slot:masks[slot]|=m
        else:fixed|=m
    possible=fixed
    for m in masks.values():possible|=m
    if fixed & ~target or target & ~possible:return
    visible=sorted(k for k,m in masks.items() if m)
    forced_off={k for k in visible if masks[k] & ~target}
    for states in product(*[(0,) if s in forced_off else (0,1,2) for s in visible]):
        off={s for s,v in zip(visible,states) if v==0};partial={s for s,v in zip(visible,states) if v==1}
        if approved and not off and not partial:continue
        cover=multi=0; partial_cover=0
        for m,(_,slot) in zip(shapes,stack):
            if slot in off:continue
            multi|=cover&m;cover|=m
            if slot in partial:partial_cover|=m
        if cover!=target or (partial_cover & ~multi):continue
        # An exact residual branch can replace its own generic guard only
        # if the current binary alpha actually FORCES every slot to its
        # claimed endpoint. A unique source LAYER (not just unique slot)
        # at an opaque texel proves alpha=255; an uncovered source texel
        # outside the received silhouette proves its slot alpha=0.
        # Hidden slots, unknown semi-alpha and all other branches remain
        # guards. In particular the north buckle cannot be inferred.
        if (residual is not None and off and not partial and off==forced_off and
                set(visible)=={slot for _,slot in stack if slot} and
                all(any((m & ~multi) for m,(_,s) in zip(shapes,stack) if s==slot)
                    for slot in visible if slot not in off) and
                residual(frozenset(off))):
            continue
        # A specialized mixed branch is allowed only when the binary
        # receipt proves base slot1 opaque by an exclusive SOURCE LAYER.
        # All other alpha branches remain necessary negative guards.
        if (mixed is not None and not off and partial=={2} and set(visible)=={1,2} and
                any(m & ~multi for m,(_,slot) in zip(shapes,stack) if slot==1) and mixed()):
            continue
        yield pixel_rows(stack,side,keep,partial,off)

def mixed_pixel_data(stack,side,keep=None):
    """Exact base/foreground source RGB for partial slot2 over opaque slot1.
    Fixed top pixels remain exact ordinary guard constraints. No arbitrary
    source layer, alpha, channel order, blend, fit modulation or animation.
    """
    if tuple(slot for _,slot in stack)!=(1,2,0):return None
    base,top,fixed=(raw[side] for raw,slot in stack)
    data=[]
    for pos in range(1024):
        if keep is not None and not keep[pos]:continue
        i=4*pos
        if any(raw[i+3] not in (0,255) for raw in (base,top,fixed)):return None
        if not top[i+3] or fixed[i+3]:continue
        if base[i+3]!=255:return None
        data.append((pos,*base[i:i+3],*top[i:i+3]))
    return tuple(data) if data else None

def normalize_layer_ids(layers):
    """Same ordered pinned source states, identical slot-sharing pattern."""
    slots={}
    return tuple((state,slots.setdefault(slot,len(slots)+1) if slot else 0)
                 for state,slot in layers)

def normalized_pixel_rows(rows):
    """Canonicalize only palette variable names, never shade/alpha/position."""
    slots={}
    return tuple(tuple((p,(slots.setdefault(e[0],len(slots)+1) if e[0] else 0,*e[1:]))
                       for p,e in row) for row in rows)

def _same_rows(group):
    return tuple(tuple((p,group[2][i]) for p,i in f) for f in group[3])

def collect_color(root,groups,*,inventory_ok,audit=None):
    """Build a separate proof lane, never weaken raw/native/legacy proof tables.
    Returns appended groups, exact alpha shortlist, negative tests and raw vetoes.
    """
    from compile_clothing_presets import fit_masks, fit_source_guard, fnv
    from compile_character_layers import family, tag
    from compile_views import _sheet_description
    from asset_utils import fingerprint
    empty=([],[],[],set(),set(),{'color_source_guard':False},[],[])
    if not inventory_ok or not fit_source_guard(root):return empty
    registry,payload,source_digest=load_sources(root)
    if source_digest!=REGISTRY_PIN:return empty
    read=lru_cache(maxsize=32)(lambda path:read_stack(root,path))
    fits={'native':(None,)*4}
    for name,frames in fit_masks(root).items():
        if any(any(raw[i+3] and raw[i:i+4]!=b'\xff\xff\xff\xff' for i in range(0,4096,4)) for raw in frames):
            raise ValueError('Non-neutral fit mask on kept pixels')
        fits[name]=tuple(raw[3::4] for raw in frames)
    fit_names=tuple(n for n in fits if n!='native')
    added=[]; entry=set(); guards=set(); rivals=set();hard=set();raw_veto=set();finder={}; guard_ids={};target={}
    positive_shapes={}
    def issue(group):
        k=(group[0],group[1],tuple(group[2]),group[3])
        if k not in finder:
            added.append(group);finder[k]=len(groups)+len(added)
        return finder[k]
    # Always use the same mesh (role+cut) for all palettes. Same fitted mask
    # and expression rows also deduplicate across equivalent config aliases.
    fields=item_fields(root,ENGINE_FILES)
    residual_targets=defaultdict(list)
    residual_source_keys={(*registry[k],st) for k,st in RESIDUAL_SOURCES}
    residual_views=set();mixed_records=set()
    mixed_enabled=mixed_source_guard(root)
    mixed_source_keys={(*registry[k],state) for k,state in MIXED_SOURCE_KEYS} if mixed_enabled else set()
    for key,(role,cut,item) in PILOT.items():
        pilot_item_binding(root,fields,key,item)
        k,state=key;sheet,j=registry[k]; stack=_regular_stack(read(sheet),payload[j][state])
        if not stack:raise ValueError('Unsupported pilot source: '+k)
        if role==3 and cut=='Trousers':
            signature=normalize_layer_ids(simple_layers(payload[j][state]))
            residual_targets[sheet,signature].append((role,cut,stack,k+':'+state))
        for fit in dict.fromkeys(('native',item_fit(root,item))):
            rows=tuple(pixel_rows(stack,d,fits[fit][d]) for d in range(4))
            group=group_from_rows(role,cut,rows,k+':'+state+':'+fit)
            id_=issue(group)
            for side,a in enumerate(group[4]):
                if not any(a):raise ValueError('Empty positive fitted silhouette')
                target[mask_bits(a)]=a;entry.add((fnv(a),id_,side))
            positive_shapes[(sheet,j,state,fit)]=id_
    target_hash={m:fnv(a) for m,a in target.items()}
    def ensure_guard(rows):
        if not rows:return 0
        if rows not in guard_ids:
            try:g=group_from_rows(0,'None',(rows,(),(),()),'necessary visible constraints')
            except ValueError:return 0
            guard_ids[rows]=issue(g)
        return guard_ids[rows]
    def record(bits,rows,why):
        h=target_hash[bits]
        if audit is not None:audit(bits,rows,why)
        id_=ensure_guard(rows)
        if not id_:hard.add(h);return
        guards.add((h,id_,0))
    seen=set()
    for k,(sheet,j) in sorted(registry.items()):
        if (sheet,j) in seen:continue
        seen.add((sheet,j));states=read(sheet)
        for state,nodes in payload[j].items():
            stack=_regular_stack(states,nodes) if states else None
            if stack is None:
                leaves=_flat_leaves(registry,payload,read,k,state)
                if all(v is None for v in leaves):continue # entirely non-32px source, no resize operator
                if any(v is None for v in leaves):raise ValueError('Mixed-size GAGS composite')
            for fit in compatible_masks(_is_under(sheet),fit_names):
                approved=(sheet,j,state,fit) in positive_shapes
                # A second, normally unrelated fit is not a negative when
                # every native expression in every side is identical to an
                # already examined fit of *this same verified garment*.
                if not approved and stack:
                    family_keys={(sheet,j,state)}
                    for (rk,rs),(pk,ps) in RIVAL_STATES.items():
                        if registry[rk]==(sheet,j) and rs==state:
                            family_keys.add((*registry[pk],ps))
                    family_ids={id_ for key,id_ in positive_shapes.items() if key[:3] in family_keys}
                    # Do not promote a neighbouring cut or a merely similar
                    # silhouette. Only a complete same-source fit can be a
                    # comparison-only candidate; its four outputs are known
                    # symbolic expressions and must agree in runtime.
                    if family_ids:
                        rows=tuple(pixel_rows(stack,d,fits[fit][d]) for d in range(4))
                        family_groups=[added[id_-len(groups)-1] for id_ in family_ids]
                        approved=any(rows==_same_rows(g) for g in family_groups)
                        roles={(g[0],g[1]) for g in family_groups}
                        if not approved and len(roles)==1 and all(rows):
                            role,cut=next(iter(roles))
                            candidate=group_from_rows(role,cut,rows,k+':'+state+':rival:'+fit)
                            id_=issue(candidate)
                            for d,a in enumerate(candidate[4]):
                                bits=mask_bits(a)
                                if bits in target:rivals.add((target_hash[bits],id_,d))
                            # Skip ONLY the fully opaque branch already
                            # compared as a complete rival. Every partial/
                            # transparent branch is still a negative guard.
                            approved=True
                source_residual=(sheet,j,state) in residual_source_keys
                def compare_residual(off):
                    # Exact native layer identities AND slot-sharing/order,
                    # not matching alpha alone. Both stacks use the same
                    # pinned DMI and the same fitted mask; compare all four
                    # outputs after renaming only channel variables.
                    retained=tuple((name,slot) for name,slot in simple_layers(nodes) if slot not in off)
                    signature=normalize_layer_ids(retained)
                    targets=residual_targets.get((sheet,signature),())
                    if not targets:return False
                    rows=tuple(pixel_rows(stack,s,fits[fit][s],off=off) for s in range(4))
                    if not all(rows):return False
                    canonical=normalized_pixel_rows(rows)
                    found=False
                    for role,cut,other,label in targets:
                        expected=tuple(pixel_rows(other,s,fits[fit][s]) for s in range(4))
                        if normalized_pixel_rows(expected)!=canonical:continue
                        group=group_from_rows(role,cut,rows,k+':'+state+':residual:'+label+':'+fit)
                        if mask_bits(group[4][d])!=bits:continue
                        entry_=(target_hash[bits],issue(group),d)
                        rivals.add(entry_);residual_views.add(entry_);found=True
                    return found
                source_mixed=(sheet,j,state) in mixed_source_keys
                def compare_mixed():
                    data=mixed_pixel_data(stack,d,keep)
                    if not data:return False
                    rows=pixel_rows(stack,d,keep,partial=frozenset({2}))
                    if not any(e[0]==1 for _,e in rows):return False
                    id_=ensure_guard(rows)
                    if not id_:return False
                    mixed_records.add((target_hash[bits],id_,0,1,2,data))
                    return True
                for d in range(4):
                    keep=fits[fit][d]
                    if stack:
                        # Compute identical source silhouette bitsets once
                        # per direction/fit; target candidates only compare.
                        shapes=_shapes(stack,d,keep)
                        for bits in target:
                            for row in projected_guards(stack,d,keep,bits,approved,
                                                        compare_residual if source_residual else None,shapes,
                                                        compare_mixed if source_mixed else None):
                                record(bits,row,('direct',k,state,fit,d) if audit else 'direct')
                    else:
                        for bits,row in _equality_guard(_sources_for_side(leaves,d),keep,target):
                            record(bits,row,('complex',k,state,fit,d) if audit else 'complex')
    # Native identity beats a dynamic colour proof. Include literal static
    # frames and female-mask derivations NOT present as literal frames on disk.
    # Different/unknown-role canonical sprites may also carry a single tint:
    # keep their per-pixel/tied pigment constraints as a negative witness.
    roles=defaultdict(set)
    for (sheet,j,state,fit),id_ in positive_shapes.items():
        g=added[id_-len(groups)-1]
        for a in g[4]:roles[a].add({3:'Uniform',4:'Outer',5:'Shoes'}[g[0]])
    static_seen=set(); roles_a=set(roles)
    for folder in ('icons','modular_bandastation'):
        for path in sorted((root/folder).rglob('*.dmi')):
            rel=path.relative_to(root).as_posix()
            with Image.open(path) as im:
                meta=im.info.get('Description','');w,h,cols,layout=_sheet_description(meta,im.size)
                if (w,h)!=(32,32):continue
                image=im.convert('RGBA')
            alpha=image.getchannel('A');kind=family(rel.lower());off=0
            fit_list=compatible_masks(_is_under(rel),fit_names)
            for b,(ds,fs) in zip(re.split(r'^state\s*=',meta,flags=re.M)[1:],layout):
                state=b.splitlines()[0].strip().strip('"');tagged=tag(kind,state,rel.lower())
                for i in range(ds*fs):
                    x,y=32*((off+i)%cols),32*((off+i)//cols);box=(x,y,x+32,y+32)
                    a=alpha.crop(box).tobytes()
                    # Don't refit every unrelated native sprite.
                    if len(fit_list)==1 and a not in roles_a:continue
                    raw=None
                    for fit in fit_list:
                        for d in (range(4) if ds==1 and fit!='native' else (i%ds,)):
                            if d>=4 and fit!='native':continue
                            keep=fits[fit][d%4]
                            if keep is None:af=a
                            else:af=bytes(x&y for x,y in zip(a,keep))
                            if af not in roles_a:continue
                            if raw is None:raw=image.crop(box).tobytes()
                            if keep is not None:
                                pixels=bytearray(raw)
                                for p,aa in enumerate(af):
                                    if not aa:pixels[4*p:4*p+4]=b'\0'*4
                                data=bytes(pixels)
                            else:data=raw
                            identity=fingerprint(Image.frombytes('RGBA',(32,32),data))
                            raw_veto.add(identity)
                            if tagged and roles[af]=={tagged[0]}:continue
                            if (identity,af) in static_seen:continue
                            static_seen.add((identity,af))
                            rows=tuple((p,(1,*data[4*p:4*p+3])) for p,v in enumerate(af) if v)
                            record(mask_bits(af),rows,('static',rel,state,fit,d) if audit else 'static')
                off+=ds*fs
    return added,sorted(entry),sorted(guards),hard,raw_veto,{
        'color_source_guard':True,'color_dm_configs':len(registry),'color_json_files':len(payload),
        'color_meshes':len(set(PILOT[k][:2] for k in PILOT)),'color_opaque_views':len(entry),
        'color_visible_guards':len(guards),'color_veto_masks':len(hard),'color_raw_keys':len(raw_veto),
        'color_rival_views':len(rivals),'color_residual_rival_views':len(residual_views),
        'color_mixed_source_guard':mixed_enabled,'color_mixed_guard_views':len(mixed_records)},sorted(rivals),sorted(mixed_records)

def coverage_report(root, *, inventory_ok=False):
    """Enumerate every distinct pinned (DMI, JSON, output state), including
    nonwear/complex states. The report records admission eligibility, not
    coverage of all palettes, body shapes or actual rendered/picked pixels.
    No game pixels or palette values are serialized.
    """
    from compile_clothing_presets import RECIPES
    from compile_character_layers import family, tag
    if not inventory_ok:raise ValueError('GAGS coverage requires exact corpus proof')
    registry,payload,digest=load_sources(root)
    if digest!=REGISTRY_PIN:raise ValueError('Changed GAGS registry; no pinned coverage report')
    read=lru_cache(maxsize=32)(lambda path:read_stack(root,path))
    refs=defaultdict(set)
    for path in root.rglob('*.dm'):
        if '.git' in path.parts:continue
        raw=path.read_bytes()
        if b'greyscale_config_worn' not in raw:continue
        rel=path.relative_to(root).as_posix()
        for item,properties in item_fields(root,(rel,)).items():
            for value,source in properties.get('greyscale_config_worn',set()):
                if re.fullmatch(r'/datum/greyscale_config/[\w/]+',value):
                    refs[value[len(ROOT_TYPE):]].add((item,source))
    pairs=defaultdict(list)
    for k,pair in registry.items():pairs[pair].append(k)
    shape_legacy={(SOURCE_SHEET+sheet,config,state):(role,cut)
                  for sheet,config,state,cut,role,ls in RECIPES}
    selected={((*registry[k],state)):(key,item) for key,(_,_,item) in PILOT.items() for k,state in (key,)}
    deferred={((*registry[k],state)):(key,reason) for key,reason in DEFERRED_GEOMETRY.items() for k,state in (key,)}
    rivals={(*registry[k],state) for k,state in RIVAL_STATES}
    fields=item_fields(root,ENGINE_FILES)
    records=[];counts=defaultdict(int);scoped=defaultdict(int)
    for (sheet,j),types in sorted(pairs.items()):
        kinds=family(sheet.lower());art=read(sheet)
        bindings=sorted({kv for k in types for kv in refs.get(k,())})
        native_worn=sheet.startswith('icons/mob/clothing/')
        path_worn='/mob/clothing/' in sheet
        scope='native-human-clothing-sheet' if native_worn else ('other-worn-candidate' if bindings or path_worn else 'nonwear-or-unresolved-binding')
        for state,nodes in sorted(payload[j].items()):
            key=(sheet,j,state);label=tag(kinds,state,sheet.lower())
            legacy=shape_legacy.get((sheet,Path(j).stem,state))
            simple=simple_layers(nodes)
            stack=None;extraction='unsupported-blend-or-layer'
            if not art:extraction='non-32px-sheet'
            elif simple:
                stack=_regular_stack(art,nodes)
                extraction='binary-opaque-overlay' if stack else 'animated-or-nonbinary-alpha'
            role=label[0] if label else None
            rec={
                'sheet':sheet,'json':j,'state':state,'configs':sorted(types),
                'scope':scope,'source_role':role,'source_extraction':extraction,
                'direct_worn_config_refs': [{'item':a,'source':b} for a,b in bindings],
                'layer_count':len(simple) if simple else None,
                'palette_slots':sorted({slot for _,slot in simple if slot}) if simple else None,
                'legacy_shape':{'role':legacy[0],'cut':legacy[1]} if legacy else None,
            }
            if stack:
                rows=tuple(pixel_rows(stack,d,None) for d in range(4))
                rec['native_opaque_counts']=[len(row) for row in rows]
                rec['visible_slots_by_side']=[sorted({e[0] for _,e in row if e[0]}) for row in rows]
            if key in selected:
                pilot,item=selected[key];role_num,cut,_=PILOT[pilot]
                rec.update(status='source-proved-candidate',reason='Exact source material candidate only; existing reviewed approximate mesh cut is reused; runtime consensus and visible-geometry checks still required',
                           policy_cut=cut,policy_role=role_num,policy_item=item,
                           policy_fit=item_fit(root,item),state_evidence=pilot_item_binding(root,fields,pilot,item))
            elif key in deferred:
                pilot,reason=deferred[key];role_num,cut,item=DEFERRED_ITEMS[pilot]
                rec.update(status='deferred-geometry',reason=reason,policy_cut=cut,policy_role=role_num,
                           policy_item=item,policy_fit=item_fit(root,item),
                           state_evidence=pilot_item_binding(root,fields,pilot,item))
            elif key in rivals:
                rec.update(status='comparison-only',reason='Same-cut alternative can restrict consensus; cannot start recognition')
            elif scope=='nonwear-or-unresolved-binding':
                rec.update(status='not-in-worn-scope',reason='No literal direct worn binding or mob/clothing path; not a claimed worn garment')
            elif extraction!='binary-opaque-overlay':
                rec.update(status='unsupported-source-operation',reason='Need exact blend/animation/alpha and geometry proof')
            elif legacy and legacy[1]!='None':
                rec.update(status='legacy-only',reason='Existing legacy cut policy; new color/fit/geometry proof not yet admitted')
            elif role not in ('Uniform','Outer','Shoes','Gloves'):
                rec.update(status='unreviewed-role',reason='Not a reviewed ordinary body garment role in the color recipe lane')
            else:
                rec.update(status='needs-shape-fit-review',reason='Simple source arithmetic does not prove compatible mesh cut, layer role or fit')
            if any((k,state) in RESIDUAL_SOURCES for k in types):
                rec['residual_comparison']='Only forced transparent/opaque alpha endpoints, literal retained DMI layers and full four-side symbolic equality with reviewed trousers. Never an independent positive.'
            if any((k,state) in MIXED_SOURCE_KEYS for k in types):
                rec['fractional_comparison']='Optional exact signed IconForge 1.0.3 partial slot2 feasibility over proved opaque slot1. Feasible or unknown branch remains a veto.'
            counts[rec['status']]+=1
            for key_ in (scope,scope+'/'+rec['status']):
                scoped[key_]+=1
            if native_worn and role in ('Uniform','Outer','Shoes','Gloves'):
                scoped['native-human-body-garment-role']+=1
                scoped['native-human-body-garment-role/'+extraction]+=1
                scoped['native-human-body-garment-role/'+rec['status']]+=1
            records.append(rec)
    return {'schema':1,'source_registry_digest':digest,'source_binding_records':len(registry),
            'unique_sheet_json_pairs':len(pairs),'unique_json_files':len(payload),
            'unique_dmi_sheets':len({sheet for sheet,_ in pairs}),'unique_state_recipes':len(records),
            'status_counts':dict(sorted(counts.items())),'scope_counts':dict(sorted(scoped.items())),
            'mixed_source_guard':mixed_source_guard(root),
            'notes':['A source-proved candidate may still be rejected by global guards, same-cut rivals, hidden pigments, fit or renderer.',
                     'Canonical pair/state counts include aliases, inventory/world and species artwork; only scoped counts describe candidate worn sheets.',
                     'Literal native body role is not a result of 3D renderer admission. Existing generic mesh approximations are independent of material proof.'],
            'states':records}

SOURCE_SHEET='icons/mob/clothing/'

def write_coverage_report(root,output,*,inventory_ok=False):
    report=coverage_report(root,inventory_ok=inventory_ok)
    pending=output.with_suffix(output.suffix+'.tmp')
    pending.write_text(json.dumps(report,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    pending.replace(output)
    return report
