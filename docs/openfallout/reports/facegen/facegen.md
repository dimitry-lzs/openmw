# FaceGen — real faces for FNV NPCs

Status: **approved and merged** (user approval + review pass 2026-07-19)
Date: 2026-07-19

## The goal

Make Doc Mitchell look like Doc Mitchell:

| Vanilla reference | Our render (this milestone) | Before (baseline) |
|---|---|---|
| ![vanilla](reference-vanilla-doc.jpg) | ![ours](2026-07-19-facegen-doc-final-zoom.png) | ![before](dochead.png) |

## What was missing

- Every FNV NPC rendered the neutral race head: FaceGen geometry morphs
  (FGGS/FGGA) and texture tint (FGTS) were parsed from the ESM but never
  applied — generic face shape, pale skin, painted green-gray scalp.
- The NPC's personal head-part list (PNAM → HDPT records) was ignored —
  Doc's `BeardMustacheCurly` mustache and `EyebrowM` eyebrows never rendered.
- Eye records (ENAM → EYES) were not even loaded into the store — every NPC
  had the mesh's default eye texture.
- Hair rendered with the shared mesh's stock texture instead of the style
  texture from the hair record (`HairBalding.dds`), and its baked **cyan**
  vertex colours `(0.39, 0.99, 1.0)` tinted the whole scalp teal — the
  "green hair" mystery from the previous milestone.
- User-reported regression: hands/lower legs missing — my earlier gore-cap
  filter (`partition type >= 100`) also swallowed live limb geometry.

## How we implemented it

- **New component `components/facegen/`** — `EgmFile` (geometry morph basis,
  `FREGM002`) and `EgtFile` (texture tint basis, `FREGT003`, planar RGB
  int8 planes). Formats byte-verified against the shipped game files; the
  first N EGM deltas map 1:1 onto the NIF's N vertices (proven via the
  `.tri` headers: TRI verts == NIF verts, EGM = TRI verts + stat-morph tail).
- **`Resource::FaceGenFileManager`** — standard cached manager (absence
  cached too), registered in `ResourceSystem`.
- **`ESM4NpcAnimation::updatePartsFONV`** applies per NPC, always on
  per-instance copies (the shared template is never mutated):
  - EGM morphs on every head part, hair, and facial-hair part, with
    **recomputed normals** (quality upgrade over vanilla, which keeps stale
    normals; seam-free because these meshes have no UV splits);
  - FGTS bake: `base + Σ coeff × scale × delta`, clamped, at the **full
    1024×1024 base-texture resolution** with bilinear delta upsampling
    (vanilla bakes at 256²) — this paints Doc's warm aged skin tone;
    DDS rows are top-down vs the EGT's bottom-up grid, so rows flip;
  - PNAM head parts (mustache, eyebrows) attach to the head bone, conform
    via their own `.egm`, and tint with the NPC hair colour;
  - eyes (slots 6/7) get the EYES record's texture (`EyeBlue.dds`);
  - hair gets the hair record's style texture set (`hairbalding.dds` + `_n`)
    and a flat hair-colour vertex tint, emulating vanilla's hair shader
    (which ignores the mesh's baked vertex colours).
- **`ESM4::Eyes`** registered in the ESM store (records.hpp, esmstore, store).
- **Gore-cap filter fixed** (`components/nifosg/nifloader.cpp`): hide only
  types 100–999 (section caps 101–113, torso caps 201–213). Types ≥ 1000
  are torso *sections* — live geometry (partition dump of Doc's outfit:
  the `arms` shape mixes live 3/5 with 3000/5000, `upperbody2` mixes 7/10
  with 7000/10000) — restoring hands, lower legs, and the head's neck section.
- **Template-corruption bug fixed**: replacing shared drawables iterated a
  parent list that shrank mid-`replaceChild`, mutating the cached template
  and skipping the visible instance. Replacements now use only the parent on
  the visitor's own traversal path.

## How we tested it

- **Unit tests: 93/93** — 23 FaceGen tests + the 70 bhk regression tests,
  green after every step. Beyond the happy paths, the FaceGen suites cover
  edge cases: truncated files and truncated headers, bad magic, corrupt
  headers with implausible counts (guarded in the parsers so they throw
  instead of allocating gigabytes), zero/empty/negative coefficient sets,
  more coefficients than modes, morphing empty and shorter-than-basis
  vertex arrays, asymmetric-mode skipping, bases smaller than the tint
  basis, and a hand-encoded DXT1 block validated against the decoder
  through the public API.
- **In-engine**: Doc Mitchell close-up/back/full-body and the Prospector
  Saloon (multi-NPC regression); zero FaceGen warnings in the logs; only
  pre-existing Morrowind weather `marker_error`s.
- Every claim root-caused with binary evidence (NIF partition/vertex-colour
  dumps, ESM record scans, EGT layout statistics) before code changed.

## Performance (measured, RelWithDebInfo -O2)

All FaceGen work happens **once at NPC creation** — zero per-frame cost by
construction (no update callbacks, no per-frame code added anywhere).
Measured with temporary probes (since removed) on Doc's house and the
saloon:

| Stage | naive | shipped |
|---|---|---|
| 1024² head texture bake | 26.2 ms | **2.8 ms** (9.4×) |
| DXT base decode | per-texel via `osg::Image::getColor` | one-pass block decoder, 1.3 ms |
| 50-mode delta accumulation | — | 1.2 ms |
| FaceGen total for the head, first NPC | 67.9 ms | **35.9 ms** |
| Doc's full NPC build (meshes+shaders+FaceGen) | 144 ms | 106 ms |
| Saloon NPCs full build | 104 / 121 ms | 72 / 88 ms |

Of the remaining 35.9 ms, ~30 ms is the one-time 9.8 MB `.egt` file parse,
which the `FaceGenFileManager` caches — every further NPC sharing that head
skips it (per-NPC steady cost ≈ 6 ms). The two bake optimisations shipped:
a dedicated one-pass DXT1/3/5 decoder (replacing per-texel `getColor`,
which re-decoded each 4×4 block sixteen times), and row-hoisted bilinear
delta upsampling (one lerp per texel instead of three, with precomputed
column indices/weights). Memory: parsed basis files live in a standard
expiring resource cache; baked head textures are per-NPC RGBA8 (~5 MB GPU
each with mipmaps), unavoidable since every face is unique.

## Progression

| FGTS bake (no facial hair yet) | + mustache/brows/eyes | back view |
|---|---|---|
| ![tint](2026-07-19-facegen-doc-tint-zoom.png) | ![final](2026-07-19-facegen-doc-final-zoom.png) | ![back](2026-07-19-facegen-doc-back-final.png) |

Full scene: ![fullbody](2026-07-19-facegen-doc-fullbody.png)
Saloon regression: ![saloon](2026-07-19-facegen-saloon-final.png)

## Known remaining deltas vs vanilla

- Vanilla's promo render shows slightly brighter silver hair; our tint uses
  HCLR `BF B7 B7` exactly. In-game vanilla is closer to ours.
- The FO3 "Hair" shader's `_hl` highlight-mask modulation is approximated by
  a flat tint (no per-strand highlight mask yet) — candidate follow-up.
- **Doc standing through the chair** (visible in the full scene): confirmed
  by an ESM scan — his spawn sits beside an `XMarkerHeading` (7 units away)
  with a `Chair01F` FURN record 35 units away. Vanilla's AI package seats
  him in that chair via its furniture marker with a sit animation; we don't
  simulate AI packages, furniture use, or animations yet, so he T-poses at
  his editor spawn point. Same root cause as the T-pose — belongs to the
  animations/AI milestone, not a rendering defect.
- The parked items are unchanged: T-pose (animations milestone), creatures,
  female head-list fallback at Trudy's spawn (pre-existing).

## Review (pre-merge)

Full review pass over the working tree (correctness, template/instance
safety, performance, style, tests) on 2026-07-19. Verified: no probe or
debug leftovers, all new files clang-format clean, the template-safety
model matches the engine's cloning semantics (`SceneUtil::CopyOp`
deep-copies only `RigGeometry`; every other drawable is shared with the
cached template). Findings, all fixed during review:

1. **Template mutation (latent cross-NPC bug)** — the eye/hair style
   texture visitor swapped statesets *in place* on drawables. Safe for
   per-instance `RigGeometry`, but on shared plain drawables the first
   NPC's eye/hair texture would leak into every later NPC using the same
   mesh template. Now: in-place only for `RigGeometry`; plain geometry
   gets a per-instance clone swapped in under the visitor's own node path
   (the same pattern the morph/tint visitors already used).
2. **Skinned-mesh coverage gap** — the hair-colour vertex tint skipped
   `RigGeometry` drawables entirely (`RigGeometry` is not an
   `osg::Geometry`), so a skinned hair or beard mesh would render
   untinted. Now tints a per-instance copy of the rig's source geometry.
3. **Bounds hardening** — `EgmFile::applyDeltas` read past the delta
   arrays if a mesh had more vertices than the basis (the engine-side
   caller guarded this; the component itself did not). Now clamped, with
   a unit test.
4. Minor: identical drawable-replacement bookkeeping deduplicated into a
   shared `ReplaceDrawablesVisitor` base; an all-zero shape-coefficient
   NPC no longer pays for pointless vertex copies and normal
   recomputation; unused member removed; CHANGELOG indentation fixed.

After the fixes: clean build, 93/93 tests, in-engine recheck of Doc
Mitchell renders identically to the approved screenshots:

![post-review recheck](2026-07-19-facegen-review-recheck.png)

## Commits

The NPC-side wiring shares visitor infrastructure (one file, one shared
base class after review), so it ships as one cohesive commit rather than
the two originally planned:

1. `Add FaceGen EGM/EGT basis file parsers` (components/facegen + tests,
   incl. the DXT decoder and corrupt-header guards)
2. `Keep FO3 dismemberment torso sections visible` (nifloader partition fix)
3. `Give FNV NPCs their FaceGen faces, facial hair and eye/hair textures`
   (FaceGenFileManager, ResourceSystem, esm4npcanimation wiring,
   ESM4::Eyes store, CHANGELOG)
4. Docs: this report, `ROADMAP.md`, repo `CLAUDE.md`
