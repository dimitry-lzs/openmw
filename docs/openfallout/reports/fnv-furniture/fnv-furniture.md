# FNV furniture and sitting — milestone 3

FNV sandbox NPCs now use sittable furniture: they walk to a free chair or
stool, turn, sit down with the vanilla enter animation, hold the seated
loop for a while, stand back up and resume wandering. This closes the
oldest visible wart in the fork — Doc Mitchell standing through his chair —
and turns milestone 2's "sandbox ≈ wander" approximation into actual
sandbox behavior.

The sit *orientation* took three passes to get right and is the substance
of this revision. The animation set turns the body onto the seat itself,
in bones below the accumulation root, and the seated loop is authored in a
frame rotated from the enter animation by exactly that turn. Applying the
turn to the actor up front — as the first implementation did — therefore
applied it twice: the actor sat facing the backrest and snapped round when
the loop took over. The engine now steps the actor's own heading at each
animation handover instead, so the two cancel and the body never moves. The
full cycle is verified frame by frame below, every handover under 6°.

## What was missing

- FO3/FNV furniture geometry lives in the NIF as `BSFurnitureMarker`
  ("FRN") extra data — per position an entry spot, a packed heading and a
  marker-type index — masked by the FURN record's `MNAM` bitfield. The
  engine parsed all of it and consumed none of it: `mLegacyMarkers` and
  `mActiveMarkerFlags` were dead data.
- The FNV 12-byte `PKDT` parse skipped the bytes holding the fallout
  behavior flags and the sandbox type-specific flags — the "allowed
  behaviors" (No Sleeping / No Conversation / No Wandering / …) of every
  sandbox package were thrown away.
- No sit mechanics existed anywhere (Morrowind has no furniture concept):
  no seat bookkeeping, no use-furniture AI, no sit animations loaded.

## Record-format findings (verified against FalloutNV.esm / BSA dumps)

- `MNAM` bit N enables position N of the NIF marker array; bits 30/31 are
  family flags (0x40000000 sit, 0x80000000 sleep). `Chair01F`
  (0x40000004) = only the forward entry of `Chair01.NIF`'s three markers —
  that is all the F/L/R base-object variants differ by.
- Marker `orientation` is milliradians (1570/3141/4712 observed);
  `ref1` (== `ref2` in every sampled NIF) is the marker type:
  11/12/13/14 = chair enter from left/right/back/front, 15 = stool,
  1/2 = bed lay (skipped for now). Chair entry spots sit ~55 units out
  from the seat.
- The orientation is the **approach heading** — it points from the entry
  spot *toward* the seat, per position. Proof from `Chair01.NIF`: all
  three entries' orientations aim at the model origin (left entry at
  −52 X faces +X, right entry at +51 X faces −X, front entry at +55 Y
  faces −Y); couch/bench forward markers aim at their cushion row; the
  blackjack-table gambler stool markers aim at the table. The facing
  *once seated* differs from it by the fixed turn the matching enter
  animation performs: front entries turn around (+180°), side entries a
  quarter (∓90°), back entries and stools keep the approach facing
  (seated gamblers face their table). The recon note that orientation
  was the seated heading was wrong — see bug 7 below.
- FNV `PKDT` layout: u32 general flags, u8 type, u8 junk, u16 fallout
  behavior flags, u16 type-specific flags, u16 junk (0xCD GECK fill
  observed in the junk bytes — they must be skipped, not read).
  For Sandbox (type 12) the type-specific flags are a "No X" mask, decoded
  empirically from `DefaultSandbox*NoSleep/NoConv/NoWander*` packages:
  0x01 no eating (inferred), 0x02 no sleeping, 0x04 no conversation,
  0x20 no wandering; 0x08/0x10 presumed no sitting / no idle markers
  (never observed set — logged if seen).
- Doc Mitchell's own data confirms the design: `VCG01DocMitchellSandbox`
  is Sandbox radius 1024 with behavior mask 0, and his fallback
  `VCG01DocMitchellFirstPosition` is a Travel package whose location is
  the `Chair01F` REFR itself (the GECK travel-to-furniture idiom, noted
  for a later milestone).

## Animation-format findings (verified against the FNV kf corpus)

These were measured by decoding the kf files directly and cross-checked
against per-frame runtime traces; they are what the orientation fix rests on.

- **`Bip01 NonAccum` is the body-orientation bone.** The accumulation root
  `Bip01` carries placement, its `NonAccum` child carries the pose. Every
  chair enter animation starts at NonAccum **−82.58°** (the standing pose)
  and every chair seated loop pins it at **−92.79°** (`dynamicidle_sit`,
  `dynamicidle_chairsit`, `dynamicidle_chairfemalesit`, `sitchairtalka`,
  `sitchairlistena` — all identical).
- **Each enter animation ends a fixed turn away from the seated pose**, and
  that turn is exactly `seatedHeadingOffset(kind)` — so the hard-coded table
  is now verified against the assets rather than inferred:

  | animation | NonAccum start | NonAccum end | offset from seated |
  | --- | --- | --- | --- |
  | `chair_forwardenter` | −82.58° | +87.20° | **+180°** |
  | `chair_leftenter` | −82.58° | +177.25° | **−90°** |
  | `chair_rightenter` | −82.58° | −2.75° | **+90°** |
  | `chair_backenter` | −82.58° | −92.85° | **0°** |
  | `stoolenter` | −81.96° | −91.30° | **0°** |

- **Each exit resumes exactly where its enter finished** (+87.20/+87.21,
  +177.25/+177.21, −2.75/−2.80, −92.85/−92.80, −91.30/−91.30) and all of
  them end at ≈ +97.4°, a half turn from the standing pose. So the actor's
  heading steps `+turn` into the loop, `−turn` into the exit, and a constant
  `−180°` back into locomotion — it always stands up facing away from the seat.
- **A B-spline interpolator's unsplined channels are constants held in the
  static transform beside the handles**, which OpenMW was discarding. A scan
  of **10,526 B-spline transform tracks across 525 FNV kf files** shows the
  encoding is mechanical, with no counter-examples: when the translation
  handle is used the static translation is the −FLT_MAX sentinel 1464/1464
  times and a real value 0 times; when it is unused it is a real value 5881
  times. Rotation is never identity when the handle is used (0 / 10,234) and
  is identity 144 times when unused — so an identity rotation on an unused
  handle is an authored constant, not a placeholder. `chair_forwardenter`
  pins `Bip01` to identity exactly this way.

## How we implemented it

- **`components/esm4/loadpack.cpp`** — the FNV PKDT branch now reads
  `mFalloutBehaviorFlags` and `mTypeSpecificFlags` (new `SandboxFlags`
  enum) instead of `skipSubRecordData(7)`. Also fixed a real bug found in
  review of the surrounding code: the PTDT branch tested `mLocation.type`
  instead of `mTarget.type` before `adjustFormId` on the target.
- **`components/esm4/wanderpackage.*`** — `WanderSelection` carries
  `mIsSandbox` + `mSandboxFlags` so the AI layer knows sitting is allowed.
- **`components/sceneutil/furnituremarkers.*`** (new) —
  `getFurnitureMarkers(nif, activeMask)`: walks `BSFurnitureMarker`
  records, masks slots with MNAM, classifies ref1 into
  {ChairLeft/Right/Back/Front, Stool} (unknown refs logged and skipped),
  converts milliradians; `seatedHeadingOffset(kind)` maps the approach
  heading to the seated facing (front +π, left −π/2, right +π/2,
  back/stool 0).
- **`apps/openmw/mwmechanics/furnitureseats.*`** (new) — session-scoped
  seat service: per-FURN-record marker cache (NIF read through
  `Resource::NifFileManager`, template never mutated), world-space seat
  resolution (REFR transform × marker, scale-aware), claim/release
  bookkeeping keyed by (furniture RefNum, slot), and
  `findFreeSeats(actor, radius, limit)` — free markers in radius,
  **nearest first**, with seats standing together (one table's chairs, a
  couch's cushions) shuffled among themselves. The caller takes the first
  entry it can actually path to. Picking at random among the nearest two
  was tried first and reads badly: the FNV interior navmesh is fragmented
  per room, so the runner-up is regularly a chair behind a wall, and every
  such pick costs a walk-up-and-give-up cycle plus a cooldown. It also
  records which actors got as far as sitting down
  (`noteSatDown`/`consumeSatDown`), so the sandbox AI can tell a sit that
  happened from an approach that never arrived. Claims are cleared with
  the mechanics state on new game/load.
- **`components/esm4/wanderpackage.cpp`** — "In cell" sandboxes (PLDT
  type 1, radius 0 — e.g. the Prospector Saloon patrons'
  `GSPGSaloonSandboxPackage` and Trudy's evening package) now select with
  a substituted cell-wide radius instead of being skipped as stationary.
- **`apps/openmw/mwmechanics/aiusefurniture.*`** (new) — engine-internal
  AI package (`AiPackageTypeId::UseFurniture`, appended after `Cast`,
  outside the `isActualAiPackage` range, not persisted) owning the cycle:
  path to the entry spot (48-unit tolerance; bail after 2 s if no path
  could be built, 30 s hard timeout), turn to the **seated facing**
  (approach heading + the per-kind turn), settle 0.6 s, disable actor
  collision, queue the direction-matched enter one-shot + seated loop
  while **sliding the actor onto the seat point over 0.8 s and pinning
  it there for the rest of the enter animation** — the FNV enter/exit
  animations carry root motion (their root replays the entry→seat
  journey in furniture space and the accumulated deltas move the
  actor), but entry distances vary per furniture while the animation
  path length is fixed, so the engine does the carrying itself and
  neutralizes the animation's own displacement. The seat point is
  derived from the marker: entry advanced along the approach heading by
  the offset's component along that heading (the seat line/cushion-row
  projection — the full offset length overshoots for off-axis markers
  like couch side cushions), at the marker's floor height. Hold seated
  20–90 s, then the exit one-shot with the mirrored slide-and-pin back
  to the entry spot — only when that spot was at floor level; an
  approach that ended atop adjacent furniture stands up at the seat
  instead and restored collision settles the actor beside it. `cleanUp()` (release +
  collision restore + queue clear) runs on every exit path including
  death/knockdown, and `AiSequence::stack` calls it before any other
  package takes over the front slot — collision can not stay off.
- **`apps/openmw/mwmechanics/aiusefurniture.*` — the entry→seat travel.**
  The enter animation's root travels **55.43 units** and the Chair01 marker
  sits **54.56 units** out from the seat (left 50.72/…, stool 50.86/…): the
  markers are authored exactly where the animations expect to start, and the
  travel is the animation's job. So the actor now steps onto the marker in a
  short `StepToEntry` stage — paced at a walk, easing in and out — and the
  entry→seat travel is driven by `getAnimationCompletion(enterGroup())`
  rather than a fixed 0.8 s slide that finished at 46 % of the animation and
  then froze. The exit mirrors it off the exit animation's own progress.
  Riding the root motion directly was tried and does not work: with collision
  off the physics actor still resolves against the chair and the bed it
  crosses and gets *stood on top of them*, climbing 55 units by the end of
  the animation and dropping back when it finishes.
- **`apps/openmw/mwmechanics/aiusefurniture.*` — walking up to the seat.**
  The path runs to **walkable ground beside the seat**, not to the marker:
  the strip of floor a marker stands on is routinely eroded out of the
  navmesh (furniture bounds plus the agent radius), and the nearest polygon
  to it can be the *top of the bed next to it* — measured at Doc's chair,
  the nearest navmesh point to its marker is 157 units away, while the
  polygon the old path ended on was 41 units straight up. `SeatTarget`
  carries that ground point (`mApproachPosition`, from
  `findNearestNavMeshPosition`), and a `WalkToEntry` stage covers the last
  stretch **on foot with collision on**, so the actor steps down off
  furniture under gravity instead of the sit-down gliding it down through
  the chair. The walked leg stops when it stops gaining ground (0.4 s), when
  the actor rises more than a step above the marker (walking into furniture
  makes the physics actor climb it), or after 3 s; whatever is left is closed
  by the existing short `StepToEntry`. Measured at Doc's chair: the step now
  starts at floor level (**dz −1.3**, was **−41.6**).
- **`apps/openmw/mwmechanics/aiusefurniture.*` — standing up somewhere
  walkable.** Doc's chair stands in the corner of his bed, and its marker is
  *inside the bed's collision*: restoring collision there pops the actor up
  onto the bed, off the navmesh, where no path can be built at all — no
  wander legs, no further seats, for the rest of the session (observed: he
  stood at the chair for five minutes, then re-sat from a standstill, over
  and over). The exit animation now lands the actor on the spot where the
  approach path ran out — known-walkable, and reached on foot — whenever the
  marker itself is off the navmesh, and its own travel covers the extra
  distance. A last-resort check moves the actor onto walkable ground if it
  still ends up off the navmesh.
- **`apps/openmw/mwbase/mechanicsmanager.hpp`, `mechanicsmanagerimp.*`,
  `actors.*`, `character.*`** — new `getAnimationCompletion(ptr, group)`,
  0..1 or −1 when the group is not playing, mirroring the existing
  `checkAnimationPlaying` chain down to `Animation::getInfo`. It lets a
  caller pace movement against an animation without having to know its
  duration separately.
- **`apps/openmw/mwmechanics/aiusefurniture.*` — the heading handovers.**
  `SeatTarget` now carries both `mApproachHeading` and `mHeading` (seated).
  The actor holds the approach heading for the whole enter animation, adopts
  the seated heading the frame the seated loop takes over, steps back to the
  approach heading before the exit one-shot, and ends on `approach + 180°`
  when the exit finishes. Each step is an instant `World::rotateObject`, not
  a `zTurn`: it happens where the rendered body has *already* reached the new
  heading, so a gradual turn would show the body lagging its own actor.
  `Stage::Seated` also re-arms the loop if it stops — the character
  controller drops an animation from its queue as soon as it stops playing,
  which was leaving the actor standing in the idle pose on top of the chair
  for the last seconds of a sit.
- **`components/nifosg/controller.*`, `components/nif/controller.hpp`,
  `components/nifosg/nifloader.cpp`** — a B-spline interpolator's unsplined
  channels now come from its static transform (`pinUnsplinedChannels`,
  sharing the sentinel-guarded synthesis with the existing data-less
  `NiTransformInterpolator` path via `loadStaticChannels`). This is **opt-in
  and applied only to the node a sequence names as its accumulation root**:
  that node is engine-owned and every sequence states it in full, whereas
  ordinary bones must keep the pose the previous sequence left them in,
  which is how Gamebryo blends partial tracks. Applying it to every bone was
  tried first and rotated the standing pose by 90° — `mtidle.kf` declares
  `Bip01 NonAccum` at −90° with an unused rotation handle, and honouring
  that turned idle sideways.
  *(Superseded on 2026-11-24: the constant was right and the root's rest
  quarter turn was what doubled it. Constants now apply to every bone and
  the root is held at identity; see the follow-up in
  `../fnv-npc-fidelity/fnv-npc-fidelity.md`.)*
- **`apps/openmw/mwrender/animation.*`** — the accumulation root and its
  `NonAccum` child are reset to their skeleton orientation in
  `resetActiveGroups()`, before the new groups attach their controllers. A
  sequence that drives them overwrites this immediately; one that does not
  gets the rest pose instead of inheriting. Without it the chair exit left
  `Bip01 NonAccum` turned onto the seat and the locomotion set never rotates
  that bone again, so an actor walked away backwards permanently after its
  first sit.
- **`files/data/animations/animation-config.yaml`** — `duration: 0` blend
  rules for the furniture handovers, alongside the existing precedent for
  inventory poses. The actor's heading step is instantaneous, so the pose
  must cut on the same frame; with the default 0.25 s ease the two no longer
  cancel and the body visibly sweeps the full turn while seated.
- **`apps/openmw/mwmechanics/aiwander.cpp` — deciding to sit.** The check
  runs **ahead of** the wander branches, not inside the idle one: an actor
  that has decided to sit does not finish its stroll first (the wander
  branches skip themselves entirely while a manual walk leg is in
  progress, which is most of the time in ESM4 cells). 25 % per reaction
  tick — Bethesda sandbox NPCs use furniture in preference to standing
  around, and the cooldowns are what keep them from getting up and sitting
  down again on the spot: **30 s** after an actual sit, **4 s** after an
  approach that gave up, **8 s** when nothing free and reachable was
  found. `useNearbyFurniture()` walks the candidate list nearest-first,
  resolves each marker to the walkable ground beside it, and probes
  reachability with a real `PathFinder::buildPath` (same destination and
  tolerance the approach itself uses, so a seat it accepts is one the
  approach can reach), stopping at the first that passes — at most four
  probes per scan. The sandbox No-Wandering flag suppresses walk legs;
  `setFonvSandbox()` is fed from the NPC's package by `esm4npc.cpp`.
- **`apps/openmw/mwrender/esm4npcanimation.cpp`** — 12 new kf sources per
  FNV NPC via the existing rename layer: `chair_*enter/exit` ×4
  directions → `sitenter*/sitexit*`, `stoolenter/stoolexit`, and the
  loops `dynamicidle_sit`→`sitloop`, `dynamicidle_sitstool`→`stoolloop`
  (added to `Animation::isLoopingAnimation`'s always-looping set — the
  files have plain start/end keys).
- Greetings while seated are suppressed for free: the greeting whitelist
  only fires for Wander/Travel/None front packages, and a seated actor's
  front package is UseFurniture.

## How we tested it

- **Unit tests** (components-tests, suite went 1498 → 1519 tests,
  1511 pass, same 7 pre-existing upstream Euler failures + 1 skip):
  - `testloadpack.cpp`: FNV PKDT behavior/type-specific flag decode with
    0xCD junk in the pad bytes (stream must not desync — the following
    PLDT still parses); PTDT object-type target kept raw (regression for
    the `mLocation.type`/`mTarget.type` fix).
  - `testwanderpackage.cpp`: sandbox flags carried; wander-type packages
    report no restrictions even with garbage type-specific flags; in-cell
    (PLDT type 1) radius-0 sandboxes treated as cell-wide while
    stationary wanders and near-ref sandboxes stay skipped.
  - `testfurnituremarkers.cpp`: real `Chair01.NIF` shape (three entries,
    `Chair01F` mask 0x40000004 → only the front marker, slot 2, heading
    3.141), all five ref classifications, bed refs skipped, zero
    mask/no-marker/empty cases, slot numbering across multiple marker
    records; the seated-facing turn aligns all three `Chair01.NIF`
    entries onto the same facing (the chair front), and stools keep
    their approach facing.
  - `testkeyframecontroller.cpp` (new, 8 tests): a B-spline interpolator's
    unsplined rotation/translation/scale come from its static transform when
    a track opts in as the accumulation root — including an identity
    rotation, which is what the chair enter animations rely on; splined
    channels ignore the static value; −FLT_MAX components and degenerate
    quaternions leave the channel absent; **ordinary bones that do not opt in
    keep the previous sequence's pose** (the guard that keeps the locomotion
    set unaffected); and the data-less `NiTransformInterpolator` path still
    pins all three channels as before.
- **In-engine** (`./play.sh --mitchell-sitting`, engine-log evidence per
  the milestone-2 verification lesson):

  ```
  02:39:23 AiUseFurniture: ...104c0c sitting down at slot 2 of ...157f2, seat (2287.71, 2267.89, 7359.74) for 89.2s
  02:46:25 AiUseFurniture: ...104c0c sitting down at slot 2 of ...157f2, seat (2287.71, 2267.89, 7359.74) for 65.5s
  02:47:34 AiUseFurniture: ...104c0c stood up from ...157f2
  --- final build (facing + root-motion pin) ---
  13:22:25 AiUseFurniture: ...104c0c sitting down at slot 2 of ...157f2, seat (2287.71, 2267.89, 7359.74) for 27.6s
  13:22:27 AiUseFurniture: seated: loop playing=1, actor (2287.71, 2267.89, 7359.74)
  13:22:56 AiUseFurniture: ...104c0c stood up from ...157f2
  --- seat choice + approach rework ---
  00:38:47.198 ESM4 AI: ...104c0c wanders r=1024 sandbox=1 flags=0
  00:38:47.937 AiWander: ...104c0c walking to seat slot 2 of ...157f2, 95.5 units away
  00:38:51.825 AiUseFurniture: ...104c0c sitting down at slot 2 of ...157f2, seat (2287.71, 2267.89, 7359.74) for 76.5s
  00:40:11.603 AiUseFurniture: ...104c0c stood up from ...157f2
  00:40:41.966 AiWander: ...104c0c walking to seat slot 2 of ...157f2, 242.7 units away
  00:40:45.992 AiUseFurniture: ...104c0c sitting down at slot 2 of ...157f2, seat (2287.71, 2267.89, 7359.74) for 53.5s
  ```

  **Time to the first sit, from the AI package starting: 0.7 s to decide,
  4.6 s to seated** (across six runs: 0.4–8.2 s to decide before the sit
  check was moved ahead of the wander branches, 0.4–0.9 s after). The
  measured baseline before this pass was **133 s** — three seat picks, two
  of them a chair in another room 932 units away that no path reaches, each
  costing a 2 s walk-up-and-give-up plus the 45 s post-claim cooldown. The
  second cycle above also shows the actor genuinely wandering between sits
  (242.7 units from the seat when it decided to come back), which it could
  not do before: standing up left it off the navmesh.

  Doc Mitchell (`00104C0C`) repeatedly walks to his exam-room `Chair01F`
  (`000157F2`), sits through the full enter → loop → exit cycle and
  resumes wandering; the seated diagnostic confirms the actor's actual
  position equals the computed seat point — the chair REFR (2288, 2268)
  at floor height — with the seated loop animation active, and the
  screenshots confirm the facing (back against the backrest, facing
  into the room). One observed cycle arrived on *top of the gurney*
  (slide start z 7392) and the sit-down slide stepped him down onto the
  seat correctly — the eroded-navmesh acceptance working as designed.
  Bed markers in his house are correctly skipped (`Skipping unsupported
  furniture marker ref 1 in ...nv_bedtwin01.nif`).

  The verification loop (including the user catching Doc floating in
  the first two screenshot sets and sitting backwards in the third)
  caught and fixed fourteen real bugs:
  1. **Animation queue cleared by movement residue** — with milestone 2's
     smooth movement the eased velocity keeps the movement state non-idle
     for ~⅓ s after the approach stops, and any movement state clears the
     animation queue (`character.cpp`), so the freshly queued sit
     animations died on the next frame (the AI cycle ran, Doc visibly
     stood). Fixed with a 0.6 s settle phase between turning and playing.
  2. **Off-navmesh stranding after stand-up** — the snap-back point was
     captured *after* snapping to the raw marker spot, which can lie just
     off the navmesh (the approach only needs to get within 48 units);
     the stranded actor stopped wandering and could no longer path to
     seats. Fixed by remembering the reached on-mesh spot before the snap.
  3. **Cross-room seat picks never path** — the FNV interior navmesh is
     fragmented per room; a claimed seat in another room left the actor
     standing for the full 30 s timeout. Fixed with the nearest-two
     candidate pool plus a 2 s "no path could be built" bail-and-retry.
  4. **Sitting in the air at the entry marker** — the design assumed the
     enter animation's root motion carries the actor onto the seat; it
     did not (bug 6 was masking it, and bug 8 later revealed the real
     root-motion behavior), so the actor sat down 55 units in front of
     the chair. Fixed with the entry↔seat slides and the marker-derived
     seat point.
  5. **Seat at the wrong height** — the seat z was initially taken from
     the position the approach reached, but the navmesh has polygons on
     top of low furniture (Doc's exam gurney and bed) and an approach
     ending up there put the seat 31–41 units above the floor. The
     marker's own z (the furniture's floor) is authoritative. The floor
     strip holding the entry marker turned out to be eroded out of the
     navmesh entirely (furniture bounds + agent radius), so elevated
     path endings are legitimate: the slide accepts them (stepping down
     also un-strands actors the wander AI walked onto furniture), and
     the stand-up only slides back when the entry was at floor level —
     otherwise the actor stands up at the seat and restored collision
     settles them beside it.
  6. **The slides silently did nothing** — `World::moveObject` was called
     with `movePhysics = false`, so the physics actor kept its old
     position and wrote it back the next frame; every earlier "seated"
     state actually left the actor wherever the approach had stopped
     (the floating in the air the user reported). With `movePhysics`
     on, the seated diagnostic shows the actor exactly at the seat point
     with the loop playing.
  7. **Sitting backwards, facing the chair back** (the user's third
     catch) — the recon had read the marker orientation as the seated
     heading; it is the *approach* heading pointing from the entry into
     the seat, and turning the actor to it seats them facing the
     backrest. Settled with BSA data across the furniture population
     (`Chair01.NIF`'s three entries all aim at the origin; the
     blackjack gambler markers aim at the table): the seated facing is
     the approach heading plus a fixed per-kind turn
     (`seatedHeadingOffset`, unit-tested), the turn the vanilla enter
     animation performs.
  8. **Enter animation root motion dragged the seated actor off the
     chair** — fixing bug 7 made the enter one-shot survive (with the
     old tiny turn, movement residue had been silently clearing it, so
     its motion was never seen — and under bug 6 all movement was
     undone anyway), and per-frame position tracing showed the actor
     gliding ~45 units backward off the seat with zero movement input:
     the animation's root replays the entry→seat journey and OpenMW
     accumulates those deltas into actor movement. The earlier
     "animations are in place" conclusion was an artifact of bug 6
     eating the motion. Fixed by pinning the actor at the seat (and at
     the stand-up spot during the exit) each frame while the one-shots
     play — the sit gesture reads in place at the seat, and the pin is
     entry-distance-independent so couches with longer entries work
     too.
  9. **The enter animation's turn applied twice** (the user's fourth catch,
     and the reason this report was rewritten) — the marker orientation
     reading from bug 7 was right, but the fix put the turn on the *actor*
     before the animation, and the animation then performed it again in the
     pelvis/spine tracks. Doc walked up, turned his back to the chair, sat
     facing the backrest with his legs out front, and snapped round when the
     loop took over. Fixed by holding the approach heading through the enter
     and stepping the heading at each handover instead; the per-frame trace
     above is the check.
  10. **The seated loop's frame differs from the enter animation's** — even
     with the actor heading right, `Bip01` rendered at the walk's rest pose
     during the enter (−90°) while `dynamicidle_sit` pins it to identity, so
     the two disagreed by 90°. Root-caused to OpenMW discarding a B-spline
     interpolator's static transform; `chair_forwardenter` pins `Bip01` to
     identity through exactly that field. A first attempt applied the static
     value to every bone and rotated the standing pose 90° instead — the rule
     is right but only for the accumulation root, which is the node Gamebryo
     owns and every sequence therefore specifies in full.
  11. **The pose blend un-cancelled the heading step** — with both of the
     above fixed, the handovers still swept 180° because the actor's heading
     changes on one frame while the default 0.25 s animation blend eased the
     pose across ~30. `duration: 0` rules for the furniture transitions make
     the cut simultaneous. The same investigation turned up the seated loop
     being dropped from the character controller's queue ~2 s early, leaving
     the actor standing in the idle pose on the chair; `Stage::Seated` now
     re-arms it.
  12. **Sinking through the chair, then a lurch** (the user's fifth catch) —
     the approach ends on a navmesh polygon on top of the adjacent bed, 32
     units up and a tolerance-width short of the marker, and the sit-down
     slide then carried the actor down through the chair from there before
     freezing for the rest of the animation. Split into two: a corrective
     step onto the marker *before* the animation starts (down beside the
     chair, not through it), and entry→seat travel driven by the animation's
     own completion. Traced per frame: the actor now holds the marker's floor
     plane for the whole sit (`dz = 0` throughout) and closes on the seat
     smoothly — 54.3 → 47.4 → 34.9 → 20.2 → 7.3 → 0.4 units.
     Making the approach itself hold out for a floor-level arrival was tried
     and reverted: the actor walked *further* onto the furniture chasing the
     marker and stranded himself on a polygon he could not path off, killing
     the sandbox permanently.
  13. **Half the seat picks were a chair in another room** — the
     nearest-two random pool (bug 3's fix) put an unreachable chair 932
     units away in the pool for every reachable one, so a coin flip decided
     whether a sit attempt was wasted, and every waste burnt the 45 s
     cooldown that was being set at *claim* time rather than after an actual
     sit. Together those two turned a ~1 s decision into a 133 s wait.
     Fixed by probing reachability at selection time and by making the long
     cooldown conditional on the actor having really sat down.
  14. **Stranded at the chair after standing up** — Doc's marker is inside
     the bed's collision, so restoring collision at the end of the exit
     popped him onto the bed, off the navmesh, where no path can be built:
     he stood there for five minutes, then re-sat from a standstill,
     forever. Two intermediate attempts were rejected on evidence: snapping
     to the nearest navmesh point (it is 157 units away — a teleport across
     the room), and walking back out (the walk climbs the same bed, and with
     collision restored he is standing on it before the first frame runs).
     Fixed by having the exit animation land him on the spot the approach
     path ran out at, which is walkable by construction.
- **Saloon finding**: the planned patrons-on-stools scene is blocked on
  scripting, not furniture — Trudy, Joe Cobb and all four Powder Gangers
  are *initially disabled* ACHRs (record flag 0x800) that vanilla enables
  via quest script; the two live NPCs (Sunny, a settler) have no
  wander/sandbox packages (the settler uses a travel-to-furniture-REFR
  package — a later milestone). Their in-cell sandbox packages select
  correctly now (unit-tested), so the scene comes alive when NPC
  enable-scripts land.

- **Per-frame orientation trace (the orientation fix's real evidence).**
  A temporary probe logged, every frame, the actor's own heading and the
  world-space facing of `Bip01 Pelvis` (measured off the hip left–right axis,
  which stays horizontal through a sit — the forward axis tips vertical and
  the head is useless as a proxy because a seated NPC turns it). Doc's chair
  faces **+5.70°**, so that is the correct seated facing. Body facing across
  the whole cycle, final build:

  | handover | body before | body after | step |
  | --- | --- | --- | --- |
  | idle → `sitenterfront` | −175.74° | −175.68° | **+0.06°** |
  | `sitenterfront` → `sitloop` | +3.33° | +6.00° | **+2.67°** |
  | `sitloop` → `sitexitfront` | +6.00° | +5.94° | **−0.06°** |
  | `sitexitfront` → idle | +13.14° | +7.38° | **−5.77°** |

  Standing pose relative to the actor reads **+1.99°** before the sit and
  **+1.79°** after it — the actor walks away exactly as it arrived, and the
  seated loop ran 12,229 frames with no drop-out. For comparison, the same
  trace on the two earlier attempts: the original build ended the enter
  animation **93°** off (the user's "sideways, then turns 90 degrees"), and
  the first fix attempt made it **183°** off (the user's "sits with his face
  to the chair back, then turns 180 degrees") — both exactly as predicted by
  the arithmetic once the enter animation's own turn was accounted for.

### Screenshots

One verified cycle at Doc's exam-room chair (final build, 13:22:16 –
13:22:59; the seated diagnostic logged the actor at the exact seat
point with the loop playing during this cycle, and he sits facing out
of the chair, back against the backrest):

| walking up to the chair | seated in it (DynamicIdle_Sit) | back on his feet after |
| --- | --- | --- |
| ![approach](doc-approach.png) | ![seated](doc-seated.png) | ![stand-up](doc-standup.png) |

After the orientation fix — lowering onto the seat, and the settled seated
pose (back against the backrest, facing out of the chair, knees forward):

| mid enter animation | seated |
| --- | --- |
| ![enter, fixed](doc-enter-fixed.png) | ![seated, fixed](doc-seated-fixed.png) |

The whole exam room from the scenario's vantage, with Doc seated — the
`--mitchell-sitting` scenario now spawns the player here (back from the
chair, pitched down, vanity camera disabled) so the walk-up, the sit and
the stand-up are all in frame without touching the controls:

![seated, room vantage](doc-seated-room.png)

Working copies also in the workspace `screenshots/` directory
(`2026-07-28-fnv-furniture-*`, `2026-08-2*-fnv-furniture-*`).

### The isolated rig: `./play.sh --sit-lab`

Every shot above was taken in Doc's exam room, and that room is a poor
witness. Measured off the cell record: his ACHR stands at
(2288.8, 2244.4), his chair at (2288.0, 2267.9) — **23.5 units apart**, so
he spawns on top of the seat he is meant to walk to — and `NVbedtwin01`
sits at (2281.6, 2377.6), 110 units behind the chair, which is the bed the
navmesh lets him climb on the way in. Nothing in a frame like that
separates a furniture bug from the room.

`--sit-lab` runs the same cycle with the room taken out of it. A disposable
data directory (workspace `sitlab/`, passed only by this scenario via
`--data`/`--content`, never in `openmw.cfg`) carries one global Lua script
that relocates the vanilla references: Doc's own `Chair01F` and Doc himself
onto the empty floor of **Nellis Hangar 1**, 600 units apart in a straight
line, plus four fill lights so the walk is readable. No records are added
and no assets authored — it only moves existing refs, so deleting `sitlab/`
removes the whole thing.

Picking the room was the work. Notes, so nobody repeats it:

- **Doc's house cannot host a clean approach.** Rasterising the game's own
  NAVM polygons for the cell (`tools/navroom.py`) gives a largest
  obstacle-free rectangle of **1488 x 128** — a hallway. There is no
  600-unit run with clearance anywhere in it.
- **Bethesda's empty debug halls do not work.** `GreenRoom` (2304 x 2048
  clear) and `HDCombatTest` (1072 x 1216) look perfect and are useless:
  **OpenMW generates no navmesh in either**. An actor dropped in
  `HDCombatTest` reports no navmesh under his own feet and never moves; in
  `GreenRoom` he drifts inside a ~150-unit patch. Both ship vanilla NAVM
  records, so this is our generation, not missing source data. Ruled out as
  a property of the rooms and not of the method by two controls: the run
  was repeated from a **deleted navmesh cache** (Doc still walks and sits
  in his own house, so generation itself is healthy), and Doc was
  **teleported by the same script within his own house** (he wandered and
  then walked 218 units to a seat, so relocating an actor at runtime does
  not break his pathing). Worth its own look later — it is the same
  navmesh-generation area as the "polygons on top of the bed" delta below.
- **OpenMW's navmesh is smaller than the vanilla one even where it works.**
  In the hangar the first chair placement, chosen from vanilla NAVM,
  had its approach spot snapped 175 units away onto ground no path could
  reach. The rig's coordinates are inside the region Doc's own wander
  actually covered over two minutes of sampling.
- **A chair placed at floor level is never taken.** `Chair01F`'s OBND runs
  from z = -26, so its origin belongs 26 units up; drop it to the floor and
  the entry marker goes under the navmesh. The vanilla ref's 25.7-unit
  offset is reproduced exactly.

The three seat-rejection paths in `AiWander::useNearbyFurniture` now log at
Verbose why an actor did not take a seat — no free seat in radius, no
navmesh near the entry spot, or no path to the approach spot, each with the
coordinates. Every finding above came out of those three lines; without
them a failed sit is silent.

| walking the 600 units in, over bare floor | seated, nothing else in frame |
| --- | --- |
| ![lab approach](lab-approach.png) | ![lab seated](lab-seated.png) |

From a cold start the rig is up and Doc is walking to the seat inside
0.2 s (`sitlab: rig up ... 600 units` at 02:52:45.215, `walking to seat
slot 2 ... 545.4 units away` at 02:52:45.397).

Supporting tools added under the workspace `tools/`, all reading
`FalloutNV.esm` directly: `esm4scan.py` (TES4 record/GRUP reader),
`cellmap.py` (every ref in a cell with position and model), `roomclear.py`
/ `roomscan.py` (clear floor from object bounds — superseded, it mistakes a
large rubble prop for a floor), `navroom.py` (clear floor and ASCII maps
from the game's NAVM records, which is the honest measure),
`nifmarkers.py` (BSFurnitureMarker dump from a NIF) and `shot.sh`
(verification screenshots of the running game).

## Measured performance

- All furniture logic is event-driven: seat searches run only on the
  wander reaction tick behind a 25 % roll and cooldowns (30 s after a sit,
  8 s when nothing was found, so a chairless room scans ~7 times a
  minute), markers are parsed once per FURN base record and cached, and a
  seated actor costs exactly one queued looping animation (the solver
  early-outs on the disabled-collision path). A scan costs at most four
  `findNearestNavMeshPosition` queries and four path queries — bounded by
  the candidate limit, and only on the tick that decides to sit. No new
  per-frame work exists outside an active sit cycle.
- F3 at the Doc-house vantage with the sit system active read
  **295.95 fps**, i.e. pinned at the 300 fps engine cap (measured in a
  640×388 window; the milestone-2 120 fps baseline used a full-size
  window, so the numbers are not directly comparable — the meaningful
  observation is the cap was reached with furniture AI running and an
  NPC mid-sit-cycle).
- Animation load: +12 kf sources per FNV NPC (25 total). No observable
  hitch on cell load; sources are shared through the keyframe cache.

## Known remaining deltas / follow-ups

- Beds (sleep), lean markers and idle-marker (IDLM) sandboxing are not
  implemented; bed/unknown marker refs are skipped with a verbose log.
- Seated flavor idles (`sitchairdrinka`, talk/listen variants) and the
  IDLE condition tree are deferred — the loop is always
  `DynamicIdle_Sit`/`DynamicIdle_SitStool`.
- Seat claims and the seated state are not persisted: saving while an NPC
  sits reloads them standing at the seat (collision restored by default),
  and they resume wandering.
- The player cannot use furniture yet (activation is a separate feature).
- Package conditions/schedules are still ignored (milestone-2 delta), so
  NPCs sandbox all day.
- The saloon patrons stay standing until NPC enable-scripts exist (they
  are initially-disabled references), and travel-to-furniture-REFR
  packages (the settler at the bar, Doc's `FirstPosition`) are not
  interpreted yet.
- The seat point is geometric (entry projected along the approach
  heading onto the model's seat line); exotic furniture whose seat is
  off that line would need per-model tuning — `Stool01.NIF`'s marker
  keeps a ~20-unit lateral offset from the stool axis either way (its
  enter animation apparently steps sideways; revisit with the saloon
  milestone), and the six markers of `Bench02.NIF` are authored to
  converge near its center regardless of interpretation. The navmesh polygons on top of low
  furniture (the exam gurney) occasionally leave an NPC standing on it
  between sits — a navmesh-generation artifact, not a furniture one.
- **The navmesh around furniture is still wrong, and the last stride pays
  for it.** OpenMW generates its navmesh from collision: a bed or gurney
  under the actor's step height becomes walkable, while the strip of floor
  beside a chair is eroded away by the agent radius. At Doc's chair the
  nearest navmesh point to the entry marker is **157 units** away and the
  marker itself sits inside the bed's collision. The approach now paths to
  that walkable point and walks the rest, so it no longer climbs the bed on
  the way in and the sit starts at floor level — but the walked leg can be
  blocked by the chair it is heading for, leaving up to ~80 units for the
  corrective step to glide. The real fix is to stop generating navmesh over
  furniture, or to load the hand-authored `NAVM` records the ESM already
  carries — either is its own milestone. Two things not to retry: making
  the approach hold out for a floor-level arrival (the actor chases the
  marker onto the furniture and strands itself), and walking the actor out
  after standing up (with collision restored on a buried marker it is
  already on the bed before the first frame).
- The orientation contract is verified in-engine for the **front** chair
  entry only, because `Chair01F` is the one active marker in Doc's house.
  The other four turns (left/right/back/stool) are verified against the kf
  data and unit-tested, but no in-engine cycle has exercised them yet — the
  saloon stools are the natural place, and they are blocked on NPC
  enable-scripts (see the saloon finding).
- The `duration: 0` blend rules live in the global
  `animations/animation-config.yaml`, which only loads when
  `smooth animation transitions` is enabled. With that setting off every
  transition is already instant, so both paths are correct, but the rules
  are Morrowind-facing data carrying FNV-specific entries — a per-kf
  override shipped next to the FNV animations would be tidier if the file
  ever needs to stay upstream-clean.
- Death mid-sit releases the seat via the execute-path check; a corpse
  could briefly remain in the seated pose if the actor dies in the same
  frame the package is removed externally (no combat reaches these NPCs
  yet).

## Review

- Pending: the full review pass (correctness, template/instance safety,
  performance, test coverage) runs after user approval of this report,
  before the merge, per the workflow.
