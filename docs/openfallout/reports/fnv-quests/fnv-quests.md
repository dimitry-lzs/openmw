# FNV quests — stages, objectives and stage result scripts

Roadmap areas: **Dialogue & quests**, **Scripting**. Spec: workspace
`docs/specs/2026-11-28-fnv-quests.md`; coordination plan
`docs/plans/2026-11-28-parallel-targets.md`.

The claim: **the game's own scripts now move quests forward.** Setting the
opening quest `VCG00` to stage 0 runs that stage's result script, which takes
McMurphy and Jessup out of the cemetery and carries the player to Doc
Mitchell's house. From there nothing is set by hand: `VCG00`'s quest script
counts its timer down and sets stages 95 and 100, stage 100's result script
sets `VCG01` ("Ain't That a Kick in the Head") to stage 0, and `VCG01`'s
script sets stages 1 and 3 on the timers its result scripts gave it.

| before | after |
| --- | --- |
| ![cemetery before](2026-11-28-fnv-quests-opening-cemetery-before.jpg) | ![cemetery after](2026-11-28-fnv-quests-opening-cemetery-after.jpg) |
| Goodsprings cemetery, game time 1.98 s (12:00, the hour a new game starts at): McMurphy (`0x101c9e`) and Jessup (`0x101c9f`) stand at the radio mast. | Game time 16.65 s, the same spot: both gone, and it is night. `McMurphyREF.Disable` and `JessupREF.Disable` came from `VCG00` stage 0's result script, and so did `Set GameHour to 23`, which now moves the engine's clock (see *Side effects*). |

| | |
| --- | --- |
| ![doc house](2026-11-28-fnv-quests-opening-doc-house.jpg) | ![objective notices](2026-11-28-fnv-quests-objective-notices.jpg) |
| Game time 6.65 s: the same stage's `player.moveto VCG01PlayerStartMarkerREF` put the player in Doc Mitchell's house (location label bottom right). | `VCG01` stages 55 and 60, set from the console: their result scripts display objective 10 ("Walk to the Vit-o-matic Vigor Tester.") and complete it. The quest name and both objective lines are the notifications, shown in the engine's message box until the FNV HUD exists. |

The engine's log of the same run (`screenshots/fnv-quests-vcg01/game.log`,
times are game seconds since the quests started):

```
fnvquest: VCG00 'Welcome To Fabulous New Vegas': not running, stage 0, stages done [] ...
Fallout quest VCG00: running (stage 0)
Fallout quest VCG00: stage 0 set, current stage 0 (t 2.150 s)
Fallout script disabled 0x2101c9e (VCG00 stage 0 result)    McMurphyREF
Fallout script disabled 0x2101c9f (VCG00 stage 0 result)    JessupREF
Fallout quest VCG00: stage 90 set, current stage 90 (t 2.150 s)     SetStage inside stage 0's script
Fallout quest VCG00: stage 95 set, current stage 95 (t 5.167 s)     VCG00SCRIPT: fTimer 3 -> 0
Fallout quest VCG00: stage 100 set, current stage 100 (t 5.183 s)
Fallout quest VCG01: stage 0 set, current stage 0 (t 5.183 s)       stage 100's SetStage VCG01 0
Fallout quest VCG00: stopped
Fallout quest VCG01: stage 1 set, current stage 1 (t 5.383 s)       VCG01SCRIPT: fTimer 0.2 -> 0
Fallout quest VCG01: stage 3 set, current stage 3 (t 8.200 s)       fTimer 2.8 -> 0
Fallout quest VCG01: stage 55 set, current stage 55 (t 16.817 s)    console
Fallout quest VCG01: new objective: Walk to the Vit-o-matic Vigor Tester.
Fallout quest VCG01: quest started: Ain't That a Kick in the Head
Fallout quest CGTutorial: stage 2 set, current stage 218 (t 16.817 s)  from stage 55's script
Fallout quest CGTutorial: stage 2 log entry 0 not run: its 2 conditions need the conditions evaluator
Fallout quest VCG01: stage 60 set, current stage 60 (t 18.317 s)    console
Fallout quest VCG01: objective completed: Walk to the Vit-o-matic Vigor Tester.
fnvquest: VCG01 'Ain't That a Kick in the Head': running, stage 60, stages done [0 1 3 55 60], objectives [10:completed-displayed] ...
```

The timers are the scripts' own: 3.017 s for `fTimer 3`, 0.200 s for 0.2 and
2.817 s for 2.8, at a fixed 1/60 s per frame. They are counted down with
`GetSecondsPassed`, which in a quest script answers the time since that
script last ran (see below); getting that wrong would have shown here as
timers running at the wrong speed.

> **After integration (2026-11-28).** This branch was merged with conditions and
> actor values; see [the integration report](../fnv-gameplay-foundations/fnv-gameplay-foundations.md).
> - The quest loader reads `CTDA` with the shared `ESM4::Condition` reader.
> - Stage log entries with conditions are evaluated on the player. The log
>   says whether each entry's conditions held: CGTutorial stage 2 runs its PC
>   entry and not its Xbox one.
> - The CGTutorial stages 200, 210 and 218 that "Side effects of running quest
>   scripts" lists as still different are no longer set at the start.
>   `getav <limb>Condition` answers from actor values, and `GetHealthPercentage`
>   and `GetWeaponHealthPerc` are now script functions; the latter answers 100
>   for an actor holding no weapon.
> - The condition functions of the same names as the queries in
>   `falloutqueries.hpp` call them.

## What was missing

- `ESM4::Quest` kept the name, flags, script and quest conditions and skipped
  every stage and objective subrecord. Worse, the stage entries' script
  subrecords were all read into one `mScript` on the quest, each overwriting
  the last.
- No quest state at all: `setstage` (1,710 call sites across scripts, stage
  and dialogue result scripts), `getstage`, `getstagedone`, the four
  objective functions and the rest of the family compiled to logged no-ops.
- A quest script's `GameMode` ran every frame once anything had touched the
  quest, running or not; start-game-enabled quests were never started.
- Result scripts (no `scn`, no `begin`) had no compiler entry point.

## How it was implemented

**Loader** (`components/esm4/loadqust.{hpp,cpp}`). New `QuestStage`,
`QuestLogEntry` (flags, log text, conditions, result script, next quest),
`QuestObjective` and `QuestTarget` (reference, flags, conditions). The record
is flat in the file; the loader keeps "the stage / log entry / objective /
target opened last", as the game's loader does, and every fixed-size
subrecord is size-checked so a truncated one is skipped without desyncing the
stream. What FalloutNV.esm actually holds (workspace
`tools/fnv-quests-census.py`):

| | |
| --- | --- |
| quests / start game enabled / with a script / with own delay | 436 / 281 / 301 / 79 |
| stages / with no log entry / index range | 1,028 / 74 / 0–255 |
| log entries / with text / with result-script source / compiled by the GECK | 969 / 492 / 737 / 694 |
| log entries with conditions | 20 (26 `CTDA`s — the spec's "26" counts subrecords) |
| complete-quest / fail-quest entries | 150 / 126 |
| objectives / targets / target conditions | 1,045 / 1,469 / 1,229 |

The 43 result scripts with source but no bytecode are comments only.

**Quest state** (`apps/openmw/mwscript/falloutquests.{hpp,cpp}`, new). One
`State` per quest: running, completed, failed, starts-enabled, current stage,
stage-done and entry-done flags parallel to the record's lists, objective
states, delay. It knows nothing of the world: running a result script,
evaluating conditions and putting a notice on screen are three callbacks, so
the whole state machine is unit-tested without a world.

**Script functions** (`components/compiler/falloutextensions.cpp`,
`apps/openmw/mwscript/falloutextensions.cpp`, opcodes `0x3000100`–`0x300010f`):
`SetStage`, `GetStage`, `GetStageDone`, `SetObjectiveDisplayed`,
`GetObjectiveDisplayed`, `SetObjectiveCompleted`, `GetObjectiveCompleted`,
`StartQuest`, `StopQuest`, `CompleteQuest`, `GetQuestRunning`/`GetQR`,
`GetQuestCompleted`/`GetQC`, `SetQuestDelay`, `CompleteAllObjectives`,
`ResetQuest` (also resets the quest script's variables), `ForceActiveQuest`.
That is every quest function the base game calls (census by argument form:
every call site passes every argument, so none is optional). Not done:
`SetQuestObject` (7 sites; needs quest items).

**Fragments** (`components/compiler/falloutfragment.{hpp,cpp}`, new):
`Compiler::compileFalloutFragment(source, errorHandler, context, out)` runs
the same statement parser a `begin` block's body goes through, with the end
of the text as its end (and a newline added, because most result scripts end
without one). It is what `INFO`, `PACK` and `TERM` result scripts will use.
`FalloutScripts::runStageResultScript` compiles each one on first use, caches
it, and runs it on the player with no variables of its own.

**Scheduling** (`FalloutScripts::runQuestScripts`): quest instances are no
longer in the per-frame list. Each frame, before the reference scripts, the
running quests whose timer is due run their `GameMode` block, in load order.

**Console** (`--script-console`, opcodes `0x3000400`–`0x3000402`):
`fnvquest <quest>` prints a quest's state, `fnvsetstage <quest> <stage>`
does what `SetStage` does, `fnvquests` lists the running quests.

**Notifications**: new quest, quest completed or failed, new objective,
objective completed and journal lines go to the log (Info) and — except
journal lines — to the engine's message box.

### Behaviour taken from the reference

Read in `/Volumes/Storage/Developer/fnv_decomp`; the code here is written
independently.

| Fact | Where |
| --- | --- |
| Subrecord ownership while loading (`INDX` opens a stage, `QSDT` an entry, script/`CNAM`/`CTDA` go to the last entry, `QOBJ`/`NNAM`/`QSTA`, a `QSTA` with no objective creates one, `CTDA` to entry, else target, else quest) | `TESQuest::Load`, `PlayerQuestData::Load`, `BGSQuestObjective::Load` (`tesquest.cpp`, `tesqueststage.cpp`, `bgsquestobjective.cpp`) |
| Stage numbers are a byte (0–255) | `QuestStage::Load`, `TESQuest::GetStage` (`tesqueststage.cpp`) |
| DATA flag 1 *is* the running flag; a start-game-enabled quest simply runs | `TESQuest::SetEnabled`, `InitItem` (`tesquest.cpp`) |
| `SetStage`: only an existing stage; sets running unless completed and not repeatable; current stage = max(current, stage); returns 1/0 | `Script::SetStageFunction` (`tesscriptfunctions.cpp`), `TESQuest::SetStageDone` (`tesquest.cpp`) |
| A stage is done once unless the quest allows repeated stages; then **every** log entry runs in file order, each only once unless repeatable | `TESQuestStage::SetDone` (decomp `StageHolder::TESQuestStage_SetDone`), `TESQuestStageItem::SetDone` (decomp `QuestStage::MarkDone`) (`tesqueststage.cpp`) |
| Per entry: conditions on the player; then complete-quest flag, fail-quest flag, journal line, then the result script, run on the player with no locals; only if the GECK compiled it | same |
| `GetStage` answers the highest stage set, 0 for a quest that never ran; `GetStageDone` the first stage with that number | `Script_GetStageConditionFunction`, `Script_GetStageDoneConditionFunction`, `TESQuest::IsStageDone` |
| Completing sets the completed flag only; the quest keeps running. Failing sets failed *and* completed; a completed quest cannot fail | `TESQuest::SetCompleted`, `TESQuest::SetFailed` (`tesquest.cpp`) |
| `StartQuest`/`StopQuest` only set/clear running; `CompleteQuest` completes | `Script_StartQuestFunction`, `Script::StopQuestFunction`, `Script_CompleteQuestFunction` |
| Objective states dormant/displayed/completed/completed-displayed; displayed = bit 1, completed = state > 1 | `QUEST_OBJECTIVE_STATE` (`BGSQuestObjective.h`), `GetCompleted`/`GetDisplayed` (`tesconditionfunctions.cpp`) |
| Displaying an objective starts a quest that is not over and announces it once; completing a displayed one announces it; a 0 flag makes it dormant; nothing changes once the quest is completed | `BGSQuestObjective::SetState` (`bgsquestobjective.cpp`), `Script_SetObjectiveDisplayedFunction`, `Script_SetObjectiveCompletedFunction` |
| `CompleteAllObjectives`: displayed → completed-displayed, else completed | `TESQuest::SetAllObjectivesComplete` |
| `ResetQuest`: stages/log dates/current stage cleared, objectives dormant, locals reset, running = starts-enabled, completed/failed cleared, HUD flag cleared | `TESQuest::ResetQuest` (decomp `ProcessEntries_0060d720`) |
| The followed ("active") quest moves with the HUD notices | `HUDMainMenu::ShowQuestName` (`aitaskmanager.cpp`) |
| Quest scripts run only while the quest runs, before cell scripts, in quest-list order | `TES::RunScripts` (`tes.cpp`) |
| Timer: count down by the frame time while > 0, run when ≤ 0, then **add** the quest's delay or the default; seconds since the last run accumulate for `GetSecondsPassed` | `Script::Run` (`tesscript.cpp`), `Script_GetSecondsPassedConditionFunction` (`tesconditionfunctions.cpp`) |
| Default delay `fQuestScriptDelayTime` = 5.0 s | the setting's name and default, read from `FalloutNV.exe` at the addresses `build/units.json` gives for `g_011cac68_arg0/1` |
| First runs spread over the default delay by the bits of a counter (n-th script: sum of delay/2^(k+1) over the set bits k of n's low byte, the first a whole delay); a quest with its own delay runs at once | `Script::InitItem` (`tesscript.cpp`) |
| `SetQuestDelay` sets the quest's own delay; 0 means the default | `Cmd_SetQuestDelay_Execute`, `Script::Run` |

### Deliberate divergences

- **Stage numbers outside 0–255 are rejected**, not wrapped onto a byte (the
  original would set stage 0 for `SetStage q 256`). No script does it.
- **Nested `SetStage` is capped at 32 deep.** A quest that allows repeated
  stages and sets its own stage from that stage's script loops forever in the
  original.
- **A `CTDA` after a `QOBJ` and before any `QSTA`**, or after a bare `INDX`,
  attaches to the previous stage's last entry in the original loader. Here it
  is dropped with a warning. FalloutNV.esm has neither.
- **`GetObjectiveDisplayed`/`Completed` of a missing objective** leave the
  original's return value untouched (whatever was there); here they answer 0.

## How it was tested

### Unit tests

| Suite | Cases | What they pin |
| --- | --- | --- |
| `components_tests/esm4/testloadqust.cpp` | 10 | the file's subrecord orders, several entries per stage, bare stages, orphan target, parts with no owner, truncated `DATA`/`INDX`/`QSDT`/`QOBJ`/`QSTA`/`NAM0`, the 20-byte `CTDA`, empty `CNAM`, empty record |
| `openmw_tests/mwscript/testfalloutquests.cpp` | 30 | every rule in the table above: start-enabled, stage 0 for a quest that never ran, current stage only rises, missing stages, repeat rules, complete/fail, conditions skipped or evaluated, uncompiled scripts, objective transitions and notices, reset, timers, spread, `GetSecondsPassed`, `SetQuestDelay`, loop cap |
| `openmw_tests/mwscript/testfalloutscripts.cpp` | +5 | fragments compile **and run** (`SetStage` arguments, `if GetStage …`, member set, comments only, an error) |
| `components_tests/compiler/testfalloutcorpus.cpp` | +1 | every stage result script in FalloutNV.esm |

**Corpus**: all **737 of 737** stage result scripts in FalloutNV.esm compile;
350 use only implemented calls, 344 at least one unimplemented call (most
used: `rewardxp` 120, `addreputation` 77, `kill` 75, `evp` 53,
`setdestroyed` 43), 43 compile to nothing (comments only). The test also
checks the loader's counts against the census: 436 quests, 1,028 stages,
969 entries, 694 with bytecode.

`openmw_tests/mwscript/testfalloutquests.cpp` also has 3 cases for the
query helpers (calendar global mapping, days passed, day of the week).

`components-tests`: **1,795 pass**, 7 fail — the known
`MiscToEulerAnglesZYXQuatTest` baseline — run with `OPENFALLOUT_DATA_DIR` so
the corpus tests ran. `openmw-tests`: **621 pass**.

### In-engine, headless

| Run | Script | Shows |
| --- | --- | --- |
| `./play.sh --cell=Goodsprings --script-console --headless` | `scenarios/tests/fnv-quests-vcg01.txt` | the opening chain above; log and shots in `screenshots/fnv-quests-vcg01/` |
| `./play.sh --saloon-trigger --script-console --headless` | `scenarios/tests/fnv-quests-saloon.txt` | the scripting milestone's scene still plays; `screenshots/fnv-quests-saloon/` |
| both | `fnvquests` at frame 5 | **280 of 436 running** right after the start: the 281 start-game-enabled quests less `ControlRumble`, whose stage 0 (set by its own script on the first frame) stops it |

**The saloon scene, re-verified** — quest scripts now run at their delays
rather than every frame, and the scene's guard variable lives on a quest:

| before the crossing (frame 1200) | after (frame 2000) |
| --- | --- |
| ![saloon before](2026-11-28-fnv-quests-saloon-before.jpg) | ![saloon after](2026-11-28-fnv-quests-saloon-after.jpg) |

```
Fallout trigger FormId:0x2172fc4: player entered at -67760.000, 3440.003, 8454.951
Fallout script enabled 0x2104c6d      TrudyRef
Fallout script enabled 0x2104c68      GSJoeCobbRef
Fallout script enabled 0x210521e      GSJoeCobbTriggerRef
```

**Not verified**: that no quest script that now runs does something wrong
because one of its calls is still a no-op. Making 172 quest scripts run
where one did before is the point of this work, but it also means scripts
like `CGTutorial`'s now set stages on the first frame (200, 210, 218;
why was not traced) and others enable and disable
references (`0x213bae1`–`3`, `0x2163413`–`7` in the logs) that were not
traced to their script or looked at. Neither scene showed anything out of
place, but they were not looked for either. The `GetSecondsPassed` timings
were checked on two quests, not in general. Save/load still carries no
quest state.

## Side effects of running quest scripts

Making the quest scripts run is the point of this work, and it is also a
risk: a call the engine does not implement answers 0, and a script that
asks "what time is it" and hears 0 believes it is midnight. The first saloon
run showed exactly that: `VOVFiendEncountersScript` enabled ten Outer Vegas
fiends at the start of a game, and `VStreetLightingScript` the street
lights, because `GetCurrentTime` answered 0.

### Which calls matter

`tools/fnv-quests-census.py --startcalls VCG00 VCG01` lists the calls the
engine does not implement in the scripts of the 170 quests that have a
script and run at the start (plus the opening quests), by how many of those
scripts use each and how often as a value (`if`, `set … to`). The queries
among them, and what was done:

| Call | Scripts | Value uses | Done | Why |
| --- | --- | --- | --- | --- |
| `isincombat` | 13 | 134 | yes | the actor's AI combat state; for the player, anyone fighting it (`IsInCombatConditionFunction`) |
| `getreputationthreshold` | 11 | 48 | no | no reputation system; 0 is the game's own answer at the start (no reputation yet) |
| `getinworldspace` | 9 | 22 | yes | the reference's exterior worldspace, false in an interior (`GetInWorldspaceConditionFunction`) |
| `getcurrenttime` | 8 | 26 | yes | the game hour (`GetCurrentTimeConditionFunction` → `Calendar::GetGameTime`, the `GameHour` global) |
| `isininterior` | 6 | 11 | yes | `IsInInteriorConditionFunction` |
| `getitemcount` | 6 | 17 | no | FNV inventories are not in the engine |
| `isplayerinregion` | 6 | 7 | no | regions are not loaded |
| `getinsamecell` | 4 | 19 | yes | `GetInSameCellConditionFunction` |
| `getglobalvalue` | 4 | 8 | yes | the global's value, -1 for something that is not one (`GetGlobalValueConditionFunction`) |
| `getdayofweek` | 3 | 9 | yes | whole `GameDaysPassed` modulo 7 (`Calendar::GetDayOfTheWeek`) |
| `getbuttonpressed` | 2 | 2 | yes | -1: no button pressed, which is all there can be while `ShowMessage` is not implemented; 0 would read as the first button (`GetButtonPressedFunction`) |
| `gethealthpercentage`, `getav`/`getactorvalue`, `getweaponhealthperc` | 2+2+1 | 3+36+1 | no | actor values: the actor-values target |
| `gethasnote`, `getdeadcount`, `getcasinowinningslevel`, `ishardcore`, `getinfaction` | 2 each | 2–8 | no | 0 is the game's own answer at the start of a new game |

The answers are free functions in `apps/openmw/mwscript/falloutqueries.hpp`
(`getCurrentTime`, `getDayOfWeek`, `isInInterior`, `isInWorldspace`,
`isInSameCell`, `isInCombat`, the calendar mapping), so the conditions table
can call the same ones for the condition functions of the same names.
Opcodes `0x3000110`–`0x300011b`.

**The calendar is the engine's clock.** The game keeps its date in six
globals (`GameHour`, `GameDaysPassed`, `GameDay`, `GameMonth`, `GameYear`,
`TimeScale`; `Calendar::GetGameTime`, `GetDaysPassed`, `Update` in
`calendar.cpp`). Fallout scripts now read and write those six through the
engine's clock, which the sky follows: `GameHour` is the engine's hour,
`GameDaysPassed` its days passed plus the part of today gone, and `set
GameHour to 23` (VCG00 stage 0) makes it night. A new game now starts at the
date FalloutNV.esm gives (12:00, day 18, month 9, 2281, 5 days passed, time
scale 30) rather than the engine template's 8:00 on day 1. The start is
recognised by a one-line hook in `MWState::StateManager::newGame`, so a
loaded game keeps its own time.

### Every Enable, Disable and SetStage in the first 60 s

Three headless runs of 3,600 frames at 1/60 s, nothing set by hand
(`scenarios/tests/fnv-quests-start60.txt`, and `-night` which sets the clock
to 23:00 on frame 4; logs in `screenshots/fnv-quests-start60*/game.log`). The
Verbose log lines now name the script behind each call.

| Start | Call | Script and branch | Same as the original? |
| --- | --- | --- | --- |
| all | `SetStage ControlRumble 0`, then ControlRumble stopped | `ControlRumbleScript`: `if initDefaults == 0` on its first run; stage 0's result script stops the quest | **yes**: unconditional first-run initialisation |
| all | L38TimerQuest stopped | `L38TimerSCRIPT`: `Timer` is 0, so `StopQuest L38TimerQuest` at once | **yes**: unconditional |
| all | Disable ×5 (`0x2163413`–`7`, the Legion hit squad) | `VEFR02LegionBad2QuestSCRIPT`: the 5/18/11 patch block `If nStop == 0` disables the squad whichever way `Player.GetDistance … >= 1000` / `IsInCombat` goes | **yes**: both branches disable; the squad starts disabled anyway |
| all | Disable ×5 (`0x215f438`–`c`, the NCR hit squad) | `VEFR02NCRBad2QuestSCRIPT`: the same patch block | **yes** |
| all | `SetStage CGTutorial 200`, `210`, `218` | `VCGTutorialSCRIPT`: "first time you get hurt" `player.getHealthPercentage < .5`, "first time you get crippled" `player.getav PerceptionCondition <= 0 …`, "poor condition weapon" `player.GetWeaponHealthPerc < 25` | **no**: the player is unhurt with a whole weapon, so the original sets none of the three. Caused by `gethealthpercentage`, `getav` (limb conditions) and `getweaponhealthperc` answering 0 (actor values). The stages only mark tutorial messages as shown |
| 23:00 | Enable ×3 (`0x213bae1`–`3`, the street light starters) | `VStreetLightingScript`: `GetCurrentTime > 20.00 …` and `Player.GetInWorldSpace TheStripWorldnew != 1` | **yes**: night, outside the Strip |
| 23:00 | Enable ×6 of the Outer Vegas fiends | `VOVFiendEncountersScript`: the night branch, then `GetRandomPercent` per group | **yes** in kind: at night the original rolls the same chances; which groups appear is random in both |
| 12:00 | (none of the two above) | both scripts take their day branch | **yes**. Before the fix both ran their night branch at noon |

The saloon start (`--cell=GSProspectorSaloonInterior`, same script) logged
the same calls as the 12:00 Goodsprings start.

**Still differing:** only the three CGTutorial stages, for the actor-value
reason above. Not traced: what reference scripts (as opposed to quest
scripts) do in those 60 s, and anything after 60 s.

## Measured performance

From the runtime's own counters (`fnvscriptstats`, and the 15 s census
line). Three agents were building on this machine during the runs, so wall
times are noisy; the same scene gave both rows below.

| | total script dispatch | of which quest scripts |
| --- | --- | --- |
| before (scripting report, saloon) | 46–48 µs/frame, 1 quest instance run every frame | — |
| after, saloon, steady state (frames 900–2100) | 54 µs/frame (first run) / 99–101 µs/frame (rerun) | 33–57 µs/frame; 172 quest instances, ~1.5 quest-script runs a frame |
| after, opening scene (1,141 frames, includes two cell changes) | 78–194 µs/frame | 64–97 µs/frame |

The quest share includes compiling each quest script the first time it runs
(lazily: the spread puts 172 first compiles over the first five seconds), so
the first 900 frames read higher than the steady state. A run every frame
for every touched quest is gone; what costs is the ~172 scripts that now run
at all. Against a ~20 ms frame this is 0.3–1%.

Load time: the loader now keeps 1,028 stages, 969 entries (737 source texts,
~120 KiB) and 1,045 objectives; no separate timing was taken.

## Known remaining deltas and follow-ups

- **Conditions.** Log entries with conditions (20 entries, 26 conditions —
  `CGTutorial`, `VMS20`, `VMS33`, …) are not run; the log names each.
  `FalloutQuests::setConditionEvaluator` is the hook. Objective target
  conditions are stored, nothing reads them (no compass yet).
- **`MenuMode`**: quest scripts' `MenuMode` blocks (e.g. `VCG01`'s
  `menumode 1036`, the reflectron) do not run; there are no FNV menus.
- **`SetQuestObject`** (7 sites) and quest items are not done.
- **Save/load** carries no quest state, like the rest of the script runtime.
- **The stagger order** uses quests sorted by FormId; the original counts
  quest scripts in the order it initialises them, which was not traced. Only
  which frame a quest script first runs on depends on it.
- **The HUD**: notices use Morrowind's message box; the journal is a list in
  memory (`FalloutQuests::getJournal`) with no menu.
- `VNPCFollowersQuestSCRIPT` does not compile (`Waiting`: unknown member),
  a compiler gap from the scripting milestone, now visible because the quest
  runs.

### Found on the way (outside quests, fixed because the scene needed it)

- **The engine's clock now starts a new game at FalloutNV.esm's date** (see
  *Side effects*). Interiors and exteriors are lit for noon at the start
  rather than 8:00; the saloon shots above are from that build.

- **Placed creatures (`ACRE`) were not references to scripts.**
  `FalloutScripts::getScriptOf` and `findReference` looked at `REFR` and
  `ACHR` only, so `VictorREF.disable` logged "not a placed reference the
  store knows" and did nothing. Both now look at `ESM4::ActorCreature` too.
- `Disable` now logs at Verbose like `Enable` does.
