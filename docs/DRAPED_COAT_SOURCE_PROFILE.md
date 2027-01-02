# Draped coat: exact source envelopes and hanging lower panels

Source pin: Primera `756b2da5568a2cc42aa68a8c1c3b505f83e68a93`.
The append-only `DrapedCoat` cut is intentionally limited to the two reviewed
`trenchcoat` / `trenchcoat_t` four-cardinal source layouts. It is a common
geometry, not an inference of the coat's identity, toggle or hidden palette
from one native sprite.

The existing ordinary Labcoat/Jacket paths remain unchanged. The new
profile requires all four exact opaque alpha masks, the regular human rig,
no competing Outer cut, no unresolved/borrowed directional material, and
no fractional alpha. The original composed source row remains untouched.
Mismatched source states cannot be stitched into one profile.

## Shape

- Keep the existing fitted upper rig through the authored sleeve height.
  Source-backed small upper patches recover previously unsampled pixels.
  They fit to the actual neutral physical shell, with at most one source
  cell of adjoining support, rather than projecting a floating collar.
- The last waist row (y19) has a proved middle coat run and separate
  S/N sleeve tips. A source-owned cutout ring hangs around the pelvis,
  thighs and ordinary uniform. Each panel samples its actual native
  opaque texel; transparent runs emit no panels. The hem remains open.
- The sleeve world endpoint is clipped to the final authored sleeve row.
  The first prototype incorrectly allowed a sleeve to block E(13,20),
  an actual lower source hole. This is explicitly tested.
- An inflated skirt/balloon underlay or uncertain underlying Uniform
  material lacks the necessary interaction proof; use native fallback.
  No new hidden skin/garment material or guessed opposite-coat toggle.
  Existing mesh cache reuses geometry for new palettes; no per-draw
  contour reconstruction.

## Component measurements (CPU, not D3D or live game)

| Real source | Previous Labcoat source UV | New DrapedCoat UV | New faces | Lower y20..27 nearest-visible, fully opaque torso/leg/ordinary uniform blocker |
|---|---:|---:|---:|---:|
| Open |509/619|619/619|434|160/238 → 238/238|
| Closed |571/695|695/695|507|192/280 → 280/280|

The opaque core blocker is deliberately conservative but excludes arms
and hands. It establishes that the lower coat is outside the ordinary
body/uniform shell and that every interior source gap y20..27 remains
open along its main cardinal wall. Real arms can physically occlude
hanging fabric. In a separate nearest-source test including the maximum
all-opaque arm/hand blocker, the open form improved 434→544 nearest-visible
source pixels (+113 coordinates, -3), closed 474→594 (+122, -2). Four of
these five losses are E/W y21 pixels naturally blocked by the arm/hand
geometry. The remaining open S(19,18) seam pixel is still sampled by UV;
its actual RGB also appears on 51 other nearest-visible pixels on that
source side. This is a residual stylised seam approximation, not loss
of an isolated component or unique motif. The core-only count improves
442→558 and 482→610. These measurements do not claim every upper
texel remains the nearest surface from every angle.

Reproduce source and focused alpha/UV/physical-hole tests:

```sh
python check_draped_coat_sources.py /path/to/Primera-at-756b2da
```

This composes the two real sources in three independent test palettes
and returns to the first palette (8 source turnarounds / 32 cardinals),
plus two synthetic controls. It checks exact source alpha, every opaque
texel's UV reach, lower nearest depth, open lower rays, cache reuse, mixed
toggle views, conflicting outer cuts, unresolved alternates and
incompatible underlays. It does not launch BYOND. Offscreen D3D9 Cid/pick
and earlier Assistant/Clown/accessory image regressions must be verified
separately.

The large oversized jacket and fancy fur coat are **not** enrolled by the
new contour. Those need distinct upper sleeve/collar proof; do not
stretch this lower drape or widen its exact source alpha gate.
