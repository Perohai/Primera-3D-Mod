# Worn backpack model: source and acceptance gates (dev WIP)

The source revision is Primera `756b2da5568a2cc42aa68a8c1c3b505f83e68a93`.
This is a material/mesh for known worn artwork, not an outfit, job or inventory
lookup. The code never selects a hidden actual equipment identity. No server
changes, client installation, native GPU or live-session PASS is asserted here.

Exact overprints from a later flat layer and their independent renderer checks are documented in [BACKPACK_SURFACE_PAINT.md](BACKPACK_SURFACE_PAINT.md).

## Source receipts and fail-closed gate

Source: `icons/mob/clothing/back/backpack.dmi`. The separate material is limited
to the exact four-cardinal groups of `backpack`, `satchel-norm`,
`satchel-leather`, `duffel`, `messenger`, `messenger_clown`,
`messenger_hydroponics`, `backpack-clown`, and `duffel-clown`, anchored on a
complete ordinary human's received
32×32 sprite. Exact source hashes are in `character_backpack.h`; every alternate
is decoded from the existing DMI1 resource, verified by hash, and the full
normalized received RGBA must equal the corresponding decoded frame.

The raw-corpus review covered all 2,528 pinned DMI files and 207,813 native
32×32 frames. The canonical SHA256 of sorted paths, raw SHA256 contents and
byte lengths is `a281c23d73b7806bb183c3cd32d035a0c480569f901a5169572cea0e7edcb400`.
The layer generator emits `PRIMERA_BACKPACK_CORPUS_VERIFIED` only for that
exact corpus. Missing/old proof, changed assets, a partial corpus, wrong
facing, transformations/tint, competing back control, duplicate bag, or later
incompatible cover do not authorize the separate accessory role. An ambiguous
or altered final accessory row cannot become a different textured mesh; the
normal native appearance is retained if this cannot be drawn faithfully.

The Messenger S frame is identical for all three variants (15 visible texels).
For that **observed S receipt only**, the N/E/W neutral approximation uses the
complete finite set of three source alternatives: common identical RGBA is
kept, differing visible RGB gets the dominant actual observed strap swatch,
and alpha is the maximum of the three exact source alternatives. S remains
byte-exact; no ordinary/clown/hydroponics identity is inferred from S. The
remaining N/E/W ambiguity comprises respectively 70/17/16 uncertain visible
texels, including 10/3/3 possible alpha differences. This approximation has a
separate role/aggregate opacity counter. Exact unique N/E/W source receipts
do not use the hidden union. Top/bottom closure is likewise explicit stylised
source-bounded art, not native authored overhead imagery.

## Geometry and native picking

Old role IDs and material rows 0–14 are preserved. Backpack material is row15;
Headset row16 is reserved for the separate ear accessory work. Existing
materials/parts do not receive the promoted bag a second time. Backpack wall
patches sample exact directional source texels. Adjacent authored patches
share boundary positions; straps fit to actual point-alpha body and clothing
cross-sections rather than disappearing inside the coat. The rear body and
hip satchel shapes are separately fitted. Two source-bounded neutral closure
surfaces are artistic, not a claim of a watertight physical model from
unseen source art. Mesh work is on the appearance cache miss only, with shared
vertex support lookups memoized. Draw uses the existing omnidirectional
character projection, native click coordinate and owner Cid path.

## Gates performed

- Portable `check_character3d.cpp`: original body, eye, pose, atlas, textile and
  control checks plus separate backpack material/geometry, old prefix and
  bounded-opacity checks. `test_character_layers.py`: digest mutation / extra
  source / absent proof gate and all prior source tests.
- Exact CPU source fixtures: 208 synthetic actors with pinned authored source
  layers, M/F ordinary body, four native directions, with/without outer coat.
  192 model-ready including 112 positively enrolled bag meshes, 12 Messenger
  S variant-approximate receipts, and 80 negative/unchanged no-mesh contexts.
  16 intentionally conflicting same-owner later Detail RGBA cases reject the
  new mesh via ExactShell. No-proof build retains all as old behavior.
- Production CPU slices of prepareCharacter, drawCharacter, pickTriangles:
  1,536 positive native actor Cid/opaque-coordinate octant samples, including
  896 positive focus samples on actual nearest submitted bag surfaces; no
  transparent/empty-native-mask/nearer-owner negative hits. All 112 promoted
  bag old atlas prefixes match the corresponding bag-free actor. Warm cache
  retains all 208 references, removal/rebuild clears each of the 112 bag
  meshes without altering the underlying atlas. All 80 legacy contexts preserve
  old atlas-prefix bytes; all 640 legacy projected triangle/source-texel UV/pick
  samples match the prior source. In the no-proof mode all 208 atlas prefixes
  and 1,664 projected source-texel UV/pick samples match old source. CPU-only
  cold cache median ~1.2 ms/p95 ~2.34 ms, warm median ~0.22 us in the measured
  cloud fixture, not a native FPS/driver benchmark. This is a deterministic
  source-only fixture, not an observation of a live BYOND actor.
- In the prior independent 3D-fit research: all 80 natural cardinal
  object/body/coat combinations sampled every authored visible wall texel;
  neutral Messenger control group did not lose or move common covered
  surfaces, with conservative additional occlusion explicitly measured.
  Elevated/oblique views may have natural occlusion. Geometry is visual,
  not physical measurement of a real bag.

## Still pending before a stable occupation release

Windows stock D3D9 build, offscreen captures, actual native F9 toggle and
live-game quality/performance; actual Assistant complete visible receipts
also require independently verified head/ear geometry, outfit dynamics
and all body fit variants. This change is an intermediate source candidate,
not a complete Assistant or Clown release.

## Clown rear-bag source expansion (dev)

Two additional exact on-body rows, `backpack-clown` and `duffel-clown`,
use the existing reusable rear accessory profile (not occupation lookup).
Eight new source raw keys were unique in the already reviewed exact full
DMI corpus, so the pin/digest is unchanged. The Clown backpack has ten
source-proven alpha-78 edge/shadow texels, counts S/N/E/W 0/2/4/4. Only
that exact group permits those exact counts and values; all older source
groups retain 0/255, all decoded RGBA identities and received-source checks
remain required, and native material alpha is retained. D3D9 translucent
blending/occlusion remains an explicit native gate.
The geometry produces 268 and
319 wall/cap patches respectively; all 32 natural-cardinal source cases
(M/F and optional coat) retained all authored wall texels. This only covers
the two additional item source identities. Clown female fitted uniform,
oversized shoes, mask geometry and actual native acceptance are separate
work; the default mask hides the equipped headset in the native ear slot
pipeline, and mask-off controls are distinct.

Actual production CPU preparation/projection controls on pinned Clown source
receipts: all 64/64 supported M receipts now have a separate bag, including
both exact new identities. The 64 F expected female-fit cases are still
rejected by the existing unfitted-uniform source gate; replacing only that
uniform with its exact authored raw image in a clearly counterfactual fit
control makes 128/128 ready with a separate bag. This is not a female-fit
acceptance. All 512 ordinary and 1,024 counterfactual octants preserve the
native opaque owner coordinate and a focused nearest bag pick; no negative
hit succeeds. Each admitted Clown backpack has 10 distinct alpha-78 source
wall patches (one per texel, no duplicate), exact decoded alpha/RGB on all
four atlas sides, and the two closure surfaces sample opaque source texels.
In M/F with/without coat, independently comparing the original source-over
material against one exact alpha-78 patch over the corresponding underlying
material gives 40/40 source texel matches; all 40 appear on nearest natural
cardinal surfaces. These CPU controls do not simulate driver blending,
translucent overlapping actors, native click dispatch or live gameplay.
