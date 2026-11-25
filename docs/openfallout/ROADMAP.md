# OpenFallout Roadmap — toward a fully playable Fallout: New Vegas

This fork drives OpenMW toward running Fallout: New Vegas natively. This file
is the single progress tracker: every merged feature updates its area's
checklist and percentage, and links its report under
[`docs/openfallout/reports/`](reports/). Percentages are honest engineering
estimates of *player-visible* completeness, not lines of code.

**Overall progress: ~26%**

`████████░░░░░░░░░░░░░░░░░░░░░░` (foundation and rendering strong; the
simulation has its first working piece — the game's own scripts run)

## Foundation

- [x] **Data formats — 92%**: ESM4 record loading, BSA v104 archives,
  NIF 20.2.0.7 meshes, DDS textures (upstream OpenMW work plus fork fixes).
  The script subrecords (`SCHR`/`SCDA`/`SCTX`/`SLSD`/`SCVR`/`SCRV`/`SCRO`)
  are now read by one shared parser instead of three divergent copies, and
  `REFR` keeps its `XPRM` primitive; `SCPT`, `QUST` and `GLOB` have stores
  ([reports/fnv-scripting](reports/fnv-scripting/fnv-scripting.md)).
  Remaining: less-common record types as gameplay systems start needing them
  — `FACT`, `MESG`, `NOTE`, `PERK` and `RCPE` are named by scripts today.
- [x] **World rendering — 75%**: interior and exterior cells render with
  statics, lighting, and FO3-era BSShader materials (skin/hair shader fixes:
  see [reports/facegen](reports/facegen/facegen.md) and the NPC milestone;
  no-lighting shapes blended through their vertex-alpha flag, so baked
  blob shadows, light beams and glows no longer draw as solid sheets:
  [reports/fo3-shader-alpha](reports/fo3-shader-alpha/fo3-shader-alpha.md)).
  Remaining: distant LOD/terrain polish, weather/imagespace effects, water.
- [x] **Physics & collision — 80%**: native bhk Havok→Bullet collision with
  layer filtering (`feature/bhk-collision`); NPCs are physics actors with
  BSBound half-extents, ground-clamped and collidable, and the navmesh
  digests bhk convex hulls
  ([reports/fnv-locomotion](reports/fnv-locomotion/fnv-locomotion.md)).
  Remaining: `animateCollisionShapes` support and ragdoll/constraints.
- [x] **Navmesh — 70%**: FNV's hand-authored `NAVM` records are parsed,
  indexed by cell and fed to the navmesh builder as a walkable surface in
  their own right, rasterized under their own filter rules (no slope or
  ledge filtering — 3.04% of vanilla triangles are steeper than OpenMW's
  46° limit and are meant to be walked). In interiors, collision may then
  only block: it can no longer invent floor, so the navmesh no longer puts
  polygons on beds and tables
  ([reports/fnv-navmesh](reports/fnv-navmesh/fnv-navmesh.md)). Navmesh
  build is ~20% cheaper per cell; the store costs 18 MiB.

  The actor side needed fixing too, and the first version of this entry
  claimed it was done when it was not: the furniture package's walked
  approach still stepped onto the chair, its stand-up slid the actor 70–80
  units sideways, and its "collision off" had never been in effect
  (`Actors::update` re-enabled it every frame). Now measured per frame over
  repeated approaches rather than sampled: the walked leg stops before
  contact (a swept sphere a stride ahead), the last stretch is walked with
  collision genuinely off (`CreatureStats::setNoclip`), the stand-up follows
  the exit animation onto the marker and walks off to walkable ground only
  when the marker is not standable, and an actor the content placed on a
  seat starts seated instead of being lifted onto the chair by collision.

  This closed one of the three gaps the furniture milestone recorded and
  corrected the other two. The mesh being "smaller than vanilla" is mostly
  erosion by the agent radius, which is *correct* for a centre-point
  navmesh and must be kept. And **both cells named as having no navmesh at
  all do generate one**, before and after this work — `GreenRoom` walks
  fine. Remaining:
  - **Ten interiors of 358 are disconnected by erosion** (`Gomorrah01`,
    `2EOVault21`, `HiddenValley01`, `Vault11a` among them): a corridor
    narrower than two agent radii closes and splits the room. Measured by
    `tools/naverode.py`; the fix is per-agent-radius handling, not
    disabling erosion. This is the largest open risk.
  - **Exteriors keep the union** of authored surface and collision, so
    furniture is still walkable outdoors. Widening it needs the seam at
    tiles straddling a cell without `NAVM` measured first (~32% of
    populated exterior cells).
  - **`HDCombatTest` actors still cannot move** despite standing on a
    navmesh with polygons — pre-existing, unaffected by this work, and now
    isolated to the pathing side rather than generation.
  - `NVEX` cross-cell links and `NVCA` cover triangles are parsed and
    stored but unused.

## Characters

- [x] **NPC appearance — 85%**: full FNV NPC assembly (skeleton, body/head
  parts, armor with biped flags, gore-cap suppression) and FaceGen identity.
  An earlier version of this entry claimed the identity work was done on the
  strength of one NPC; in the saloon half the cast was bald, pale or
  teal-haired. That is now fixed and checked against original-game photos:
  race plus NPC coefficients, the face texture offset applied in the skin
  shader on head and body, head-part alternate textures, hat/no-hat hair
  shapes, and the game's hair-tint formula
  ([reports/fnv-npc-fidelity](reports/fnv-npc-fidelity/fnv-npc-fidelity.md);
  earlier: [facegen](reports/facegen/facegen.md)). Remaining: skin
  subsurface slot, second FaceGen detail map, the `Specular` shader flag,
  race height scale, female head-list fallback edge case, FO3_Hat rigid
  armor placement.
- [ ] **Animation — 50%**: the Gamebryo/kf pipeline exists (NiControllerSequence
  loading, compact B-spline track sampling, accumulation-root pinning, the
  root-relative→model-space skin rewrite;
  [reports/fnv-animations](reports/fnv-animations/fnv-animations.md)), and
  FNV NPCs are mechanics actors that walk/run/turn with the vanilla gait
  files via root-motion accumulation — Doc Mitchell wanders his house
  ([reports/fnv-locomotion](reports/fnv-locomotion/fnv-locomotion.md)).
  Furniture-use animations now play end to end — enter, seated loop, exit,
  with the body facing verified frame by frame at every handover, so Doc no
  longer stands through his chair
  ([reports/fnv-furniture](reports/fnv-furniture/fnv-furniture.md)). The
  enter and exit animations' root tracks now move the body, which is what
  makes bar stools, booths and side-entry chairs work
  ([reports/fnv-npc-fidelity](reports/fnv-npc-fidelity/fnv-npc-fidelity.md)).
  Remaining: weapon-stance gaits/idles, bed/sleep and lean marker sets,
  dialogue talk/head-track, vis/morph controller tracks, swim/sneak sets.
- [ ] **Creatures — 30%**: creatures are in their cells: template chains
  and levelled lists resolved per reference, skeleton plus skinned and rigid
  body parts, base scale, idle, and walking at the pace of their own gait
  files with wander packages; all 44 skeletons and 198 part files shown and
  looked at; sequences that drive a shape's texture and brightness are
  played, so a securitron's screen flickers and its static drifts as the
  original's does
  ([reports/fnv-creatures](reports/fnv-creatures/fnv-creatures.md)).
  Remaining: turn animations and turn rate, combat, death and ragdoll,
  sounds, flight, swimming, loot, dialogue, spawns against the player's
  level, creature-sized path-finding outdoors, texture transforms a nif
  animates by itself or merely states (167 in the mesh archive: effects,
  computer screens, control panels), the no-lighting brightness rule beyond
  creatures, the handful that do not walk yet.

## Simulation

- [ ] **AI — 15%**: wander/sandbox packages make NPCs stroll (radius only —
  schedules, conditions, and locations ignored;
  [reports/fnv-locomotion](reports/fnv-locomotion/fnv-locomotion.md)), and
  sandbox NPCs now use sittable furniture: they claim a free chair or stool
  from the NIF's `BSFurnitureMarker` data, walk to it, sit, hold the seated
  loop and get back up
  ([reports/fnv-furniture](reports/fnv-furniture/fnv-furniture.md); the
  approach and stand-up were reworked and measured in
  [reports/fnv-navmesh](reports/fnv-navmesh/fnv-navmesh.md), on one chair in
  an empty room; among the saloon's real furniture they walked through bar
  stools, and were reworked again and filmed there in
  [reports/fnv-npc-fidelity](reports/fnv-npc-fidelity/fnv-npc-fidelity.md)).
  Remaining: package schedules/conditions, travel (including the
  travel-to-furniture-REFR idiom Doc's own fallback package uses), beds and
  idle markers, detection/aggro, combat AI. The saloon patrons-on-stools
  scene is no longer blocked: the initially-disabled ACHRs it needs are now
  enabled by the game's own trigger script
  ([reports/fnv-scripting](reports/fnv-scripting/fnv-scripting.md)), and the
  two that appear walk the room under their own packages.
- [ ] **Dialogue & quests — 0%**: topic/dialogue UI, quest stages,
  objectives, reputation-gated branches.
- [ ] **Scripting — 35%**: FNV script source compiles and runs. **2,568 of
  FalloutNV.esm's 2,576 scripts compile (99.7%)** and 1,116 of the add-ons'
  1,134 (98.4%), as a dialect of OpenMW's own compiler rather than a fork of
  it — the `scn` header, `begin ... end` blocks, `int`/`ref` declarations,
  `&&`/`||`/`%` (which Morrowind's language does not have at all, and 39% of
  FNV scripts use), and explicit calls on a reference or a `ref` local. Every
  dialect behaviour is behind `Compiler::Dialect`; Morrowind's own script
  tests are untouched.

  Scripts also *run*: `SCPT`, `QUST` and `GLOB` records reach the store,
  placed references carry their `XPRM` trigger volume, and a runtime
  dispatches `GameMode`, `OnLoad`, `OnActivate` and
  `OnTriggerEnter`/`OnTriggerLeave` against per-reference and per-quest
  locals, with an 18-function set behind it. The verification is the scene
  the AI entry below was blocked on: the player crosses the vanilla trigger
  outside the Prospector Saloon, `GSSaloonExitTriggerScript` fires, and Trudy
  and Joe Cobb — two of the game's 3,528 initially-disabled references — are
  in the saloon when the player walks back in
  ([reports/fnv-scripting](reports/fnv-scripting/fnv-scripting.md)). Dispatch
  costs 48 µs/frame for 85 script instances, 0.23% of a frame.

  A call the engine has no implementation for compiles to a logged no-op, so
  a script runs everything it can from its first day and the engine can
  *count* what is missing. That census is what the percentage above is drawn
  from and what picks the next batch: 313 distinct calls, led by `evp` 1,060
  sites, `showmessage` 797, `setobjectivedisplayed` 772, `setstage` 742.
  Remaining, in that order: quest stages and objectives, the AI calls,
  inventory, then the speech/UI set that needs the FNV HUD. Also outstanding:
  `INFO` (23,247) and `PACK` (4,150) result scripts, which are statement
  fragments in a different compilation mode; script state is not saved; and
  only 41,980 of the game's 70,871 editor ids are indexed, because the engine
  indexes the record types it has a store for — a name it does not know
  becomes a no-op rather than an error.
- [ ] **Gameplay systems — 0%**: SPECIAL, skills, perks, leveling, karma,
  factions, disposition.
- [ ] **Combat — 0%**: weapon records to usable weapons, projectiles,
  damage/DT, death (dismemberment partitions already render-ready), VATS.
- [ ] **Items & economy — 5%**: item records load into stores; no pickup,
  inventory UI, containers, barter, or crafting yet.

## Presentation

- [ ] **UI/HUD — 0%**: Pip-Boy, FNV HUD, menus, loading screens (Morrowind
  UI currently shows through).
- [ ] **Audio — 5%**: ambient SOUN records partially wired; no radio, voice
  acting playback, or music sets.
- [ ] **Hardcore/DLC — 0%**: hardcore-mode needs, DLC ESM/BSA content
  passes.

## Process

Each feature follows: design spec → implementation plan → TDD implementation
→ in-engine verification → report with screenshots
(`docs/openfallout/reports/<feature>/<feature>.md`) → joint review
(quality + measured performance) → merge to main with the report and a
roadmap update. Conventions: see [CLAUDE.md](../../CLAUDE.md).

Verification shots and films are taken headlessly by the game itself
(`--headless`, a script named by `OPENMW_TEST_SCRIPT`: screenshots, films,
keys, mouse, typed text, console commands and a fixed game time per frame;
`components/testharness/script.hpp`). Since the tag `conspicuous` the
decompilation project `fnv_decomp` is used as a reference for the original's
behaviour: the behaviour is followed, the code is our own, evident bugs of
the original are not carried over, and each report says which facts came
from it.
