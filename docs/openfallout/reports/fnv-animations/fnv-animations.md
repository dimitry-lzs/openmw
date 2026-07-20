# FNV animations, milestone 1: standing idle playback

Branch `feature/fnv-animations`. Goal: make FNV NPCs play their vanilla
standing idle (`mtidle.kf`) — the first animation ever played on the ESM4
NPC path, and the foundation every later animation milestone (locomotion,
combat stances, furniture, dialogue) builds on.

## What was missing

- `components/nifosg` could load only Morrowind kf files
  (`NiSequenceStreamHelper`); Bethesda Gamebryo kf files (one
  `NiControllerSequence` root whose controlled blocks name their target
  bones directly) were rejected, so no FO3/FNV animation existed at all.
- No evaluator existed for `NiBSplineCompTransformInterpolator` — FNV
  stores most bone tracks as int16-quantised B-splines (52 of the 60
  transform tracks in `mtidle.kf`).
- ESM4 NPCs were render-only statues: no animation source, no
  `CharacterController`, skeleton permanently inactive.
- Four engine-level obstacles surfaced during wiring (each root-caused
  in-engine, below): the rig controller set embedded in `skeleton.nif`,
  the object path never activating skeletons, the private skeleton
  fragments embedded in every part NIF, and FNV's second (root-relative)
  skin convention that OpenMW's skinning pipeline did not support.

## How we implemented it

Components layer (generic, benefits any BGS content):

- `components/nifosg/bspline.{hpp,cpp}` — `BSplineTransform`: clamped
  uniform cubic B-spline sampler over `NiBSplineData`'s shared int16
  compact control points (`value = p/32767 × halfRange + offset`; handles
  are element offsets; quats stored w,x,y,z and renormalised). Channel
  data is copied at construction so records can die with the NIF file.
- `components/nifosg/nifloader.cpp` — `loadKf` now recognises a
  `NiControllerSequence` root; `loadControllerSequence` synthesises the
  engine's text keys (`"<sequence name>: start/stop"`, `EndLoop` → the
  loop region) and builds one `KeyframeController` per controlled block,
  dispatching on interpolator type. Two conventions discovered in the
  data are handled here:
  - **Constant tracks**: kf blocks use *data-less*
    `NiTransformInterpolator`s to pin bones at a default pose; a null key
    map means "channel absent" to the engine, so the controller
    synthesises single-key channels, guarded against Bethesda's
    "unused channel" float sentinels.
  - **Accumulation root**: every FNV kf declares `accumRoot="Bip01"` and
    *does not animate it* — vanilla's accumulation system owns that bone
    (pinned at the actor origin for stationary animations) while
    `Bip01 NonAccum` carries the standing height (z ≈ 66.3 in `mtidle`).
    Left at its skeleton rest transform (z 67.77) the whole rig hovers
    exactly that far above the ground — the "possessed" float. The loader
    now pins an unanimated accum root with a constant zero-translation
    track (rotation/scale left at rest via the sentinel convention).
- `components/nifosg/controller.{hpp,cpp}` — `ControllerFunction` can be
  built from a `NiControllerSequence` (phase pinned to 0: the stream
  field is unread for Bethesda NIFs and defaults to 1);
  `KeyframeController` gains constructors for both interpolator types and
  falls through to the B-spline sampler in
  `getTranslation`/`getCurrentTransformation`.
- `components/sceneutil/riggeometry.{hpp,cpp}` —
  `RigGeometry::normalizeSkinTransform()` plus `getTransform()` /
  `getBoneInfo()` accessors. FNV ships **two skin conventions**: body and
  armour parts are model-space skins (overall `NiSkinData` transform ≈
  identity — the only kind the skinning pipeline supports, since it
  applies that transform after bone blending), while head and hand parts
  are *root-relative* skins — verts and inverse binds live in a frame at
  the part's bind position, recorded as the overall transform (for
  `headhuman.nif`: translation (0.004, −0.29, −112.84), rotation
  identity to 1.7e-7, scale 1). `normalizeSkinTransform()` rewrites a
  root-relative skin as the exactly equivalent model-space skin: bake
  `inverse(transform)` into a fresh copy of the source verts (normals and
  tangents rotated and renormalised), fold the transform into every
  inverse bind matrix (`invBind' = transform × invBind`), and set the
  overall transform to identity. Bone-space vertex positions are
  invariant under the rewrite, so the per-bone bound spheres stay valid.
  Near-identity transforms (export float noise, ≤ 2e-7 observed) pass
  through untouched, and shared template data is replaced, never mutated.

Engine layer (`apps/openmw`):

- `mwclass/esm4npc.hpp` — `useAnim() = true` puts ESM4 NPCs on the
  object-mode `CharacterController` path, which plays the "idle" group
  looping and pins accumulation.
- `mwrender/esm4npcanimation.cpp` — four fixes wired in order:
  1. `RemoveControllerCallbacksVisitor` strips the 65 embedded
     `NiTransformController`s (plus vis/morph/bone-LOD controllers) that
     FNV's `skeleton.nif` carries — the Gamebryo export rig's controller
     set, which Animation's controller-source assignment would otherwise
     wake to override every bone.
  2. `attachSkinnedPart()` replaces whole-file instancing for skinned
     parts: FNV part NIFs embed private skeleton fragments (duplicate
     bone-named chains) that the skin silently bound to instead of the
     master, animated skeleton. Only the `RigGeometry` drawables are
     kept, re-hung with their inherited state rebuilt as plain groups,
     and each rig is passed through `normalizeSkinTransform()`.
  3. The skeleton is explicitly set Active after adding the animation
     source — the object path never toggles it, and an inactive skeleton
     prunes the very update traversal that runs the bone controllers.
  4. The idle source is `meshes/characters/_male/locomotion/mtidle.kf`
     (sequence name "Idle" → group "idle"; 60 transform tracks).

## How we tested it

Unit tests (18 new; suite green at every step — 1475 of 1483 pass, the 7
failures are upstream `MiscToEulerAnglesZYX` gimbal edge cases confirmed
pre-existing on the pristine tree via `git stash`):

- `nifosg/testbspline.cpp` (7): constant reproduction, clamped endpoints,
  convex-hull/monotonicity, invalid and out-of-bounds handles, degenerate
  control-point counts, quaternion normalisation.
- `nifosg/testkeyframeloader.cpp` (7): sequence loading with synthesised
  text keys and loop region, constant-track defaults, unsupported-track
  skipping, B-spline sampling through the controller, degenerate files,
  accum-root pinning when unanimated, accum-root left alone when the
  sequence animates it.
- `sceneutil/riggeometry.cpp` (4): the full root-relative rewrite under
  rotation+scale+translation including the skinned-output invariance for
  arbitrary bone poses, near-identity pass-through, template-sharing
  safety across the copy constructor, missing-data tolerance.

In-engine verification (Doc Mitchell's house and the Prospector Saloon):

- The B-spline sampler was validated against the real `mtidle` data with
  a runtime probe before wiring (channel layout, handle semantics,
  dequantisation, unit quats).
- The two-skin-convention diagnosis was confirmed numerically: after
  normalization the head part's folded spine2 inverse bind equals the
  body parts' native model-space spine2 inverse bind
  ((−88.6203, −18.4898, 0)) to the last digit, and the previously
  bounds-culled hand rigs (`LeftHand`/`RightHand`, root-relative skins
  too) reappear at the wrists.
- The accum-root diagnosis was confirmed from the assets: skeleton rest
  `Bip01` = (0, 0.657, 67.771); `mtidle.kf` and `h2hidle.kf` both declare
  `accumRoot="Bip01"`, animate only `Bip01 NonAccum` (z envelope
  66.25–66.33 and 60.49 respectively), and carry no `Bip01` track.
- Screenshot evidence below: FaceGen identity preserved (crop-compared
  against the approved FaceGen milestone shots), both hands present,
  feet on the ground in both cells, idle motion alive (pixel-diff between
  frames 1.3 s apart: 100–490 k changed pixels), loop seam smooth (8-frame
  burst spanning the full 4 s loop shows continuous moderate inter-frame
  diffs, no single-frame snap).
- All temporary probes were removed; a final probe-free build passed the
  full suite and re-verified both scenes (this build produced the "after"
  screenshots).

## Measured performance (RelWithDebInfo, Apple M2, 1280×720)

One-time costs, measured with temporary probes (since removed):

| Stage | Cost |
|---|---|
| Skin normalization, all root-relative rigs of one NPC | **186 µs** |
| Idle wiring incl. first `mtidle.kf` load + controller clone | 1.6–3.0 ms |
| Idle wiring for the next NPC (kf cached) | **31 µs** |
| `updateParts` (pre-existing: part templates + FaceGen, first NPC) | 98–235 ms |

Per-frame cost: the idle adds 61 `KeyframeController` evaluations per NPC
per frame plus re-skinning of ~10 rigs (previously skinned once and
frozen). Measured with vsync off: **~145 fps** in Doc's house (1 animated
NPC), **~180 fps** in the saloon (2 animated NPCs) — 5.6–6.9 ms frame
times against the 16.7 ms budget of 60 Hz. Model-space skins skip
normalization entirely, and the normalization itself has zero per-frame
cost by construction.

## Screenshots

Before: the two skin-convention defects — the head skin renders 112 units
below its bones (the visible "egg" is the bald-scalp hair cap over a
missing face) and both sleeves end in stumps (the hand rigs'
displaced bounds culled them entirely):

![before](before-egghead-nohands.png)

After the skin normalization, same camera — face, mustache tracking, both
hands (the hover was fixed separately, next shot):

![after skin fix](after-skinfix-same-camera.png)

After the accum-root pin: grounded at eye level, exactly how the vanilla
conversation framing looks:

![after grounded](after-grounded-doc.png)

Hands close-up:

![hands](after-hands-closeup.png)

Saloon: grounded, textured, animated NPC (second NPC out of frame):

![saloon](after-grounded-saloon.png)

Idle motion across the loop boundary (0.7 s apart, spanning the seam —
continuous breathing sway, no pose snap):

![idle motion](idle-motion-strip.png)

FaceGen identity reference: compare the head above against
`../facegen/` (approved milestone shots) — same balding pattern, grey
side hair, mustache, complexion.

## Known remaining deltas / follow-ups

- Only the neutral standing idle plays; locomotion, turning (real root
  accumulation for sequences that *do* animate `Bip01`), combat stance
  idles, `idleanims/` specials, furniture/sitting (Doc's chair) and
  dialogue/head-tracking are later milestones.
- Finger bones hold the rest pose (`mtidle` carries no finger tracks) —
  matches vanilla.
- Non-transform tracks (`NiVisController`, `NiGeomMorpherController`,
  `NiFloatExtraDataController` head-track) are skipped; as a result the
  gore meat caps render (hidden inside the body/head) instead of being
  vis-hidden. Harmless now, needed for dismemberment later.
- The untextured humanoid visible in some wide test shots is the
  *template player's own third-person body* (Morrowind path, no Morrowind
  assets in the FNV template) — pre-existing, unrelated to this feature.
- `NiControllerExtraData` remains unregistered (no warnings observed).
- Female NPCs currently animate with the `_male` skeleton tree (vanilla
  FNV shares the rig; verified working in the saloon).

## Review

Full pass over the branch diff (correctness, template/instance safety,
performance, code quality, test coverage) on 2026-07-20, after probe
removal, on the final build. Outcome: **approved for merge.**

- No probe or debug leftovers; all touched files clang-format clean in
  the new regions. One finding fixed during review: an Apple-clang-format
  continuation-indent churn hunk on upstream code (`controller.cpp`
  FlipController loop) had slipped into the diff and was reverted.
- Template/instance safety verified end to end: `normalizeSkinTransform`
  replaces shared `InfluenceData`/source geometry instead of mutating it
  (covered by a dedicated test through the copy constructor);
  `attachSkinnedPart` re-adds `TemplateRef`s for kept rigs; the loader's
  synthetic accum-root interpolator is a stack record whose channel data
  the controller copies.
- Thread safety: the only new statics are immutable function-local
  fallbacks (`getBoneInfo`/`getTransform`), initialised via C++ magic
  statics.
- Suite green (1475/1483; the 7 failures are upstream
  `MiscToEulerAnglesZYX` gimbal cases, confirmed pre-existing on the
  pristine tree), and the final probe-free build was re-verified in-engine
  in both test cells.

Follow-up observations (not blockers, noted for later milestones):

- Each NPC's cloned `KeyframeController`s duplicate the B-spline channel
  data (~80 KB per NPC for `mtidle`); if NPC counts grow, the channels
  could move behind a shared pointer.
- ESM4 skeletons stay permanently Active (mechanics actors toggle theirs
  by distance), so off-screen NPCs keep updating bone matrices — revisit
  when NPCs graduate to mechanics actors for locomotion.
