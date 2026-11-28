# OpenFallout — development conventions

This is a fork of OpenMW (github.com/dimitry-lzs/openmw, upstream
github.com/OpenMW/openmw) whose goal is a fully playable Fallout: New Vegas.
Progress tracker and roadmap: `docs/openfallout/ROADMAP.md`.

## Branch and remote policy

- Feature work happens on feature branches, one per roadmap item; the
  branch is cut from `master` after the design spec is approved. Last
  merged: `feature/fnv-navmesh` (2026-08-23).
- **Never push or touch any remote without an explicit user instruction for
  that specific push.** `origin` is the user's fork; `upstream` is OpenMW —
  never push to upstream.
- Merges to `main`/`master` happen only after the joint review below, and
  always include the feature's report and a `ROADMAP.md` update in the same
  merge, so main carries a complete map of what was added and how.

## The original game's behaviour: look it up, never guess

The user's standing order (2026-11-24, restated 2026-11-28): do not guess
how anything works in the original game. Learn it from the decompilation
project and re-implement it faithfully.

- **The reference** is `fnv_decomp`
  (`/Volumes/Storage/Developer/fnv_decomp`, branch `macos-apple-silicon`).
  It decompiles FalloutNV.exe 1.4.0.525 function by function, with the
  original class and function names.
- **Read it before designing or changing any game behaviour**: formulas,
  constants, order of operations, state machines, what a record field means,
  edge cases. Find the functions that do it there and follow them. A design
  that says "probably" about the original has not been looked up yet.
- **Reproduce the behaviour, not the code.** Write our own code in OpenMW's
  style. Never paste, transliterate or mechanically port its code,
  identifiers, comments or structure. In the user's words: "as when bsd was
  rewritten from unix - behaves the same way, different code".
- **Where we diverge, fix it.** Where the original has an evident bug, do
  not inherit it: diverge on purpose and say so in the report.
- **Say where each fact came from.** Every report lists the facts taken from
  the reference (function, file). Where a rule could not be found there, say
  "not traced" and name what was followed instead (a census of the game
  data, documented behaviour). A guess presented as fact is the failure this
  rule exists to prevent.
- **Check its names.** The decompilation sometimes attaches a class name to
  the wrong function: trust the logic and check the names. A constant it
  names only by address is read from the executable
  (`/Volumes/Storage/Developer/fnv_local/FalloutNV.exe`; read it, never run
  it).
- **Nothing derived from it goes upstream.** OpenMW does not accept such
  work. The local tag `conspicuous` marks where reference-informed commits
  begin.

## Keep features modular; never break what already works

- **Own files.** A feature lives in its own files and directories
  (`components/fallout<area>/`, `apps/openmw/mw*/fallout<area>*`). Its
  state sits in one runtime object with a clear reset, so it can be
  serialised later.
- **Narrow hooks into existing features.** Touch them only through named
  hooks: a registration line, a call into the new runtime, a table entry.
  Never rewrite another feature's logic in passing. Shared files (CMake
  lists, opcode tables, extension registration, stores, the condition table)
  get small, additive hunks.
- **Changing existing behaviour is a decision.** Change what an earlier
  feature does only when the reference shows it is wrong, and record the
  evidence in the report.
- **Prove nothing broke.** Before a feature is handed back, the unit suites
  pass with only the known baseline failures. The headless runs that
  verified the earlier features it touches (named in their reports) give
  the same result, or the report explains each difference with frames or
  log lines.
- **Morrowind stays untouched.** Fallout behaviour sits behind the ESM4 and
  Fallout paths (`Compiler::Dialect`, the ESM4 classes, `Fallout*`
  runtimes), so Morrowind content and its tests are unaffected.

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
7. **Screenshots**: headless, written by the game itself. Workspace
   `./play.sh --<scenario> --headless --test-script=scenarios/tests/<name>.txt`
   runs the scenario with no window on the screen and carries out the
   script: `shot <frame> <file>`, `film <first> <last> <every> <dir>`,
   `key`, `mouse`, `type`, `console`, `quit <frame>`, and `step <seconds>`
   to fix the game time of a frame (see `components/testharness/script.hpp`).
   Do not bring the game's window to the front to verify something: it takes
   the user's keystrokes, and once recorded the journal in place of the
   scene. `tools/shot.sh` is for when the user asks to watch a run live.
   Still look at every shot before keeping it.

## Verifying anything that moves

These rules exist because a milestone was reported as verified, and merged,
while an NPC was visibly standing in mid-air above a chair. Position was
sampled every five seconds, the two samples that did catch it were dismissed as
"the stand-up animation", and a single still frame was taken at a moment when
nothing was wrong. Every one of those was avoidable.

1. **Telemetry is a search tool, never the verdict.** A number that says the
   actor was 40 units off the floor is a reason to go and look at that moment,
   not something to interpret. No behavioural claim ships without frames.
2. **Sample faster than the event: step through frames 100 ms apart.**
   Anything that moves gets a headless film (`film` in a test script, with
   `step 0.0166667` a shot every sixth frame is 100 ms of game time, and
   every frame can be kept round a transition), and the frames around every
   transition get opened one after another, checking position and animation progress frame
   to frame -- that is how Doc Mitchell was caught flying up before he sat.
   `tools/contactsheet.py` tiles them so the whole run gets looked at too. A
   5-second sample cannot see a 2-second bug, and a contact sheet alone
   cannot see a 300 ms pop. A film with a fixed step is of game time: the
   same frame number is the same game time on every run, so two builds or
   two settings can be compared frame for frame where game time alone drives
   what is filmed. What waits for a thread (navmesh tiles, cell preloading)
   still lands on different frames from run to run, and such a film cannot
   show a stutter.
   For that, film without `step` (real time) and report the achieved rate
   from the log. (`tools/filmstrip.sh` records the window, ~10 frames/s; it
   needs the window in front and is the old way.)
2a. **Measure the path; do not infer it.** The `navlab` rig attaches a
   per-frame tracer to the actor under test (position, heading, on-ground,
   AI package, animation group) and dumps every object footprint in the room
   once. `tools/navtrace.py <log> --frames <filmstrip> --out <dir>` turns
   that into a path map over the real furniture, a timeline, and a list of
   off-floor episodes and speed bursts each matched to the nearest frame.
   A claim about where an actor went is made from that, not from a
   screenshot that happened to catch him somewhere. The engine's own
   `AiUseFurniture` stage lines (Verbose) say which spot each stage chose
   and why a walked leg ended; read them against the trace.
3. **Cover the transitions, not the steady state.** The failures live in
   approach, enter, exit and spawn — not in the middle of a stable loop. Time
   the capture around those, and confirm from the log that the capture window
   actually contains one.
4. **Never explain a deviation away.** "Probably the animation" is not a
   finding. Either open the frame at that timestamp, or report it as
   unexplained. Explaining beats looking in the short run and is wrong in the
   long run.
5. **Say what the instrument could not have seen.** A report states the sample
   rate and the observation window, so the reader can judge the gaps rather
   than inheriting them. Absence of evidence at 0.2 Hz is not evidence.
6. **The navmesh can be right while the actor is wrong.** `togglenavmesh` in
   the console draws the mesh (the setting alone does not build the geometry).
   A carved-out navmesh proves the mesh; it says nothing about where physics
   and the AI actually put the body.
7. **Check that a switch is actually in effect before reasoning from it.**
   The furniture package ran for a whole milestone "with collision off"
   while `Actors::update` switched collision back on every frame; a comment
   blamed collision for behaviour that was simply collision being on. The
   tracer's on-ground flag (which the engine only reports with collision
   enabled) would have said so in one line. When behaviour contradicts a
   flag, trace the flag, not the behaviour.
8. **Repeat the transition.** One approach or one stand-up is an anecdote.
   `./play.sh --mitchell-rechair` puts the actor back on the floor near the
   chair whenever he wanders off, so a five-minute run holds four or five
   of each; a fix is argued from all of them.

## Code conventions

- Follow upstream OpenMW style (clang-format config in repo, `m`-prefixed
  members, components/apps layering); features get a `CHANGELOG.md` line.
- Never mutate cached templates (SceneManager templates, shared drawables,
  shared arrays/statesets) — always operate on per-instance copies.
- Root-cause with evidence (binary dumps of game assets, ESM record scans)
  before fixing; no speculative fixes.
