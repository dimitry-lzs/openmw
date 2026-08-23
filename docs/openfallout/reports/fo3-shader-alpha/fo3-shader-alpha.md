# FO3/FNV no-lighting shapes: vertex-alpha blending without an NiAlphaProperty

Fix found during the navmesh milestone's final review: a solid black
rectangle under the gurney in Doc Mitchell's exam room. Not caused by the
navmesh branch (present in `reports/fnv-furniture/doc-seated-room.png`,
committed on `main` before the branch; no rendering code changed on the
branch, committed or not).

## What was missing

`Clutter\Hospital\Gurney01.NIF` carries two shapes. `Gurney01:1` is the
gurney. `Gurney01:2` is a flat 48-vertex plane 0.2 units above the origin
with the gurney's footprint (±72 × ±32), black vertex colours at alpha 0.6 on
the 28 inner vertices and alpha 0 on the 20 outer ones — Bethesda's baked
blob shadow (the BSA also ships `gurney01noshadow.nif`). Its material is:

- `BSShaderNoLightingProperty`, type 33, **no texture**, shader flags
  `VertexAlpha | Empty | RemappableTextures | Decal | DynamicDecal |
  ZBufferTest` (`0x8e000048`);
- `NiMaterialProperty` with black emissive;
- **no `NiAlphaProperty`**.

OpenMW blended a shape only when it had an `NiAlphaProperty`, and for FO3
files it never even collected the shader property into the drawable's
properties (FO3 keeps it in the node's property list; Skyrim and later attach
it to the geometry, which is the path the loader handled). So the plane drew
opaque: `bs/nolighting` output black at alpha 0.6 into a framebuffer with
blending off.

The asset data fixes the intended blend mode. Bethesda's properly authored
decals of this kind (a BSA-wide census, below) use either multiply blending
(`ZERO, SRC_COLOR`, grey vertex RGB) or standard alpha blending
(`SRC_ALPHA, ONE_MINUS_SRC_ALPHA`). The gurney's vertex RGB is all zero and
only its alpha varies, so multiply blending would give exactly the solid
black we had; only `SRC_ALPHA, ONE_MINUS_SRC_ALPHA` makes the data mean
anything.

### Census (all 14,881 NIFs in `Fallout - Meshes.bsa`; workspace `tools/nifprops.py --census`)

| Class | Shapes |
|---|---|
| `BSShaderNoLightingProperty` shapes in total | 6,305 |
| …with an `NiAlphaProperty` | 5,828 |
| …**VertexAlpha flag, no `NiAlphaProperty`** (the bug) | **197** |
| …of those also Decal-flagged (gurneys, tunnel-mouth planes, planetarium domes) | 10 |
| Decal-flagged with `NiAlphaProperty`, multiply blend `0x1043` | 336 |
| Decal-flagged with `NiAlphaProperty`, alpha blend `0x10ed` | 322 |
| `BSShaderPPLightingProperty` (lit) with VertexAlpha flag, no `NiAlphaProperty` | 19 |

Every one of the 197 is a translucent overlay: the five hospital gurney
variants, light beams (`effects/ambient/fxlightbeam*`), lamp glows
(`clutter/lights/*`), window glass (`dungeons/nv_goodsprings/nvgs_gs_rmcorinwindow*`,
`nvgsrmwallglass.nif`), fx (mist, dust, fire, force fields), HUD scopes and
the metro tunnel-exit darkening planes. The 19 lit cases are LOD buildings
and shacks — opaque structures with a stray flag — and are left alone.

## How it was implemented

- `components/nif/property.hpp`: `BSSFlag1_VertexAlpha` (bit 3) and
  `BSShaderProperty::vertexAlpha()`.
- `components/nifosg/nifloader.cpp`:
  - `collectDrawableProperties` now collects `BSShaderNoLightingProperty`
    from the FO3 node property list (only that type: collecting the lit
    property would activate the loader's existing specular gating for
    8,856 lit shapes without the Specular flag — probably correct, but a
    game-wide visual change that needs its own verification).
  - `applyDrawableProperties`: a no-lighting shape with the VertexAlpha flag
    and no `NiAlphaProperty` anywhere in its property chain gets
    `SRC_ALPHA, ONE_MINUS_SRC_ALPHA` blending in the transparent bin. An
    `NiAlphaProperty`, when present, still decides everything. The shape's
    Decal flag now also gets the polygon offset the loader already applied
    for the same bit on Skyrim shader properties.

The shader side needed nothing: `bs/nolighting.frag` already multiplies the
vertex colour alpha (`colorMode` = ambient-and-diffuse → `passColor`) and
the falloff into the output alpha.

## How it was tested

- `components-tests`, `NifOsgLoaderFO3ShaderFlagsTest` (6 new cases): blend
  applied with the flag and no alpha property; not applied without the flag;
  an `NiAlphaProperty` with blending off wins over the flag; the lit shader
  property is untouched; decal flag adds/omits the polygon offset. 1,548
  tests pass; the 7 `MiscToEulerAnglesZYXQuatTest` failures are pre-existing
  on this machine (identical with the change stashed). `openmw-tests`: 495
  pass.
- In engine, `./play.sh --gurney-shadow` (new scenario, same vantage for
  both shots). Rug brightness measured from the screenshots, mean RGB:
  under the gurney **before (2, 1, 1)** → **after (54, 36, 28)**; rug just
  outside the footprint (90, 70, 60). The shadow now darkens the rug to
  ~50–60% with the weave visible through it and fades at the rim, which is
  what alpha 0.6 → 0 over black should look like. Engine log: no new
  warnings.

## Measured performance

Load-time only: one flag test per FO3 no-lighting shape while the NIF is
turned into a scene graph, and one `BlendFunc`/`PolygonOffset` state
attribute shared through `shareAttribute`. No per-frame cost beyond the
blended draw the game engine also pays for these shapes; they were drawn
before too, just opaque. The 197 shapes now sort in the transparent bin.

## Screenshots

Before — the shadow plane drawn opaque:

![Before](2026-08-23-fo3-shader-alpha-gurney-before.png)

After — blended through its vertex alpha:

![After](2026-08-23-fo3-shader-alpha-gurney-after.png)

Crops of the same region:

![Before, crop](2026-08-23-fo3-shader-alpha-gurney-before-crop.png)
![After, crop](2026-08-23-fo3-shader-alpha-gurney-after-crop.png)

## Known remaining deltas / follow-ups

1. Only the gurney was verified on screen. The other 192 shapes in the
   class (light beams, window glass, lamp glows) get the same state by the
   same rule; the census says they are all translucent overlays, but none
   was looked at. (The Goodsprings-kit windows are not in Doc's house,
   which uses the `NV_CraftsmanHomesInterior` kit; a `dungeons/nv_goodsprings/`
   interior is the cheapest next check.)
2. The loader's `BSShaderPPLightingProperty` case in
   `applyDrawableProperties` (`specEnabled = shaderprop->specular()`) is
   dead for FO3 files for the same collection reason; 8,856 lit shapes lack
   the Specular flag and currently get specular anyway. Separate change,
   separate verification.
3. Decal polygon offset is applied for FO3 no-lighting decals only; lit
   decals (`BSShaderPPLightingProperty` + Decal, 5 shapes in the census)
   still draw without it.
4. One still from the first post-fix launch showed Doc Mitchell seated
   with no hair and a flat-shaded head (`screenshots/2026-08-23-gurney-shadow-after.png`,
   ~8 s after launch). Three further launches filmed at 500 ms for 30 s
   each (`screenshots/filmstrip-gurney-hair*`, 180 frames, head crops
   inspected) all show hair from the first frame through the seated loop
   and the stand-up. Hair uses the lit shader, which this change does not
   touch. Unexplained, not reproduced; recorded rather than dismissed.

## Review

Pre-merge pass over the whole change (`components/nif/property.hpp`,
`components/nifosg/nifloader.cpp`, `apps/components_tests/nifosg/testnifloader.cpp`),
re-read after the branch was rebuilt.

- **Correctness.** `BSSFlag1_VertexAlpha` is bit 3 of `mShaderFlags1`,
  read through the shared `BSShaderProperty` accessor next to `specular()`,
  `hair()` and `decal()`, which are the same bit layout. The blend constants
  passed to `handleAlphaBlending` are NIF blend-mode indices, not GL enums:
  6 → `SRC_ALPHA` and 7 → `ONE_MINUS_SRC_ALPHA` in the loader's own
  `getBlendMode`, so the call means what the comment says. The
  `!hasAlphaProperty` guard is set inside the same property loop and read
  after it, so an `NiAlphaProperty` anywhere in the collected chain still
  decides blending on its own — including the case where it disables it.
- **No double handling.** `BSShaderNoLightingProperty` was already handled
  for its texture set in `handleProperty`; the new case is in
  `applyDrawableProperties`, which walks the separately collected drawable
  property list. The two do not overlap, and the record is now collected
  only for this type — the lit property is deliberately left out to avoid
  turning on specular gating for 8,856 shapes as a side effect.
- **Morrowind and Skyrim regression.** `RC_BSShaderNoLightingProperty` is an
  FO3/FNV-era record: Morrowind files cannot contain it, and Skyrim-era
  files carry their shader property on the geometry rather than in the node
  property list, so neither reaches the new branch. Nothing else in the
  property loop changed.
- **Template/instance safety.** The `BlendFunc` and `PolygonOffset` go
  through `shareAttribute`, matching how every other blended shape in the
  loader gets them; no cached stateset or drawable is mutated in place.
- **Performance.** Load-time only, as measured above: one flag test per FO3
  no-lighting shape and one shared state attribute. The 197 affected shapes
  move into the transparent bin, which is the cost the game pays for them
  too.
- **Test coverage.** Six loader cases cover both directions of both flags
  plus the `NiAlphaProperty` override and the lit-shader exclusion. What
  they cannot cover is the on-screen result, which is why the rug brightness
  was measured from the frames instead.
- **Code quality.** `clang-format` clean; the comment states the game-side
  reason and names the mesh the numbers came from.

**Verdict: ready to merge**, with the report's known deltas unchanged —
one of the 197 shapes was looked at on screen, and the unexplained
single-frame hair observation stays recorded rather than dismissed.
