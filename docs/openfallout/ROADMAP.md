# OpenFallout Roadmap — toward a fully playable Fallout: New Vegas

This fork drives OpenMW toward running Fallout: New Vegas natively. This file
is the single progress tracker: every merged feature updates its area's
checklist and percentage, and links its report under
[`docs/openfallout/reports/`](reports/). Percentages are honest engineering
estimates of *player-visible* completeness, not lines of code.

**Overall progress: ~20%**

`██████░░░░░░░░░░░░░░░░░░░░░░░░` (foundation and rendering strong, gameplay
simulation largely unstarted)

## Foundation

- [x] **Data formats — 90%**: ESM4 record loading, BSA v104 archives,
  NIF 20.2.0.7 meshes, DDS textures (upstream OpenMW work plus fork fixes).
  Remaining: less-common record types as gameplay systems start needing them.
- [x] **World rendering — 75%**: interior and exterior cells render with
  statics, lighting, and FO3-era BSShader materials (skin/hair shader fixes:
  see [reports/facegen](reports/facegen/facegen.md) and the NPC milestone).
  Remaining: distant LOD/terrain polish, weather/imagespace effects, water.
- [x] **Physics & collision — 80%**: native bhk Havok→Bullet collision with
  layer filtering (`feature/bhk-collision`); NPCs are physics actors with
  BSBound half-extents, ground-clamped and collidable, and the navmesh
  digests bhk convex hulls
  ([reports/fnv-locomotion](reports/fnv-locomotion/fnv-locomotion.md)).
  Remaining: `animateCollisionShapes` support, ragdoll/constraints, and the
  navmesh-generation gaps below.
- [ ] **Navmesh generation — known gaps**: OpenMW builds navmesh from
  collision and ignores FNV's hand-authored `NAVM` records, and the result
  is neither complete nor faithful. Found while building the furniture test
  rig ([reports/fnv-furniture](reports/fnv-furniture/fnv-furniture.md)):
  - Some interiors get **no navmesh at all** — `GreenRoom` and
    `HDCombatTest` are large, flat, empty cells that ship vanilla `NAVM`
    and in which an actor reports no navmesh under his own feet and cannot
    move. Cause unknown; generation itself is healthy (proved from a cold
    cache in cells that do work).
  - Where it works the mesh is **smaller than the vanilla one**, so a spot
    picked from `NAVM` can be unreachable in-engine.
  - Polygons are generated **on top of low furniture** (beds, gurneys),
    which is why a sandbox actor's walk to a chair can climb the bed beside
    it. Furniture is not excluded from the source geometry.

  Fixing this properly means either excluding furniture bounds from
  generation or loading the `NAVM` records the ESM already carries; both are
  their own milestone.

## Characters

- [x] **NPC appearance — 85%**: full FNV NPC assembly (skeleton, body/head
  parts, armor with biped flags, gore-cap suppression) and FaceGen identity
  (geometry morphs, texture tint bakes, facial hair, eyebrows, eye and hair
  style textures, hair colour) — Doc Mitchell is recognisably Doc Mitchell.
  Reports: [facegen](reports/facegen/facegen.md). Remaining: the `_hl` hair
  highlight-mask shader, female head-list fallback edge case, FO3_Hat rigid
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
  ([reports/fnv-furniture](reports/fnv-furniture/fnv-furniture.md)).
  Remaining: weapon-stance gaits/idles, bed/sleep and lean marker sets,
  dialogue talk/head-track, vis/morph controller tracks, swim/sneak sets.
- [ ] **Creatures — 0%**: creature records load but render nothing.

## Simulation

- [ ] **AI — 15%**: wander/sandbox packages make NPCs stroll (radius only —
  schedules, conditions, and locations ignored;
  [reports/fnv-locomotion](reports/fnv-locomotion/fnv-locomotion.md)), and
  sandbox NPCs now use sittable furniture: they claim a free chair or stool
  from the NIF's `BSFurnitureMarker` data, walk to it, sit, hold the seated
  loop and get back up
  ([reports/fnv-furniture](reports/fnv-furniture/fnv-furniture.md)).
  Remaining: package schedules/conditions, travel (including the
  travel-to-furniture-REFR idiom Doc's own fallback package uses), beds and
  idle markers, detection/aggro, combat AI. Blocked on scripting: the
  planned saloon patrons-on-stools scene needs the initially-disabled ACHRs
  that vanilla enables by quest script.
- [ ] **Dialogue & quests — 0%**: topic/dialogue UI, quest stages,
  objectives, reputation-gated branches.
- [ ] **Scripting — 0%**: Obsidian's script bytecode/functions (the engine
  behind every scripted door, trigger, and quest beat).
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
