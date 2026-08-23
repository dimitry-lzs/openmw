# OpenFallout — development conventions

This is a fork of OpenMW (github.com/dimitry-lzs/openmw, upstream
github.com/OpenMW/openmw) whose goal is a fully playable Fallout: New Vegas.
Progress tracker and roadmap: `docs/openfallout/ROADMAP.md`.

## Branch and remote policy

- Feature work happens on feature branches (currently `feature/fnv-navmesh`).
- **Never push or touch any remote without an explicit user instruction for
  that specific push.** `origin` is the user's fork; `upstream` is OpenMW —
  never push to upstream.
- Merges to `main`/`master` happen only after the joint review below, and
  always include the feature's report and a `ROADMAP.md` update in the same
  merge, so main carries a complete map of what was added and how.

## Per-feature workflow

1. Design spec → user approval → implementation plan (workspace `docs/specs/`
   and `docs/plans/`, outside the repo).
2. TDD implementation: `components-tests` suites stay green at every step;
   new parsers/logic get unit tests including edge cases (truncation, corrupt
   headers, empty/degenerate inputs).
3. In-engine verification with screenshots.
4. **End-of-task report, BEFORE committing**, at
   `docs/openfallout/reports/<feature_name>/<feature_name>.md` with the
   screenshots copied into that directory and embedded via relative links.
   Format — short bullet sections:
   - what was missing (the gap this feature closes)
   - how we implemented it (files/approach)
   - how we tested it (unit tests + in-engine verification)
   - measured performance (creation-time vs per-frame cost, before/after
     numbers when anything was optimised)
   - screenshots, with before/after and vanilla-reference comparison where
     available
   - known remaining deltas / follow-ups
5. The user reads the report and either requests adjustments or approves.
   Only then commit.
6. **Review before merge**: Claude performs a full review pass (correctness,
   template/instance safety, measured performance, code quality, test
   coverage) and records the outcome in the report. Merge to main only when
   the user and the review both agree the feature is ready — then update
   `ROADMAP.md` percentages in the same merge.

## Setting up a test or demo scene

Read this before building any scenario, rig or repro. It exists because
choosing a room by eye once cost most of a session.

1. **Isolate the mechanic, not the location.** A scene that also contains
   the furniture, actors or geometry the mechanic interacts with cannot tell
   a bug in the mechanic from a quirk of the room. Move the one object and
   the one actor onto empty floor.
2. **Measure the room before trusting it.** Clear floor comes from the
   game's own NAVM polygons (workspace `tools/navroom.py` — it also prints
   an ASCII map). Never infer floor from object bounds: a large rubble prop's
   bounding box reads as a paved floor and invents open space over a hole.
3. **Prove the room is walkable before dressing it.** A cell having a
   navmesh does not mean an actor can move in it: `HDCombatTest` builds one
   and its actors still stand still. Drop the actor in first, watch him
   wander for a minute, and take the rig coordinates from where he actually
   went — never from where the mesh says he could go. (An earlier version of
   this note claimed `GreenRoom` and `HDCombatTest` had no navmesh at all.
   Both build one; that claim was wrong and cost a session. See
   `docs/openfallout/reports/fnv-navmesh/fnv-navmesh.md`.) Where a cell has
   no navmesh at all, the engine now logs which stage dropped each tile.
4. **Place props at their own origin, not at floor level.** Object origins
   are offset from the base (`Chair01F`'s OBND starts at z = -26); copy the
   offset from an existing vanilla ref of the same record.
5. **Make failure say why.** Before iterating on a scene that does nothing,
   add the log line that names the reason. Every silent retry loop is a
   wasted run.
6. **Keep the rig disposable and additive.** A data directory passed only by
   its own `play.sh` scenario (`--data`/`--content`), never in
   `openmw.cfg`; relocate existing references rather than authoring records
   or assets, so deleting the directory removes the whole thing.
7. **Screenshots**: workspace `tools/shot.sh <name>`. It captures the screen rectangle
   the window occupies, so look at every shot before keeping it and never
   capture while the machine is in use — the Dock, a notification or another
   desktop will land in the file.

## Code conventions

- Follow upstream OpenMW style (clang-format config in repo, `m`-prefixed
  members, components/apps layering); features get a `CHANGELOG.md` line.
- Never mutate cached templates (SceneManager templates, shared drawables,
  shared arrays/statesets) — always operate on per-instance copies.
- Root-cause with evidence (binary dumps of game assets, ESM record scans)
  before fixing; no speculative fixes.
