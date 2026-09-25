# FNV scripting — Obscript compiles and runs

Roadmap target: **Simulation → Scripting**, previously 0% — "Obsidian's script
bytecode/functions (the engine behind every scripted door, trigger, and quest
beat)". Spec and plans: workspace `docs/specs/2026-08-23-fnv-scripting-design.md`,
`docs/plans/2026-08-23-fnv-scripting-plan.md` (milestone A) and
`docs/plans/2026-08-24-fnv-scripting-b-plan.md` (milestone B).

The claim this report makes: **the player walks out of the Prospector Saloon,
crosses the vanilla trigger volume outside its door, and Obsidian's own
`GSSaloonExitTriggerScript` runs and brings Trudy and Joe Cobb into the
saloon** — an actor pair the engine could not previously produce at all.

| | before | after |
| --- | --- | --- |
| ![saloon before](2026-08-24-fnv-scripting-saloon-before.jpg) | The Prospector Saloon at the start of the run. Trudy's spot behind the counter and Joe Cobb's in front of it are empty: both `ACHR`s carry the Initially Disabled flag, and until this milestone nothing in the engine could clear it. | |
| ![saloon after](2026-08-24-fnv-scripting-saloon-after.jpg) | | The same camera, eleven seconds after the player crossed the trigger volume outside the saloon's front door. Joe Cobb (dark jacket) and Trudy (green top) are in the room. Nothing in the rig enabled them — `TrudyRef.Enable` and `GSJoeCobbRef.Enable` did, out of the game's own script. |

## What was missing

OpenMW runs Morrowind scripts. Fallout: New Vegas scripts were not loaded, not
compiled and not run, so every scripted beat in the game was inert:

- `SCPT` records were read by `ESM4::Script::load` but the compiled data was
  skipped and the record was **not registered in the ESM store at all**, so
  nothing could look a script up.
- `REFR` skipped `SCHR`/`SCTX`/`SCDA` (per-reference scripts) and `XPRM` (the
  primitive box that gives a trigger volume its shape).
- Nothing dispatched FNV block types (`GameMode`, `OnActivate`,
  `OnTriggerEnter`, …), and `QUST` and `GLOB` had no store.

The roadmap's AI entry recorded the visible consequence: "the planned saloon
patrons-on-stools scene needs the initially-disabled ACHRs that vanilla
enables by quest script". That was right, and for the reason it gave — see
*Corrections* below, where a control build disproved a different claim this
work started out believing.

## How it was implemented

Split in two, because "scripts compile" is provable offline against 2,576 real
inputs and "scripts run" needs the engine and frames.

### Milestone A — the front end (`8e331cd0f7`, `4810eb9fc4`, `1066bcef92`)

**Compile the source text, not the bytecode.** Both `SCTX` and `SCDA` are
present in every vanilla and DLC `SCPT` record. Source wins because the
function *names* are needed regardless — the engine has to bind `Enable` to
something — and only the source carries them; decoding `SCDA` would still need
an external opcode→name table for ~500 functions that is not derivable from
the data files. The bytecode stays loaded and unparsed as the cross-check a
future decompile-and-compare pass would use.

**A dialect of OpenMW's compiler, not a fork of it.** Obscript is a descendant
of the Morrowind script language, so `components/compiler` gained
`Compiler::Dialect` on `Context` and every FNV behaviour sits behind it:

- `components/esm4/script.{hpp,cpp}` — one shared parser for the script
  subrecords, replacing three copies (`SCPT`, `QUST`, `INFO`) that each had
  their own bugs. What the files actually say, none of which the old parser
  had right: the `SLSD` type is a flag **byte** (the bytes after it are
  uninitialised GECK memory in 4,046 of 7,837 declarations), `SCRO` repeats up
  to 153 times in one record, and ten base-game scripts declare a local twice.
- `apps/openmw/mwworld/store.hpp` — `Store<ESM4::Script>` with an editor-id
  index built at load time, because script source names other scripts by name
  and the FormId key cannot answer that.
- `components/compiler/falloutfileparser.{hpp,cpp}` — a script is a `scn`
  header, a set of declarations and **several `begin … end` blocks**, each
  compiled to its own `Interpreter::Program` by its own `ScriptParser`
  (one parser per block: `ScriptParser::reset` clears the shared `Locals`).
- `components/compiler/falloutextensions.cpp` — the FNV function table.
- `components/compiler/{scanner,lineparser,exprparser,generator,extensions}` —
  the dialect differences, each guarded by `getDialect()`.
- `components/interpreter/{mathopcodes,miscopcodes}.hpp` — `&&`, `||`, `%`,
  and the two "missing function" opcodes.

Three things the spec had not foreseen, all found by compiling the real corpus:

1. **`&&` and `||` do not exist in Morrowind's language at all**, and 39% of
   FNV scripts use them. Scanner, precedence, generation and two interpreter
   opcodes that evaluate both sides — which is what the game's own compiled
   scripts do.
2. **A reference named where a value belongs** (`set rBox to SomeREF`,
   `if rUser == Player`). A name is read as a possible call target and only the
   *next* token settles it, so a pending target now materialises as a value.
3. **`ref` locals have to be call targets** (`rTarget.Enable`, 367 scripts).
   That target cannot be a string literal, so milestone B unified the two: the
   target of every Fallout explicit call reaches its opcode as a FormId on the
   stack, whether the source wrote a name or held it in a `ref` local
   (`Generator::falloutExplicit`). One shape, nothing for an opcode to guess.

**Unimplemented calls compile to a logged no-op.** The tail is long — 1,785
distinct function-ish identifiers, 829 used by exactly one script. Implementing
the top 30 leaves only 21.6% of scripts using nothing else; the top 100 reach
40.6%. A design that refuses to run a script until every call in it is
implemented runs almost nothing, so tolerating them is a requirement, not a
convenience — and the census of what is missing becomes this area's honest
completeness number.

### Milestone B — the back end

**Data.** `ESM4::Reference` now carries its own `ScriptDefinition` and an
optional `Primitive` (`components/esm4/loadrefr.cpp`, delegating the script
subrecords to milestone A's shared parser). `XPRM` is 32 bytes: three
half-extents, an RGB colour, an unknown float and a `uint32` type.

**Stores.** `Store<ESM4::Quest>` and `Store<ESM4::GlobalVariable>` joined the
tuple, and `ESMStore` builds two indexes at `setUp`: editor id → record, and
record → the `SCPT` it runs (a base record's `SCRI` link or a quest's script).
The first is what makes a script compilable at all — a bare name in FNV source
is either an editor id or a call, and nothing else can tell them apart.

**The runtime is deliberately separate from Morrowind's.**
`apps/openmw/mwscript/falloutscripts.{hpp,cpp}` plus
`falloutinterpretercontext` and `falloutextensions` are a parallel subsystem,
not a widening of `ScriptManager`/`LocalScripts`/`RefData::getLocals`. A
Morrowind script is one body run every frame against ESM3 locals; an FNV
script is several named blocks over an `SLSD` table, each run on a different
occasion. Sharing the pipeline would have meant a dialect flag inside every
step of it.

- **Instances**: one per scripted reference in a loaded cell, plus one per
  `QUST` with a script, each holding that script's locals. A `ref` local is a
  long holding a FormId in the 32-bit form the game's own scripts pass about.
- **Members by name, not by index**: `getMemberType` reads the other script's
  type out of its `SLSD` table rather than compiling it (script A is asked
  about while A may itself be mid-compile), and the runtime looks the value up
  by name. That is what makes `VFreeformGoodsprings.bAllowEnableTrudy` work.
- **Dispatch**, from one `FalloutScripts::update(dt)` next to
  `Engine::executeLocalScripts`: `OnLoad` when an instance appears, `GameMode`
  every frame, `OnTriggerEnter`/`OnTriggerLeave` from the primitives tested
  against the player's body (not a point at its feet — the saloon's own
  trigger starts 2 units above the floor), and `OnActivate` from
  `MWWorld::Player::activate` or a script's own `Activate` call. A disabled
  reference runs nothing, and no block re-enters itself.
- **Function set v1**: `Enable`, `Disable`, `GetDisabled`, `MarkForDelete`,
  `Unlock`, `Lock`, `Activate`, `MoveTo`, `GetDead`, `GetSelf`,
  `GetIsReference`, `GetActionRef`, `IsActionRef`, `GetDistance`, `GetInCell`,
  `GetSecondsPassed`, `GetRandomPercent`, `GetLinkedRef`.
- **Console debug commands** (console-only, so they need `--script-console`):
  `fnvsetvar <record> <var> <value>`, `fnvgetvar`, `fnvscriptstats`, and
  `fnvactivate <record>`, which makes the call `Player::activate` makes
  without having to aim the camera. A record is an editor id or, for the many
  references the game never named, a FormId in quotes as the engine logs it
  (`"0x21210d1"`).

## What the game files actually say

Every number below is reproducible from `tools/scptcensus.py` or from the
corpus tests, which read the shipped `.esm` files directly.

| Fact | Number |
| --- | --- |
| `SCPT` records | 2,576 |
| …carrying source text (`SCTX`) | 2,576 (100%) |
| Source / compiled bytes | 2,894 KiB / 828 KiB |
| Script locals (`SLSD`) / ref vars (`SCRV`) | 7,826 / 1,483 |
| Editor ids the engine indexes | 41,980, of which 3,143 are scripted |
| `XPRM` primitives | 5,677: **2,436 box, 130 sphere, 3,111 of type 3** |
| Initially-disabled references | 3,528 (1,449 `ACHR`, 1,567 `REFR`, 512 `ACRE`) |

**`XPRM` bounds are half-extents.** Every reference that carries `XPRM` also
carries `XMBO` — documented as *bound half extents* — and on every one
inspected the three floats are bit-identical. The saloon's own exit trigger
settles it independently: read as half-extents its box starts 2 units above
the doorway floor and reaches 122 units up, which is a person-height trigger
on the ground; read as full extents it would float 32 units up and be 60 tall.

**Embedded reference scripts are patrol-point result scripts, not object
scripts.** 1,343 references carry an `SCHR`, and *every one of them* is a
patrol point (`XPRD`/`XPPA`). 1,237 declare a script of zero bytes — patrol
points with no result script. The 106 that carry source carry *fragments*
(`moveto REPHQ2ndTeleport1`, `MrJanitorREF.additem caps001 26`) with no `scn`
header and no `begin`/`end` block. They are parsed and stored; running them
belongs to the package milestone, not this one. The spec assumed these were
ordinary object scripts; they are not.

## How it was tested

### Unit tests

| Suite | Cases | What they pin |
| --- | --- | --- |
| `components_tests/esm4/testloadscpt.cpp` | 15 | `SCPT` layout, truncated `SCHR`, orphan `SCVR`, empty `SCTX`, duplicate declarations |
| `components_tests/esm4/testloadrefr.cpp` | 9 | embedded script on a `REFR`, `XPRM` of each type, truncated `XPRM`, subrecords after a script |
| `components_tests/esm4/testprimitive.cpp` | 6 | half-extents, each face, rotation, sphere, unknown type contains nothing |
| `components_tests/esm4/testscriptcorpus.cpp` | 5 | the real file's counts: 2,576 scripts, 7,826 locals, 1,483 ref vars, 5,677 primitives, 106 embedded fragments |
| `components_tests/compiler/testfalloutcorpus.cpp` | 2 | compiles every script the game and its add-ons ship |
| `openmw_tests/mwworld/testscriptstore.cpp` | 7 | store by FormId and by editor id, case, load order |
| `openmw_tests/mwscript/testfalloutscripts.cpp` | 25 | 22 dialect cases that compile **and run**, 3 that assert Morrowind is unchanged |
| `openmw_tests/mwscript/testfalloutruntime.cpp` | 7 | instance locals: sizing, defaults, read-back, FormId in a `ref` local, unknown name, case, unconfigured |

`components-tests`: **1,585 pass**, 1 skipped, and this machine's 7
pre-existing `MiscToEulerAnglesZYXQuatTest` failures (unrelated, present on
`master`). `openmw-tests`: **534 pass**. Morrowind's own 42 script tests are
untouched and green.

### The corpus test is the instrument that drove the work

`testfalloutcorpus.cpp` compiles every script in whatever data files are
present and prints the failures grouped by first error. Its **first run read
25%**. The ranked error list drove six rounds of fixes; the current state:

| | |
| --- | --- |
| **FalloutNV.esm** | **2,568 of 2,576 compile (99.7%)**, 3,850 blocks, 9.1 s |
| Honest Hearts / Dead Money / Old World Blues / Lonesome Road / GRA | **1,116 of 1,134 (98.4%)**, 1,799 blocks, 11.0 s |
| Compiled with every call implemented | 2,355 base game (91.4%) |
| Compiled with at least one call unimplemented | 213 base game |
| Distinct unimplemented calls | 313 |

The plan asked whether the tail would be syntax or missing functions. It was
**syntax**, and the corpus test found that out before milestone B was planned,
which is the cheap version of finding it out afterwards.

**The 8 base-game scripts that still do not read**, each understood, none
worked around:

- 5× a member whose name starts with a digit — `RepconHQFreeform.1stFloorAlarm`
  — where the scanner reads `.1` as a float literal
  (`KlaxonLightScriptRepcon`, `REPCONHQRobotScript`, `RepconHQFreeformScript`, …)
- 1× `HD00LabScript`: an unexpected numeric value at line 5
- 1× `VHDKimballSpeechSCRIPT`: an unexpected `.` at line 136
- 1× `Lucky38MrHouseTerminalCodeSCRIPT`: end of file at line 1 — the record's
  source is a single unterminated comment

18 add-on scripts fail the same way; Lonesome Road is the worst at 3.3%.

### In-engine verification

`./play.sh --saloon-trigger` and `./play.sh --saloon-trigger-locked`. A
disposable Lua rig (`triglab/`, loaded only by those two scenarios) stages
three vantage points, walks the player with real locomotion — not a teleport —
and writes down what it sees every frame. Filmed with `tools/filmstrip.sh` at
**250 ms** for 52 s and tiled with `tools/contactsheet.py`.

The run, from the engine's own log and the rig's:

```
 0.00s  Trudy false, JoeCobb false (Trudy at -337,-171; JoeCobb at -341,-258)
 0.51s  stage saloon-before
20.06s  stage porch
21.67s  rig boundary -> true          (the rig's own arithmetic on the XPRM box)
21.69s  Fallout trigger 0x2172fc4: player entered at -67760, 3440.6, 8454.95
21.69s  Fallout script enabled 0x2104c6d      TrudyRef
21.69s  Fallout script enabled 0x2104c68      GSJoeCobbRef
21.69s  Fallout script enabled 0x210521e      GSJoeCobbTriggerRef
21.69s  CHANGE Trudy true, JoeCobb true
33.08s  stage saloon-after
33.24s  Fallout trigger 0x210521e: player entered
```

The last line is Joe Cobb's own bark trigger, which the exit script had just
enabled, firing on the player standing in it — the game's own next beat,
reached without anyone asking for it.

The rig computes "inside the box" from the record's own numbers, in Lua,
without asking the engine. It and the engine's containment test agree to
within one frame — which is the cross-check on the half-extent reading, and
would have been a visible disagreement if the reading were wrong.

Six seconds of frames either side, so neither state is one lucky frame:

**Before** — ![filmstrip before](2026-08-24-fnv-scripting-filmstrip-before.png)

**After** — ![filmstrip after](2026-08-24-fnv-scripting-filmstrip-after.png)

**The control.** `--saloon-trigger-locked` is the same run with the quest
variable the script guards on left at 0. The trigger still fires (`player
entered` … `player left` in the log), and nothing happens:

![guard holds](2026-08-24-fnv-scripting-guard-holds.jpg)

**What the rig stands in for, plainly.** `bAllowEnableTrudy` is set to 1 by
one console command in the scenario file. In the game it is set by Sunny
Smiles' dialogue or by her death — dialogue is out of scope for this
milestone, so the scenario stands in for it. Everything after that point is
the game's own script: the guard, the four calls, and the trigger disabling
and deleting itself.

**What the instrument could not see.** Frames are 250 ms apart, so the trigger
crossing is located to ±250 ms by film and to one frame by the log. The run is
52 s long and covers one crossing; the same scene was run seven times during
development and fired every time. Nothing here says anything about scripts
outside Goodsprings, about blocks other than `GameMode`/`OnLoad`/
`OnTriggerEnter`/`OnTriggerLeave`, or about save/load, which does not yet
carry script state.

### Re-verification after the review (2026-09-26)

The review below changed the runtime, so everything above was run again on
the final build rather than trusted. Frames are kept outside the repo in
`screenshots/filmstrip-2026-09-26-fnv-scripting-final-*`, each with the
engine log that goes with it.

**The saloon scene, unchanged.** `--saloon-trigger` crosses the volume at
21.65 s by the rig's arithmetic and the engine logs `player entered` 30 ms
later, followed by the same three enables. Joe Cobb's own trigger fires on the
player at 33 s, as before. `--saloon-trigger-locked` sees `player entered` and
`player left` and enables nothing.

| after the crossing | the control |
| --- | --- |
| ![after, final build](2026-09-26-fnv-scripting-saloon-after-review.jpg) | ![control, final build](2026-09-26-fnv-scripting-guard-holds-review.jpg) |
| Trudy (dress) and Joe Cobb (NCRCF vest) in the saloon, 27 s after the crossing. | The same view with the guard variable at 0: only the patron who was always there. |

An earlier filming of the same run on the day is not used: another window
covered the game's screen rectangle from 10 s to 33 s, and `screencapture`
records the screen, not the window. Its log agrees with the one above.

**The player as the action reference** (`./play.sh --grave-activate`). One of
the Goodsprings cemetery graves, `0x21210d1`, runs `GraveContScript`:

```
begin OnActivate
    if IsActionRef player
        if Opened
            Activate
        ...
```

The scenario activates it once as the player, sets `Opened` to 1 and
activates it again. With `Opened` set, the only way to reach `Activate` is
through `IsActionRef player`, and reaching it shows in the log because the
runtime refuses the re-entry:

```
fixed build     fnvactivate: 0x21210d1, 1 blocks run
                fnvsetvar: 0x21210d1.opened = 1.000000
                Fallout script FormId:0x211e666 re-entered onactivate; not run again
                fnvactivate: 0x21210d1, 1 blocks run

control build   Fallout script GraveContScript block onactivate failed and will not
                run again: RefId can't be a generated FormId
                fnvactivate: 0x21210d1, 0 blocks run
                fnvsetvar: 0x21210d1.opened = 1.000000
                fnvactivate: 0x21210d1, 0 blocks run
```

The control is the same build with only `IsActionRef`'s comparison put back
the way it was. It shows the old behaviour was worse than "always false".
The player has no FNV FormId of its own, only an engine-generated one, and
turning that into a script id throws. So the first `IsActionRef player`
the player triggered **killed that object's script for the rest of the
session**. The grave is in an exterior cell the player has never visited, so
the same run also covers the `findReference` fix described under *Review*.

## Measured performance

**Per-frame dispatch**, timed inside `FalloutScripts::update` and reported by
the engine itself (`fnvscriptstats`, or the log line every 15 s):

```
Fallout scripts: 36 compiled, 0 failed, 85 reference instances,
                 1 quest instances, 6839 blocks run,
                 46 us/frame over 947 frames
```

**46 µs/frame** for 85 reference instances plus a quest — 0.53 µs per instance
per frame, across 7.2 block runs per frame. Against a frame time of ~21 ms
measured in the same scene, that is **0.22%**.

Dispatch visits the instances in *loaded* cells, not every instance the
session has ever created. That distinction matters because reading one
script's variables from another creates an instance for a reference in a cell
nobody has walked into, so the second list would otherwise grow with
everything the session touched and be scanned every frame.

A build-to-build frame-rate comparison was attempted (a control build with the
dispatch call commented out) and is **not** reported as a delta: frame rate on
this machine swung between 10 and 55 fps across five-second windows in both
builds, which cannot resolve a 0.2% difference. The µs counter is the
measurement; the fps figures are context.

**Load-time cost**, from the engine log:

| | |
| --- | --- |
| Script store | 2,576 records, 2,894 KiB source + 828 KiB compiled |
| Editor-id index | 41,980 names; keys are `string_view`s into the records, not copies, so ~56 bytes an entry ≈ 2.4 MB |
| Script-link index | 3,143 entries |
| Time to build both indexes | 45–126 ms across runs, from the gap between the two log lines that bracket it |

Compilation is lazy: only the scripts a loaded cell needs are compiled.
Goodsprings compiles **37 of 2,576**. Compiling the whole corpus costs 9.1 s,
which is why it is not done at load.

## Corrections

**A claim this work started out believing, and a control build disproved.**
The milestone-B plan asserted that `MWWorld::CellRefList::load` ignored an
ESM4 reference's own `Rec_Disabled` flag, so that "every initially-disabled
reference in the game is currently loaded enabled" and Trudy and Joe Cobb
stood in the saloon before any script ran. An `isEnabled` rewrite was written
on that basis.

It was wrong. `MWWorld::RefData`'s ESM4 constructor already reads the flag
(`mEnabled(!(ref.mFlags & ESM4::Rec_Disabled))`). A build with the rewrite
removed was made and run, and the pair were absent in it too. **The rewrite
was reverted** rather than kept as a tidier way of saying the same thing: it
touched shared code and bought nothing measurable.

The 20 minutes of rebuilding that cost is the reason the before/after above is
honest. Without it this report would have claimed a bug fix that was not one.

**A latent bug found on the way**, in milestone A's own work:
`Compiler::Extensions::registerFunction` asserted that an opcode was inside
its segment's range, which does nothing in a release build — and two Fallout
functions with optional arguments (`Activate`, `MoveTo`) had segment-5 opcodes
registered into segment 3, where the encoding would have truncated them onto
some other instruction. The assert is now a thrown `std::logic_error`, so a
release build says so instead of corrupting the program, and the two opcodes
moved to a segment-3 range.

**Two runtime bugs the scene found**, both fixed with the reason recorded in
the code:

- `Activate` written inside an `OnActivate` block means "now do the default
  thing" in the game, not "run this block again". Without a re-entry guard the
  first script in Goodsprings that uses the idiom recursed until the stack
  ended — which is exactly what it did, on the first launch.
- A **disabled** reference's blocks must not run. Without that check the
  trigger volume of a reference the game has not enabled yet fires when the
  player walks through where it would be; 1,567 objects in the base game start
  disabled.

## Known remaining deltas and follow-ups

Ranked by the census — the number is how many compiled call sites in
`FalloutNV.esm` name the function, so the list is the work order rather than
an opinion.

**Next function batches**

| Batch | Calls | Sites | What it unlocks |
| --- | --- | --- | --- |
| Quest state | `setstage` 742, `getstage` 337, `getstagedone` 206 | 1,285 | quest progression at all |
| Objectives | `setobjectivedisplayed` 772, `getobjectivedisplayed` 533, `getobjectivecompleted` 530, `setobjectivecompleted` 404 | 2,239 | the quest log |
| AI | `evp` 1,060, `addscriptpackage` 609, `resetai` 236, `startcombat` 452, `isincombat` 192 | 2,549 | scripted actor behaviour; `evp` alone is the single most-called function in the game |
| Inventory | `additem` 376, `getitemcount` 293, `removeitem` 204, `removealltypeditems` 181 | 1,054 | scripted rewards and gating |
| Speech/UI | `showmessage` 797, `sayto` 407, `playgroup` 515, `playsound` 166 | 1,885 | needs the FNV HUD and the dialogue system |
| Stats/factions | `getav` 274, `setav` 222, `removefromfaction` 218, `addtofaction` 184, `getreputation` 184 | 1,082 | needs SPECIAL and factions, which are 0% |

**Structural gaps**

- **Only 41,980 of the game's 70,871 editor ids are indexed**, because the
  engine indexes the record types it has a store for. A name the engine does
  not know is compiled as a call and becomes a logged no-op, so a script that
  names a `FACT`, `MESG`, `NOTE`, `PERK` or `RCPE` misbehaves quietly rather
  than failing loudly. The corpus test reaches 99.7% precisely because it
  reads *all* the ids from the file; the engine will do worse until the
  remaining record types are stored or their names indexed as they stream past.
- **`INFO` result scripts (23,247), `PACK` result scripts (4,150), `TERM`
  (292) and quest-stage result scripts (149)** are parsed but not run. They
  are fragments in a different compilation mode (no `scn`, no blocks) and need
  a statement-list entry point.
- **Save and load carry no script state.** Instance locals, quest variables
  and global values are rebuilt from the files on every launch.
- **Enable parents are still initial state.** Enabling a parent at run time
  does not propagate to its children; the pre-existing comment in
  `cellstore.cpp` says as much and this milestone did not change it.
- **`XLKR` is not parsed**, so `GetLinkedRef` (157 scripts) answers "no link"
  rather than guessing.
- **Most ESM4 objects cannot be activated at all.** `Player::activate` gates on
  `hasToolTip`, which `ESM4Base` answers false to, so `OnActivate` is reached
  only for the `ESM4Named` types and from a script's own `Activate` call.
  `Activate` itself does not yet perform the *default* action either — opening
  the door, taking the item — which is why a script that uses the
  `Activate`-inside-`OnActivate` idiom now logs and stops rather than acting.
- **`SCDA` is loaded and unparsed.** A decompile-and-compare pass over the
  2,576 records would validate the front end against Obsidian's own compiler;
  it is also the only route for the 8 scripts whose source does not read.
- **Primitive type 3** (3,111 of 5,677) is read and kept but not interpreted,
  and contains nothing.

## Review

Performed 2026-08-24 against the conventions in `CLAUDE.md`.

- **Correctness.** The dialect is behind `Context::getDialect()` at every
  branch point; three tests assert the Morrowind side of each shared-parser
  change and the 42 existing Morrowind script tests are untouched. The one
  genuinely risky shared-code change — moving two opcodes between segments —
  is now guarded by a throw rather than an assert, so it cannot recur silently.
- **No speculative changes.** The `isEnabled` rewrite was reverted when a
  control build showed it changed nothing; the diff to `cellstore.cpp` is now
  empty.
- **Template and instance safety.** Nothing here mutates a cached template.
  Script instances live in a `std::list` so a pointer into it survives the
  insertions a *running* block can cause (`Enable` on a reference in a cell
  nobody has visited), and `update` iterates a snapshot count so a block that
  creates instances cannot extend the frame's own work list.
- **Performance.** Measured, not estimated: 48 µs/frame, 0.56 µs per instance,
  0.23% of a frame. Compilation is lazy and cached per script record. The two
  load-time indexes cost 45–126 ms and ~2.4 MB, and the editor-id keys are views
  into records that never move rather than copies.
- **Test coverage.** 76 new cases across the two suites, of which 7 read the
  real game files and assert counts decoded from them. The gap: the dispatch
  and trigger paths themselves have no unit test — they need a world, a cell
  and a player — and are covered by the filmed scenario and its control
  instead. That is stated rather than papered over.
- **What this review changed.** Two things, both found by reading the dispatch
  loop rather than by a failure: `update` now walks the instances in loaded
  cells instead of every instance ever created (the difference is invisible in
  Goodsprings and would not have been after an hour of play), and
  `MWWorld::Player::activate` now runs the target's `OnActivate` block, which
  until then was reachable only from a script's own `Activate`. The scene was
  re-filmed on the build that has both, and the frames above are from it.
- **Honesty of the tests' order.** Milestone A and B1–B2 were test-first.
  B3–B4 were not: `falloutscripts.cpp` and its opcodes were written against
  the running game, and `testfalloutruntime.cpp` and `testprimitive.cpp` were
  written afterwards. The conventions ask for test-first and this did not
  follow them.
- **Code quality.** Upstream style, `m`-prefixed members, components/apps
  layering respected — the runtime lives in `apps/openmw/mwscript`, the format
  and grammar in `components/`. Every non-obvious constant in the code carries
  the census number that justifies it.

**Verdict: ready for review.** The claim in the first paragraph is filmed, it
has a control, and the numbers behind it come from the game's own files.

### Second review (2026-09-26)

A second full pass over the uncommitted milestone-B diff, before it was first
committed. It found three defects, all fixed, each verified in the engine and
not just built:

- **The player was not recognised as a reference** (`IsActionRef player`,
  `GetIsReference player`, `GetActionRef` compared with `player`). The player
  is not a cell reference and carries an engine-generated id, which the old
  code turned into a script FormId. That throws, so the block that asked was
  marked dead. 218 base-game scripts have an `OnActivate` block and test
  `IsActionRef player`, so the previous review's own addition (running `OnActivate` from
  `Player::activate`) did nothing for the most common idiom that path exists
  for. The fix is `FalloutScripts::getScriptIdOf` and `isReferenceTo`: the
  player answers as `PlayerRef`, and both `player` and `PlayerRef` name it.
  `player` in value position (`set rUser to player`) now yields the same id,
  so `if rUser == player` compares like with like. Verified by
  `--grave-activate` against a control build (above).
- **A reference in an unvisited cell could never be found.**
  `findReference` loaded the cell and asked the Ptr registry again, but
  loading a cell's references does not register them. So "Enable on a
  reference in a cell nobody has visited", which the first review said was
  handled, returned nothing every time. The saloon scene did not show it
  because Trudy's cell is the one the run starts in. The reference is now
  found in the loaded cell and registered. Verified by the grave run, whose
  cell is never entered.
- **An instance kept its reference's old cell after a move.** A `Ptr` carries
  its cell, and `MoveTo` or an actor walking into the next exterior cell
  gives the reference a new one. The instance kept the stale `Ptr`, so its
  blocks stopped (`isCellActive` asked about the old cell) and `removeCell`
  could no longer match it. The instance now refreshes its `Ptr` from the
  registry before dispatch and before a cell is dropped. This is the one fix
  that is reasoned rather than filmed: no scene in this milestone moves a
  scripted reference across cells.

Also tidied: include order in `player.cpp` and `scene.cpp`, and the
`(void)duration` placeholder. Checked and found sound: opcode ranges (the
three new segment-5 debug opcodes and the six segment-3 Fallout opcodes
collide with nothing), stack order for explicit calls with arguments, and the
`std::list` pointer-stability argument.

**Left as it is, and recorded:**

- `GameMode` blocks run whenever Morrowind's local scripts do, which includes
  while a menu or the console is open. The game runs `MenuMode` blocks there
  instead. This matters once the FNV HUD exists.
- The census log line fires every 15 s at Info level. That is deliberate
  (the report's numbers come from it) but it is noisy.

**Tests after the review:** `openmw-tests` 534/534. `components-tests`
1578 passed, and the 7 that fail are the known Euler-angle baseline on this
machine. The three fixes have no unit test of their own, for the reason
given under *Test coverage*: each needs a world and a player. They are
covered by the scenario and its control build instead.
