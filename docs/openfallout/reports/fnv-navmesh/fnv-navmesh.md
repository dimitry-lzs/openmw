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

*Doc Mitchell's house* — `./play.sh --mitchell-navcheck`, ~3 minutes:

| Measure | Result |
|---|---|
| Position samples | 34 |
| Samples at floor level (z = 7361) | **31** |
| Samples above floor | 1, at +54, two seconds after a stand-up animation, back down by the next sample |
| Completed sit cycles | **3** |
| `found no path to seat` / `gave up reaching` | **0** |

The beds and gurneys in that cell stand 37–125 units off the floor. No sample
sits at any of those heights. The furniture milestone's `sClimbTolerance`
safeguard — which aborts an approach leg when the actor steps up onto
furniture — never fired.

*`GreenRoom`* — `./play.sh --green-room`. Doc walks continuously, covering
~1500 units of floor, holding z = 7041 throughout. **The roadmap's blackout
does not reproduce here.**

*`HDCombatTest`* — `./play.sh --hd-combat`. Doc does **not** move, in 80
seconds. See follow-ups: this is a genuine defect, but it is not this one.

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
7. The roadmap's navmesh entry needs rewriting: two of its three claims are now
   either fixed or were inaccurate as stated.

## Review

Full pass over the seven commits before merge.

**Correctness — checked, no defects found.**

- *Cache key serialization.* The exclusivity flag is written as a
  `static_cast<std::uint8_t>` temporary. That would be a bug if a `RecastMesh`
  were ever read back, since a temporary cannot be a read target. Verified it
  cannot be: `deserialize` is declared only for `PreparedNavMeshData`, and
  `RecastMesh` is serialized in exactly three places, all of them building the
  `NavMeshDb` lookup key. Write-only, so the cast is safe.
- *Per-cell index lifetime.* `Store<ESM4::NavMesh>` holds raw
  `ESM4::NavMesh*` into `mStatic`, which is a `std::unordered_map` — node-based,
  so those pointers stay valid across later insertion. The index does assume no
  `NAVM` record arrives after `setUp()`, which is the same contract the sibling
  reference stores' `preprocessReferences` already relies on.
- *Exclusivity is per tile, not per cell.* It is set only when a triangle
  actually survives the tile-bounds filter, so a tile that a cell's authored
  mesh does not reach keeps its collision walkable rather than being emptied.
  That is the behaviour the fallback depends on, and it is correct by
  construction rather than by a check.
- *Interior/exterior keying.* Surfaces are keyed by cell position and removed
  under the same key on unload; interiors load one at a time, so the
  "already present" early-return cannot mask a second surface.

**Template/instance safety.** Not applicable — this milestone touches the
navmesh pipeline and the ESM4 store only. No SceneManager template, shared
drawable, stateset or shared array is read, let alone mutated.

**Morrowind regression.** The authored path is inert without ESM4 data: a
collision-only tile can never be exclusive, both skipped filters are gated on
an authored surface being present, and `collision_only_tiles_are_never_exclusive`
pins it.

**Performance.** Measured, not asserted: ~20% cheaper per cell in the two cells
with real floor area, 18.0 MiB resident, nothing added to the frame loop. The
one cost this branch introduces — empty tile jobs from a whole-cell AABB range —
was measured at 20 ms one-off rather than left as a suspicion.

**Test coverage.** 36 tests. The rasterization ones are differentials, so they
fail if the rule is removed rather than only if the code crashes. Two of my own
test bugs were caught and fixed during the work, both of which had been making
tests pass for the wrong reason.

**Verdict: ready to merge.** The milestone's scope is complete and the furniture
fix is verified in-engine. Three items ship knowingly open, and all three are
listed above: exteriors deliberately keep the union, ten interiors are
disconnected by erosion, and `HDCombatTest`'s actors remain frozen for a
pre-existing reason this branch neither caused nor fixed. Of those, the erosion
disconnections are the one I would pick up next — they affect real gameplay
spaces.
