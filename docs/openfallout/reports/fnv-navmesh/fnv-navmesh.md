# FNV navmesh — adopting the game's own `NAVM` records

Branch: `feature/fnv-navmesh`. Spec and plan live in the workspace at
`docs/specs/2026-08-23-fnv-navmesh-design.md` and
`docs/plans/2026-08-23-fnv-navmesh-plan.md`.

## What was missing

OpenMW builds its navmesh by guessing: it voxelises whatever collision
geometry a cell happens to contain and runs Recast's filter chain over it to
decide what an actor may stand on. Fallout: New Vegas does not need guessing —
`FalloutNV.esm` ships 4771 hand-authored `NAVM` records, 674,700 triangles of
walkable surface that Bethesda placed by hand. The engine parsed the record
header and threw the contents away.

The roadmap recorded three consequences, found while building the furniture
test rig:

1. Some interiors get no navmesh at all — `GreenRoom` and `HDCombatTest` named.
2. Where it works the mesh is smaller than the vanilla one, so a spot picked
   from `NAVM` can be unreachable in-engine.
3. Polygons are generated **on top of low furniture**, which is why a sandbox
   actor's walk to a chair could climb the bed beside it.

(3) is the one with a mechanical cause. Recast's
`rcFilterLowHangingWalkableObstacles` re-marks any obstacle standing within
`walkableClimb` of walkable floor as walkable itself:

```c
if (!walkable && previousWasWalkable && (int)span->smax - (int)previousSpan->smax <= walkableClimb)
    span->area = previousAreaID;
```

`walkableClimb` is `sStepSizeUp` = 34 world units — the height physics genuinely
lets an actor climb. So the threshold that creates the bug and the threshold
that lets the actor step over a crate are the same number, which is why the fix
could not be a tuned constant.

Measured over `GSDocMitchellHouse`, vanilla's answer is unambiguous — no
walkable surface exists on top of any furniture in the cell:

| Object | OBND height | NAVM triangles inside footprint |
|---|---|---|
| `NVbedtwin01` | 125 | **0** |
| `Gurney01` | 69 | **0** |
| `OperatingTableR01` | 77 | **0** |
| `SubDiningTableDirty01` | 55 | **0** |
| `Table02` | 48 | **0** |
| `SubEndtableDirty01` | 37 | **0** |

## How it was implemented

Seven commits, each with its tests green before the next:

| Commit | What |
|---|---|
| `db1eed1a` | Parse FO3/FNV `NAVM` |
| `d30819d7` | Index the records by cell |
| `af1cfe18` | Carry an authored surface through the recast mesh |
| `64439afb` | Rasterize it under its own filter rules |
| `98586d13` | Feed each cell its surface on load |
| `aabbe187` | Treat collision as obstacles only where a surface is authored |
| `491a37d5` | Name the stage that drops a navmesh tile |

**Parsing** (`components/esm4/loadnavm.{hpp,cpp}`). FO3/FNV split the mesh
across sibling subrecords (`NVER`, `DATA`, `NVVX`, `NVTR`, `NVCA`, `NVDP`,
`NVGD`, `NVEX`) instead of Skyrim's single packed `NVNM`. The new branch
accumulates them into the existing `NVNMstruct` so everything downstream sees
one shape. Counts come from subrecord size rather than `DATA`, because the two
disagree in shipped records; a mismatch warns rather than trusting either.

**Storage** (`apps/openmw/mwworld/store.{hpp,cpp}`, `esmstore.{hpp,cpp}`).
`Store<ESM4::NavMesh>` keyed by `ESM::FormId`, with a per-cell index built by
`preprocessNavMeshes()`. That is called explicitly from `ESMStore::setUp()`
rather than by the usual sweep: `assignStoreToIndex` only registers stores
convertible to `DynamicStore*`, and a `FormId`-keyed store is not one, so an
overridden `setUp()` would never have run. The sibling reference stores use the
same explicit call for the same reason.

**A separate mesh, not a merged soup** (`components/detournavigator/`). The
authored surface is carried as its own `Mesh` alongside the collision mesh,
because the two must be rasterized under *different* filter rules and a merged
soup could not be. `RecastMesh` gained `getSurface()` and
`isSurfaceExclusive()`; `TileCachedRecastMeshManager` stores one surface per
cell with a `TilesPositionsRange`, following the existing heightfield pattern
exactly.

**Filter rules** (`makenavmesh.cpp`). For tiles whose surface is authored:

- `rcClearUnwalkableTriangles` is skipped for the surface. Measured across all
  674,665 vanilla triangles, **3.04% are steeper than OpenMW's 46° limit** —
  ramps and steep stairs actors are meant to use. The filter exists to reject
  steep *collision* faces that were never meant to be floor; an authored
  navmesh has none by construction.
- `rcFilterLedgeSpans` is skipped, for the same reason applied to catwalk and
  stair-top edges vanilla deliberately included.
- Erosion and `rcFilterWalkableLowHeightSpans` are **kept**. Erosion is not a
  defect (see below) and headroom is physically real.

**Obstacles** (`aabbe187`, interiors only). Where a surface is authored,
collision geometry is rasterized with `AreaType_ground` demoted to
`AreaType_null`, so it can block but never *be* floor; and
`rcFilterLowHangingWalkableObstacles` is skipped, since it exists to recover
steps that collision-derived geometry loses and an authored surface already
contains every step the game intended.

The step-over rule then falls out of Recast's own span merging rather than a
hand-written height test. `addSpan` merges overlapping spans and takes the
higher area when their tops are within `flagMergeThreshold`, which OpenMW
passes as `walkableClimb`. The surface is rasterized before collision, so
collision is always the incoming span: an obstacle within 34 units of authored
floor merges and keeps the floor's walkable area (the actor steps onto it);
anything taller keeps its own null area and stays an obstacle. Both sides of
that are the same 34 units physics uses to climb.

**Scope: interiors.** An interior's authored mesh covers every tile it touches,
so demoting collision there is safe. An exterior tile can straddle a cell that
ships no navmesh and would lose its floor entirely, so exteriors keep both
sources walkable until that seam is measured. Cells with no `NAVM` — and all of
Morrowind — behave exactly as before.

**Cache invalidation.** The authored surface and its exclusivity flag are part
of the serialized recast mesh, so they key the `NavMeshDb` tile cache;
`navMeshFormatVersion` went 2 → 4 across the milestone.

## How it was tested

**Unit tests — 36 added, all green.** The only failures in the tree are 7
pre-existing `MiscToEulerAnglesZYXQuatTest` cases, confirmed failing identically
on a clean stash of this branch.

| Suite | Count | What it pins |
|---|---|---|
| `Esm4LoadNavmTest` | 9 | truncated `NVVX`/`NVTR`, counts disagreeing with `DATA`, degenerate mesh, `0xFFFF` border links, the real out-of-range `NVDP` index, missing optional subrecords, `NVGD` bounds |
| `MWWorld` navmesh store | 4 | lookup by cell, empty for cells without `NAVM`, every record of a cell kept, index rebuilt |
| `RecastMeshBuilder` surface | 6 | surface kept apart from collision, tile filtering, seam-straddling triangles kept whole, invalid indices skipped |
| `TileCachedRecastMeshManager` surface | 6 | per-cell add/remove, tile range, revision bump |
| `DetourNavigatorMakeNavMeshTest` | 11 | the rasterization rules below |

The rasterization tests are built as differentials, so each proves the rule
rather than just the outcome:

- A 60° **authored** surface produces polygons; **the same 60° slope offered as
  collision is still discarded.**
- Tall furniture under an exclusive surface produces **no polygon above floor
  level and a carved-out hole in the walkable area**; the **same geometry
  without exclusivity still gets climbed**, which is the pre-existing behaviour
  exteriors keep.
- A 20-unit obstacle under an exclusive surface **keeps the walkable footprint
  unchanged** — the actor steps over it rather than walking round a hole.
- A collision-only tile is never exclusive, so Morrowind is untouched.

Two test bugs were found and fixed while writing these. The slope helper
computed rise over half the run, making a "60°" slab actually 40.8° — below the
test limit, so both slope tests had been passing trivially. And the first
low-clutter assertion used polygon *height*, which reads 0 for a stepped-over
object because it merges into the floor region; it now measures walkable
*area*, which is what actually distinguishes a step-over from a hole.

**In-engine.** All runs from a deleted `navmesh.db`.

*Doc Mitchell's house* — see the next section. The first version of this
report claimed, from 34 position samples five seconds apart, that actors no
longer climbed the furniture there. They did; the sampling could not see it.
The measured account, and the actor-side fixes it led to, are below.

*`GreenRoom`* — `./play.sh --green-room`. Doc walks continuously, covering
~1500 units of floor, holding z = 7041 throughout. **The roadmap's blackout
does not reproduce here.**

*`HDCombatTest`* — `./play.sh --hd-combat`. Doc does **not** move, in 80
seconds. See follow-ups: this is a genuine defect, but it is not this one.

## The actor side: what the first verification missed

The navmesh was right and the actor was still wrong. With `togglenavmesh` on,
the walkable surface visibly stopped at the bed and the chair; with the camera
on Doc, he stood on top of both. This report had been merged on the strength
of 0.2 Hz telemetry and one still frame, and was reverted when the user saw
him floating. What follows was measured with a per-frame tracer
(`navlab/scripts/navlab/trace.lua`, read by `tools/navtrace.py`) and
filmstrips, not sampled.

### What the trace showed

Doc, in his own house, re-approaching the chair in the corner of his bed
(`./play.sh --mitchell-rechair`, which puts him back on the floor 200 units
from that chair whenever he wanders off, so one run holds several
approaches). Before any fix, every one of four approaches and four stand-ups
did the same thing:

| Stage | Measured |
|---|---|
| Spawn | Doc's reference is placed inside the chair's footprint; physics resolves him **onto the chair top, +55**, for 1.5 s, and the first approach "arrives" while he is still up there |
| Approach | path ends on the floor ~110 units from the entry marker; the walked leg heads straight for the marker, clips the chair's west side and **steps up onto its seat (+32) for 1.3 s**; the glide onto the marker starts from up there |
| Stand-up | exit spot = where the approach path ended, **72–83 units west** of the seat; the exit animation steps forward while the body is dragged sideways |

Three causes, none of them the navmesh:

1. **`PathFinder::update` consumes path points by 2-D distance**, so an actor
   standing on a chair 32 units horizontally from the approach spot had
   "arrived". `mPathEnd`, trusted as known walkable ground, was the chair top.
2. **`sClimbTolerance` could only fire after the step.** Physics resolves a
   step-up in a single frame, so by the time the actor is measurably higher it
   is already standing on the chair.
3. **The furniture package's "collision off" had never been in effect.**
   `Actors::update` calls `setActorCollisionMode(ptr, true, …)` for every
   living NPC every frame, right before the controller queues movement. The
   sit and stand glides only worked because `moveObject` overrides physics
   each frame; the package's own comment blaming collision for lifting the
   actor during the slide was describing this.

### The fixes

- **Actors placed on a seat start seated.** `FurnitureSeats::findSeatUnderActor`
  finds an unclaimed seat whose seat spot is within 36 units of the actor
  (a chair's half-extent plus an actor's radius is 38, so one standing beside
  a chair does not qualify); `AiWander` checks it once on its first sandbox
  tick and stacks `AiUseFurniture` with `startSeated`. The navmesh is not
  queried at that point — it is still being built on the first tick — the
  ground to stand up onto is looked up at stand-up time instead.
- **The walked leg stops before contact.** Each frame a sphere of the actor's
  collision radius is swept one stride ahead along the walk
  (`castSphere`, world and doors only), its underside 4 units above the feet
  so the floor is never a hit; the leg ends on the first hit. The climb check
  stays as a backstop.
- **The rest of the way is walked with collision genuinely off.**
  `CreatureStats::setNoclip` is honoured by `Actors::update`, so the package's
  `setActorCollisionMode(actor, false, true)` — internal off, body kept so the
  player still cannot walk through a seated NPC — survives the frame. The
  marker is then reached on foot, animated, rather than glided to in the idle
  pose; the corrective step that remains is a frame's travel. Noclip movement
  follows the actor's pitch, and Doc's reference is placed at −4°, so the
  package uprights the actor when it takes collision off.
- **The stand-up follows the animation.** The exit drives the body from the
  seat to the entry marker, which is what `sitexitfront` is authored to do.
  Only if the marker is not standable (this chair's is inside the bed's edge;
  the chair-to-bed gap is 30 units and Doc's collision box is 46 wide) does
  the actor then turn and walk, collision still off, to the ground the
  approach came in over — 66 units, at walking pace, legs moving. `mPathEnd`
  is gone.
- A walked leg turns on the spot until within 40° of its target before
  setting off, because a stand-up leaves the actor facing away from the seat
  and the first version walked forward while turning, read that as a stall
  and snapped 66 units.

### Measured after

Same scenario, same rig, per-frame trace at the engine's frame rate
(50–60 Hz). The filmstrips below were captured as stills at the rate
`screencapture` actually achieves with the game rendering, **about 1.5 frames
per second**. The tool has since been rebuilt around a screen *recording*
(~56 fps, frames cut out at 4 per second, recording kept as `capture.mp4`);
a 150 s run through it (`screenshots/filmstrip-rec-test/`) shows the same
stand-up and approach at quarter-second resolution, and nothing the stills
had not shown.

| | Before (300 s, 4 approaches / 4 stand-ups) | After (891 s, 9 approaches / 10 stand-ups) |
|---|---|---|
| Spawn | on the chair top, +55, for 1.5 s | seated from the first AI tick (one 0.2 s sample at the placed height before it) |
| Walked leg ends | `climbed`, +32, standing on the chair seat, every time | `blocked` at floor level, 90–110 units from the marker, every time |
| Time above the floor per approach | 1.3 s at +32 (one at +41) | **0** |
| Reaches the marker | by a 0.4–0.5 s idle-pose glide from up on the chair | walked, animated, to within 4–6 units; 0.2 s corrective step |
| Stand-up destination | path end, 72–83 units west of the seat, during the exit animation | entry marker, then a 1.2 s walk to the ground spot 66 units away |
| Off-floor samples outside the spawn | 5 episodes | **none** |
| Speed bursts not caused by the rig's own teleport | 2 (the glides) | 1 frame of 588 u/s: the spawn placement onto the seat |

The before/after logs are kept at `screenshots/2026-08-23-rechair-before-run.log`
and `screenshots/2026-08-23-rechair-final-run.log`; `tools/navtrace.py`
reproduces every number above from them.

Frames from the final run, every one of them looked at on contact sheets:

Spawn — seated from the first frame rather than lifted onto the chair:

![Spawn](2026-08-23-fnv-navmesh-actor-spawn-seated.png)

Stand-up — rises in front of the chair, turns, walks off to the floor spot:

![Stand-up](2026-08-23-fnv-navmesh-actor-standup.png)

Re-approach — walks up on the floor, stops beside the chair, turns, sits:

![Re-approach](2026-08-23-fnv-navmesh-actor-approach.png)

Path maps from the trace, before and after, over the room's own object
footprints (orange = furniture; colour = height above the floor):

Before — the walked legs (cyan star: path end; magenta: leg over) turn
orange at the chair's corner as he climbs it, and every stand-up is a
straight line from the seat to the path end on the left:

![Before](2026-08-23-fnv-navmesh-actor-path-before.png)

After — every leg stays floor-coloured, the approaches curve past the
chair's corner onto the marker, and the stand-ups go to the marker and then
off to the ground spot:

![After](2026-08-23-fnv-navmesh-actor-path-after.png)

Two further runs with the same instrument:

- **Natural** (`./play.sh --mitchell-navcheck`, nothing moves him, 317 s):
  two full cycles, both back to the bed-side chair because it is the
  nearest; no off-floor sample, no speed burst at all.
- **The other chair** (`./play.sh --mitchell-rechair2`, the rig aimed at the
  `Chair01F` at (1405, 2188), whose entry marker *is* on the navmesh, 257 s):
  two cycles; the solid leg stops `blocked` 56 units out, the walk-through
  takes 0.7 s, the stand-up ends on the marker and no walk-off is needed.
  An earlier run of the same scenario also took him to a bed-type
  `FURN` marker (`0x212429a`) on the way: solid leg `arrived`, 0.4 s
  walk-through, clean sit and stand. No off-floor sample in either run.

That earlier run also exposed a robustness hole: the rig teleported him
mid-sit (its target was the other chair) and the stand-up dragged him 1150
units back to the seat he had been moved off. A seat the actor is found more
than 96 units from while seated is now abandoned where he stands, and the
rig no longer moves him unless he has walked 50 units in the last five
seconds.

What this covers: three seat markers in one room, one actor. The mechanisms
are general (the sweep, the noclip walk and the start-seated check know
nothing about these chairs), but the measurement is of this room.

To reproduce any of it:

```bash
./play.sh --mitchell-rechair          # or --mitchell-rechair2, --mitchell-navcheck
./tools/filmstrip.sh <name> 300 500   # prints the achieved rate
pkill -f MacOS/openmw
cp scenarios/last-run.log screenshots/filmstrip-<name>/run.log
toolchain/pyenv/bin/python tools/navtrace.py screenshots/filmstrip-<name>/run.log \
    --frames screenshots/filmstrip-<name> --out screenshots/trace-<name>
toolchain/pyenv/bin/python tools/contactsheet.py screenshots/filmstrip-<name> --from <ms> --to <ms>
```

## Root cause of the "no navmesh at all" cells

Per repo convention this was chased independently rather than declared fixed.
`fillPolyMesh` now names the stage that gave up, which turns the question into
a log line. What that log says:

- **Both cells generate a navmesh from collision alone**, cold cache, on this
  tree. `GreenRoom` covers its whole room across 12 tiles at 7–32 polygons
  each, with zero bail-outs; `HDCombatTest` covers its core. **The roadmap's
  "no navmesh at all" is wrong for both cells.**
- `HDCombatTest`'s edge tiles do black out, and now say why: *"no walkable
  region survived erosion and the minimum region area"*. Those tiles hold about
  1% of a tile's worth of floor; eroded by the agent radius, what is left is
  below the 64-voxel minimum region area and every region is discarded.
- **`HDCombatTest`'s actor still cannot move, and this milestone is not the
  cause.** Doc stands on an authored triangle at the correct height, 512 units
  from the nearest boundary, in a tile that produced 3 polygons. He fails to
  move identically with exclusivity disabled *and* with the authored surface
  disabled entirely — i.e. exactly as the tree behaved before this branch. The
  defect is downstream of navmesh generation and is left as a named follow-up.

## Erosion — the gate

`rcErodeWalkableArea` pulls the walkable surface back by one agent radius,
because OpenMW's navmesh is a *centre-point* surface while vanilla's is not:
Bethesda's pathing does its own radius avoidance at runtime, so its polygons run
right up to the walls. A navmesh built from `NAVM` is therefore expected to come
out about one agent radius smaller than the raw vanilla polygons, **and that is
correct**. The roadmap's "mesh is smaller than vanilla" should be re-stated: the
defect is only whatever is lost *beyond* erosion.

The risk that erosion does carry is disconnection, so that got its own gate.
New tool `tools/naverode.py` erodes every interior's authored mesh by the agent
radius and reports both the loss and the connectivity change:

```
358 interiors with an authored navmesh
GATE: erosion disconnects or empties      10 cells
area lost to erosion (expected, not a defect): median 14%, 90th pct 22%, max 43%
```

**10 of 358 interiors (2.8%)** lose connectivity — a corridor narrower than two
agent radii vanishes and the room becomes two or more regions an actor cannot
path between. Largest first: `RocketLabBasement`, `Gomorrah01`, `2EOVault21`,
`NellisHangar1b`, `HiddenValley01`, `Gomorrah02`, `SSHQ01`, `2CCampGolfResort`,
`SLDeadWindCavernINT`, `Vault11a`. These are real gameplay spaces and this is
the milestone's most significant known delta.

Caveat on the number: the tool rasterises at a 16-unit grid while the engine
erodes on a 6.8-unit voxel grid, so it is an indicator with margin either way,
not a simulation of the engine. It is meant to name cells worth looking at.

## Measured performance

Cold cache, per cell, worker-thread time. "Before" is the same binary with the
authored surface suppressed, which exercises exactly the pre-branch pipeline.

| Cell | Before | After | Tiles built |
|---|---|---|---|
| `GreenRoom` | 60.9 ms | **48.5 ms** | 24 → 24 |
| `GSDocMitchellHouse` | 40.6 ms | **32.5 ms** | 12 → 12 |
| `HDCombatTest` | 7.8 ms | 9.6 ms | 6 → 6 |

Navmesh building is ~20% cheaper per cell in the two cells with real floor
area. Rasterization does *more* work (both sources are rasterized), but the
demoted collision leaves far fewer walkable spans for the compact heightfield,
region and contour stages, which is where the time goes. Slowest single tile
observed: 4.8 ms.

**Resident store**, computed from `FalloutNV.esm`:

| | |
|---|---|
| Records | 4771 |
| Vertices | 500,693 (5.73 MiB) |
| Triangles | 674,700 (10.30 MiB) |
| `NVEX` / `NVDP` / `NVCA` | 1.12 MiB |
| **Total resident** | **18.0 MiB** |

Slightly above the plan's 15 MiB estimate, which had not counted `NVEX` at its
real 12 bytes per entry.

**Per-frame: unchanged.** Nothing here touches the frame loop — tiles are built
on the async updater's worker threads and pathing queries the same `dtNavMesh`
as before.

**One inefficiency found and measured.** A cell's surface is registered with a
tile range taken from the whole-cell AABB. `HDCombatTest`'s `NAVM` records are
scattered over 33 tiles of *y*, so 118 tile jobs are enqueued where collision
alone enqueued 8 — 112 of them empty. Measured cost of all 118 jobs: **20 ms**
wall clock, one-off at cell load. Real but negligible; listed as a follow-up
rather than fixed, since fixing it means deriving the changed-tile set from the
triangles instead of the AABB.

## Screenshots

Doc walking in `GreenRoom` — the cell the roadmap listed as having no navmesh
at all, from a cold cache:

![Doc wandering in GreenRoom](2026-08-23-fnv-navmesh-greenroom-wander.png)

Doc walking the floorboards in his own house, passing the bed at floor level.
This is the shot the furniture milestone could not take:

![Doc at floor level past the bed](2026-08-23-fnv-navmesh-mitchell-floor.png)

`HDCombatTest`, the honest one — Doc stands motionless on open floor that both
the authored mesh and the generated one cover. Unchanged by this branch:

![Doc motionless in HDCombatTest](2026-08-23-fnv-navmesh-hdcombat-stuck.png)

## Known remaining deltas and follow-ups

1. **`HDCombatTest` actors cannot path**, despite standing on a navmesh with
   polygons. Pre-existing, unaffected by this branch, and now the only part of
   the roadmap's navmesh entry still open. Next step is the actor/pathing side,
   not generation.
2. **10 interiors are disconnected by erosion** (list above). The fix is
   per-agent-radius handling, not disabling erosion.
3. **Exteriors keep the union** of authored surface and collision, so furniture
   climbing is still possible outdoors. Widening exclusivity needs the
   straddling-tile seam measured first — ~32% of populated exterior cells ship
   no `NAVM`.
4. **Empty tile jobs** from the whole-cell AABB range (20 ms, above).
5. **`NVEX` cross-cell links are parsed and stored but unused**; exterior
   cell-to-cell paths rely on tile adjacency.
6. **`NVCA` cover triangles parsed and stored but unused** — for combat AI later.
7. **The last stretch to a marker is walked with collision off**, so the body
   clips whatever edge stopped the solid leg for a few frames (the chair's
   corner here). At 4 frames/s the approach sheet shows him passing the
   chair's left side without an obvious clip; the 56 fps recording is there
   for anyone who wants to look closer.
8. **One room, one actor.** Three seat markers in Doc's house are measured;
   other rooms, couches with several slots, and stools are not. The sit-lab
   scenario (`./play.sh --sit-lab`, bare floor) does not yet load the tracer.
9. **An actor placed on a seat is sat down regardless of its package's
   intent** beyond `Sandbox_NoSitting`. Vanilla's intro has Doc seated by the
   chair, so this matches the one case measured; a placed actor whose
   package wanted it standing would now sit.

## Review

Second pass, after the actor-side fixes; the first pass's verdict was wrong
and is withdrawn. This one covers the seven navmesh commits and the
uncommitted actor-side change together.

**Correctness — navmesh side, unchanged from the first pass and re-read.**
Cache-key serialization is write-only (no `deserialize` for `RecastMesh`);
the per-cell index points into a node-based map; exclusivity is per tile and
set only when a triangle survives; interior surfaces are keyed by cell
position and removed under the same key.

**Correctness — actor side.**

- *`setNoclip` and `Actors::update`.* The flag is cleared in
  `AiUseFurniture::cleanUp`, which every exit the package itself takes goes
  through (normal end, give-up, `AiSequence` replacing the front package),
  and `cleanUp` is idempotent. External collision stays on, so other actors
  and the player keep colliding with the body. Two cases the previous pass
  got wrong (third pass, below): the package's own death/knock-down check
  at the top of `execute` is unreachable for a dead actor, because
  `Actors::update` only runs `AiSequence::execute` for conscious actors —
  an actor killed while seated or mid walk-through keeps the flag, and its
  corpse keeps internal collision off (no gravity, stays where it died; it
  does not fall through anything). And an actor *unloaded* mid-sit keeps
  both its `CreatureStats` and the stacked package — the cell store keeps
  them — so on re-entering the cell the package resumes at its stage and
  finishes normally. Only a game load discards both, and neither is saved.
- *Sweep geometry.* The sphere radius is the larger horizontal half-extent of
  the actor's physics shape (23 for Doc, whose shape is a 46×35 box), so the
  sweep is conservative for a box actor; its underside is 4 units above the
  feet. The reported hits were all on the chair itself at the expected
  contact point. A sloped floor would stop the leg early; that ends a solid
  leg that the noclip leg then finishes, so the failure mode is a longer
  noclip walk, not a stuck actor.
- *Noclip movement and pitch.* The solver steers noclip movement by the
  actor's pitch; `disableCollision` uprights the actor first. Measured
  pitch 0 on every walk-through after the change, −4° before it.
- *Stalls.* The noclip legs detect stall the same way the solid leg does;
  a stall snaps the remaining distance (at most the leg's length) and
  finishes. After turn-before-walk the final run had no stalls in 19 legs.
- *Start seated.* Runs once per actor per `AiWander` package instance on the
  first sandbox tick, claims the seat, and goes through the same `Seated`
  stage as a walked-up sit, so the re-arm, rest and stand-up logic is shared.
  The navmesh is not queried at spawn; the ground spot is found at stand-up.
- *`sMaxStepLength` guard.* A teleport during an approach once produced a
  755-unit glide across the room (seen in the baseline run, caused by the
  test rig); the package now gives the seat up beyond 192 units.

**Template/instance safety.** Not applicable; nothing here touches a cached
template, shared drawable or stateset.

**Morrowind regression.** `findSeatUnderActor` and `usePlacedSeat` are gated
on `mFonvSandbox` and an ESM4 cell; `setNoclip` defaults to false and is only
set by `AiUseFurniture`, which only FNV sandbox packages stack. The
`Actors::update` change reduces to the old expression when the flag is
false.

**Performance.** The sweep is one `castSphere` per frame during a walked leg
that lasts 0.1–0.5 s; `findSeatUnderActor` is one furniture scan per actor
per package start. Nothing new on the steady-state frame.

**Test coverage.** 36 navmesh tests, all green. The actor-side change has no
unit tests: every piece of it (physics sweep, noclip movement, AI stage
machine) depends on the live world, and the existing furniture code has
none either. It is covered by the per-frame trace above, which is
reproducible from the checked-in scenario and logs, and that is the honest
statement of where this stands.

**Verification method.** Per-frame position trace (50–60 Hz), nine
approaches and ten stand-ups of the one chair that showed the bug, every
stage transition logged with its reason, filmstrip at the achieved 1.5
frames/s with every frame tiled and looked at. The earlier pass's
five-second sampling and single still are the reason this section exists.

**Verdict: ready for the user's review, not yet for merge.** The navmesh
scope is complete and the actor-side defects that the first pass missed are
fixed and measured on three seats in the room that showed them. Merge waits
on the user reading this and the two rules of the workflow: report approved,
then commit, then merge with the roadmap update.

### Third pass (2026-08-23, pre-commit review)

Re-read the whole uncommitted diff (`aiusefurniture`, `aiwander`,
`furnitureseats`, `creaturestats`, `actors`, `localscripts`) against the
claims above, with the user's approval of the measured work as given.

- **Correctness.** Every stage transition releases or keeps the seat
  consistently; `finish` is the single stand-up exit; `sMaxStepLength` and
  `sMaxDisplacedWhileSeated` bound the two glides that can still happen.
  `findSeatUnderActor` is gated on an ESM4 cell and the sandbox flag, runs
  once per `AiWander` instance, and cannot claim a seat another actor holds.
  Seat claims are keyed by RefNum and cleared in `MechanicsManager::clear`,
  so a load cannot leave a dangling occupant. One wrong claim in the second
  pass is corrected above: the death path does not clean up. Practical
  effect is a corpse without gravity at the seat, which is where it would
  lie anyway; the stale flag is harmless because `getNoclip` has exactly one
  reader. Left as a known delta rather than patched blind — the death
  transition has not been filmed.
- **Morrowind.** `Actors::update` reduces to the previous expression while
  the flag is false, which it is for every actor outside an FNV sandbox sit.
  `openmw-tests` (495) and `components-tests` (1,548; 7 pre-existing
  Euler-angle failures on this machine, identical on a clean tree) pass.
- **Performance.** Steady-state frame: one bool read per living NPC in
  `Actors::update`. During a walked leg (0.1–0.5 s per approach): one
  `castSphere` per frame. Per package start: one furniture scan of the cell
  (`collectFreeSeats`) — this already happened for the seat search;
  `findSeatUnderActor` adds a second scan on the first sandbox tick only.
  Nothing allocates per frame; the `Pos` stream helper and Verbose logs are
  only evaluated when the stage changes or a leg ends.
- **Code quality.** `clang-format` clean on all changed files. The stage
  machine is now readable from its enum comments alone; the `const char*`
  leg-end reasons make the log self-describing, which is what the trace
  tooling reads. Nothing touches a cached template, shared drawable or
  stateset.
- **Goal.** The roadmap item is "FNV's hand-authored navmesh instead of one
  generated from collision, so furniture is no longer walkable". The mesh
  side delivers that in every cell that ships a `NAVM`. The actor side now
  matches it where it was measured: nine approaches and ten stand-ups with
  zero off-floor time, filmed and traced per frame. Unmeasured, and stated
  as such above: other rooms, multi-slot couches, stools, and the death
  transition.
- **Also in this pass:** a black rectangle under the exam-room gurney,
  reported by the user, turned out to be a pre-existing loader gap (FO3
  no-lighting shapes relying on the vertex-alpha shader flag without an
  `NiAlphaProperty`), fixed and reported separately in
  [reports/fo3-shader-alpha](../fo3-shader-alpha/fo3-shader-alpha.md).

**Verdict: ready to commit.** Suggested as two commits: the actor-side
work with this report and the roadmap entry, and the shader-alpha fix with
its own report.

### Pre-merge check (2026-08-23)

The branch was rebuilt from its committed state and both suites re-run
before the merge to `master`: `components-tests` 1,548 pass (the same 7
`MiscToEulerAnglesZYXQuatTest` failures this machine has on a clean tree),
`openmw-tests` 495 pass, `openmw` links. The eleven commits carry the code,
the two reports, the `ROADMAP.md` entry and the `CHANGELOG.md` lines
together, which is what the merge rule asks for.

**Verdict: merged.**
