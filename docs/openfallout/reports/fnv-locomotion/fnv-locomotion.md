# FNV animations milestone 2 — mechanics actors + locomotion

Date: 2026-07-21 · Branch: `feature/fnv-locomotion` (off master `008072098e`)
· Spec: workspace `docs/specs/2026-07-20-fnv-locomotion-design.md` · Status:
awaiting user review

## What was missing

After milestone 1, FNV NPCs were render-only objects playing a standing
idle: no physics (placed at raw REFR height, non-collidable), no movement,
no AI. Concretely:

- `ESM4Npc` was not a mechanics actor (`isActor()` false → the object-mode
  CharacterController path, which force-disables root-motion accumulation
  and never queues movement).
- No physics actor: `insertObjectPhysics` was a no-op, and even if it
  hadn't been, FNV meshes carry actor half-extents in a `BSBound` extra
  data record that nothing consumed (the Morrowind `"Bounding Box"` node
  path reads `NiAVObject::mBounds`, only parsed for NIF ≤ 4.2.2.0).
- The navmesh could not digest Bethesda Havok collision:
  `RecastMeshBuilder` rejected `btConvexHullShape` ("Unsupported shape
  type: 4"), so FNV cells had no walkable surface for AI pathing.
- FNV locomotion kf files expose one animation group named after their
  `NiControllerSequence` (`'Forward'`, `'FastForward'`), while the
  CharacterController requests `walkforward`/`runforward`/… tokens.
- FNV `PACK` records loaded only their TES4-era 8-byte `PKDT`; the 12-byte
  FO3/FNV layout (4150 of FalloutNV.esm's 4163 packages) was skipped
  wholesale, and packages were not in the ESM store at all.

## Implementation

Six foundation commits, then two switch-flips (each kept the game
working):

1. **`BSBound` → actor collision box** (`components/nifbullet`): the
   Gamebryo root handling copies `BSBound` center/half-extents into
   `BulletShape::mCollisionBox`, read before the BSXFlags collision-bit
   gate because actor bounds aren't scene-collision-gated (FNV
   `skeleton.nif` — box 23.1×17.6×66.2, feet exactly at z=0 — has no bhk
   shapes at all).
2. **FNV `PKDT`** (`components/esm4/loadpack.cpp`): parse the 12-byte
   layout (flags u4, type u1, pad, behavior flags u2, type-specific u4);
   constants `Type_Wander = 5` / `Type_Sandbox = 12` verified against real
   records (`TumblweedsWander`, `DefaultSandbox*`, `VCG01DocMitchellSandbox`).
3. **Store registration**: `Store<ESM4::AIPackage>` joins the ESM4 tuple
   (plus the missing explicit template instantiation), so NPC
   `mAIPackages` FormIds resolve at runtime.
4. **Wander selection** (`components/esm4/wanderpackage.*`): pure
   priority-order walk returning the first Wander/Sandbox package with a
   positive radius.
5. **Group renaming** (`SceneUtil::renameTextKeyGroups` +
   `Animation::addSingleAnimSource(…, groupRenames)`): a per-source copy
   of the text keys with group prefixes remapped; the shared
   KeyframeManager cache is never touched.
6. **Navmesh over convex shapes** (`components/detournavigator`): a
   generic `btConvexShape` branch triangulates hulls/capsules/cylinders/
   spheres via `btShapeHull` (whose winding is already outward-facing —
   asserted in the tests). This unblocked navmesh generation over all bhk
   collision.
7. **Actor graduation** (`apps/openmw/mwclass/esm4npc.*`): `isActor()`
   true; custom data gains `CreatureStats` (placeholder vitals 50/50 —
   never below 1, which would flip `mDead`), `Movement`, and an empty
   `ContainerStore`; overrides for the stats accessors, `adjustPosition`
   (ground clamp), `getRotationVector`, and guard-rails
   (`getSkill`/`getCapacity`/`getEncumbrance`) for paths reachable once
   the actor moves. `insertObjectPhysics` restores `addActor`. `isNpc()`
   deliberately stays false — it gates three ESM3-only code paths (a hard
   `ESM::NPC` cast in the character controller, drowning, crime pursuit).
   Walk/run `getMaxSpeed` uses the anim-measured 85.3/342.8 u/s so the
   playback-rate multiplier stays ≈1.
8. **Head-slot armor attaches to the head bone** (user-reported during
   review): hats/glasses/masks are rigid meshes authored in head-local
   space, previously inserted at the object root — Easy Pete's straw hat
   rendered lying on the porch at his feet. Armor with head-slot biped
   flags now routes through the same head-bone rigid attach that hair and
   head parts use, with FaceGen skull conformation (hats ship `.egm`
   files). Pete now wears his hat (`pete-hat-fixed.png`); his beard and
   hair fringe were in fact rendering all along (the initial "bald dark"
   look was shade + a back-view capture at distance — plus one
   investigation screenshot accidentally taken of a stale pre-fix game
   instance, which cost a debugging detour).
9. **The stationary-wanderer bug chain** (user-reported during review:
   "Doc did not start moving" — three stacked defects, found by
   instrumenting the AiWander decision path with temporary engine probes
   after screenshot-based verification proved unreliable):
   1. `Class::isMobile()` (= canSwim || canWalk || canFly, all defaulting
      false) gated `AiWander::execute` at the top → `canWalk()` override.
   2. The navigator's `Flag_walk` is `canWalk() && getWalkSpeed() > 0`,
      and the base `getWalkSpeed` returns 0 → pathfinding ran with zero
      area flags, matching no navmesh polygons → real
      `getWalkSpeed`/`getRunSpeed` overrides (85.3/342.8 u/s).
   3. `findRandomPointAroundCircle` searched its start polygon with raw
      agent half-extents (±23 units) while `findSmoothPath` uses
      `polyDistanceFactor = 4`; Doc's editor placement sits in a navmesh
      pocket eroded around the exam-room clutter by his own agent radius,
      so no wander destination could ever be picked → same ×4 tolerance
      for the start lookup.
   The probe evidence for the final state: every wander roll now reports
   an on-mesh destination (`viaNavmesh=1`), a constructed path, and the
   Walking state; visually, Doc crosses his house in mid-stride captures
   on the clean build (`doc-wander-verified.png`). A verification lesson
   is recorded below.
10. **Smoother turns and starts/stops** (user-reported during review:
   NPCs turned "like tin figures" — whole-body heading snaps at up to
   900°/s — and cut from standing to full stride in one frame). Three
   pieces, two of them existing engine features that default off for
   Morrowind fidelity:
   - `isBipedal()` override → true (`esm4npc.hpp`): the character
     controller only plays turn-in-place animations for bipeds, so the
     `mtturnleft`/`mtturnright` sources loaded by the locomotion wiring
     below never played. Also selects the humanoid weapon-priority and combat-AI
     paths — all call sites audited, each biped branch is the correct
     one for a human NPC.
   - `smooth movement = true` (workspace `config/settings.cfg`): scales
     the steering turn-rate limit by remaining angle (≈90–450°/s instead
     of a flat 900°/s) and eases the velocity vector in/out over ~1/3 s
     (`mSmoothedSpeed`); `getCurrentSpeed` already multiplies by
     `mSpeedFactor`, so the easing reaches the actual displacement and
     the walk animation's playback-rate multiplier follows it down.
   - `smooth animation transitions = true` (settings.cfg): the 0.49
     animation-blending system cross-fades state changes (0.25 s sineOut
     from the global `animations/animation-config.yaml`); it attaches
     per anim source in `addSingleAnimSource`, which the FNV path
     shares, and works on NIF bones via `NifAnimBlendController`.
   The settings live in the workspace FNV profile, not the repo — engine
   defaults stay Morrowind-faithful.
11. **Locomotion wiring + PACK bridge**: per FNV NPC, 11 anim sources
   (idle, both turns, and the eight `male/`-or-`female/` gait files by NPC
   sex) with the rename table (`forward→walkforward`, `fastforward→
   runforward`, …; turn/idle names already match). First
   `getCreatureStats` call stacks an `AiWander(radius)` from the selected
   package. The milestone-1 `setActive(Active)` skeleton force is gone —
   the actor path manages it by distance (closes a milestone-1 review
   follow-up).

Two defects found by the first smoke run, both fixed before landing:
a 1 Hz `getContainerStore` throw ("Error in frame: class does not have a
container store") that aborted every frame and even suppressed the game
window — root cause for adding the empty ContainerStore; and the navmesh
convex-hull rejection above.

## Testing

15 new tests (suite 1475/1483 → **1490/1498**, same 8 pre-existing
upstream failures):

- `nifloader`: Gamebryo root + `BSBound` fills the collision box;
  degenerate extents are rejected.
- `esm4`: byte-level `AIPackage::load` over an in-memory FNV-format ESM
  stream (12-byte PKDT type, PLDT radius); 6 `selectWanderPackage` cases.
- `sceneutil`: `renameTextKeyGroups` rename/passthrough/no-separator.
- `detournavigator`: convex hull cube (exact vertices + 12 triangles) and
  capsule, with per-triangle outward-normal assertions (Recast derives
  walkability from winding).

In-engine (screenshots in this directory):

- **Doc Mitchell wanders his house** (`doc-wander-verified.png`): his
  `VCG01DocMitchellSandbox` package drives AiWander over the new navmesh.
  Ground truth came from engine probes (wander rolls report on-mesh
  destinations, constructed paths, and the Walking state) plus mid-stride
  captures at different room locations on the clean build. The leg-start
  chance in ESM4 cells is 12 % per quarter-second AI tick (Morrowind
  keeps its 4 %), giving a stroll every few seconds. Zero frame errors,
  zero navmesh failures in the logs.
- **Verification lesson** (recorded for future milestones): screenshot
  series are not motion evidence while the vanity camera auto-orbits
  after ~30 s of idle input — camera motion reads as NPC motion. Two
  earlier "verified wandering" claims in this cycle were false positives
  caught by the user watching live. Motion claims now require either
  engine-level state logs or captures with input keeping the camera
  fixed.
- **Saloon interior** (`saloon-grounded.png`): patrons stand ON the floor
  (milestone 1 had them clamped visually but never physically).
- **Goodsprings exterior** (`goodsprings-wide.png`, `pete-porch.png`,
  `pete-hat-fixed.png`): town renders, navmesh ingests terrain + bhk
  clutter cleanly, and Easy Pete (no wander-type package → stays around
  the porch, as expected) is grounded on the saloon's elevated wooden
  porch — straw hat, white beard, bandana matching his canonical look.
- Speed sanity: movement is animation-controlled (measured anim
  velocities exceed the >1 u/s threshold), so displacement comes from
  Bip01 root motion — no foot sliding is visible in the verified
  wander captures.

## Performance

M2, 1280×720, vsync off (`fps-doc.png`):

| Scene | Milestone 1 | Now |
| --- | --- | --- |
| Doc's house (1 NPC, now wandering at camera) | ~145 fps | 108 fps |
| Goodsprings exterior @ saloon porch | — | 109 fps |

Interior≈exterior suggests a CPU-side per-frame cost floor, not a
rendering bottleneck. The drop vs milestone 1 buys: physics stepping with
actors, full per-actor mechanics (AI, stats), 11 anim sources per NPC
instead of 1, and live navmesh. Framing also differs (Doc walks right at
the camera in the new measurement). First exterior load pays a one-time
navmesh build for FNV collision; no visible stall at the porch afterward.

The smoothing round (item 10) was measured separately at the same Doc's
house vantage: 120 fps with turn animations, smooth movement, and
animation blending all active — no regression vs the 108 fps baseline
(the delta is scene variance from Doc's position; the added work is a few
vector ops per actor per frame, plus blend interpolation only during the
0.25 s transitions).

## Known deltas / approximations (documented in the spec)

- Package **schedules and conditions are ignored**: the first
  wander/sandbox package wins, so e.g. Trudy (evening sandbox) wanders
  all day. Real package scheduling is a later milestone.
- Sandbox ≈ wander: furniture/idle-marker usage not implemented.
- Placeholder vitals (50/50) and speed constants; the real FNV
  stats/speed formulas come with a stats milestone.
- Travel/dialogue/eat/sleep packages → NPC stands (Sunny, Easy Pete).
- Weapon-stance gaits, creatures, swim/sneak not wired (stance kf files
  reuse the same sequence names — the rename layer keys off the file, so
  the extension is mechanical).
- Face/beard tone fidelity is close but not pixel-exact vs vanilla (skin
  slightly less weathered-tan on aged races); the FaceGen tint pipeline
  is the place to revisit if it bothers.
- Everything in an NPC's inventory counts as "equipped" for rendering
  (Pete's hat is meant to be worn, so this reads correctly; NPCs
  carrying unworn armor would over-dress).

## Review

User review rounds during the milestone surfaced and fixed: the head-slot
armor attach (item 8), the stationary-wanderer chain (item 9), and the
tin-figure motion (item 10). Final code review pass over the full branch
diff (16 commits, 26 files):

- **Fixed**: `bulletnifloader.cpp` used `std::ranges::all_of` without
  including `<algorithm>` (compiled via transitive includes on Apple
  clang; fragile on other toolchains).
- **Noted, acceptable as-is**: `polyDistanceFactor = 4` restates the
  constant `findsmoothpath` uses rather than sharing a definition
  (documented at the use site); a failed `btShapeHull::buildHull`
  silently skips the shape (rare, and a navmesh hole is the same outcome
  the old throw produced); the AiWander idle-chance values (88/96) are
  magic numbers with an explanatory comment; placeholder vitals and
  speed constants are documented as known deltas above.
- Suite re-run after the include fix: 1490/1498, same 8 pre-existing
  upstream failures.
- Perf re-measured after the smoothing round: no regression (see
  Performance).
