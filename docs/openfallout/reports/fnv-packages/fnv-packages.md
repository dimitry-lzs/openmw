# FNV AI packages: PACK selection, schedules, conditions, script packages, EVP (round 3, 2026-11-28)

Branch `feature/fnv-ai-packages`, base `b7aecc1dae`. Spec
`/Volumes/Storage/openfallout/docs/specs/2026-11-28-fnv-ai-packages.md`.
Not committed.

## What was missing

- An FNV actor ran the first Wander or Sandbox package of its list all day
  (`ESM4Npc::getCreatureStats`). Package order, schedules, conditions,
  locations, targets and every other type were ignored.
- The loader dropped the FNV target (PTDT is 16 bytes in FNV, and the loader
  only read 12), the second location, the begin/end/change actions and their
  scripts, the idles and the type data. It also read the type of the five
  8-byte PKDTs as `0xCDCDCDxx`.
- No script call of the family did anything (`evp` 2,012 sites,
  `addscriptpackage` 958, `resetai` 429, ...). The package and sitting
  condition functions were unanswered.

## How it is implemented

- **Census**: workspace `tools/fnv-packages-census.py`. It covers types, the
  fields and flags each type sets, schedules, location and target types,
  each actor's list (`--npc`), packages in full (`--pack`), call sites and
  argument counts (`--calls`), conditions (`--conditions`), and
  begin/end/change scripts (`--scripts`). In FalloutNV.esm there are 4,163
  PACKs: Travel 1,260, Sandbox 753, Patrol 505, Sleep 390, Dialogue 332,
  Eat 317, Guard 175, Follow 132, UseWeapon 82, Find 81, Ambush 38,
  Wander 31, UseItemAt 26, FleeNotCombat 15, Accompany 14, Escort 12.
  Of these, 1,350 have a start hour, 289 wrap past midnight, 53 have a
  day-of-week set and 1,812 have conditions.
- **Loader** (`components/esm4/loadpack.*`):
  - The full type, general-flag, location and target enums.
  - The 8-byte PKDT is read as its type byte only.
  - PSDT, PLDT, PLD2, 12- or 16-byte PTDT and PTD2, CNAM, PKPT, PKFD, PKE2,
    PKDD (raw) and IDLF/IDLT/IDLA.
  - The POBA/POEA/POCA actions, each with its idle, topic, script source and
    a "compiled" flag.
  - `getWanderParameters` (`wanderpackage.*`) is the per-package radius rule
    that `selectWanderPackage` already used, now shared.
- **Selection, engine-free** (`components/falloutai/`):
  - `schedule.*`: the calendar, the schedule bytes as signed, hour spans,
    day sets, and the "night after a scheduled day" rule.
  - `selection.*`: the first eligible package in list order, and the hold
    rules for the current package.
  - `procedures.*`: the game's procedure table, the type → procedure
    mapping, and the GetCurrentAIPackage/GetCurrentAIProcedure numbering.
- **Runtime** (`apps/openmw/mwscript/falloutpackages.*`,
  `FalloutPackageRuntime`):
  - Owned by `FalloutScripts` and reset in its `clear()`; actors are keyed
    by reference FormId.
  - It chooses, holds and re-chooses packages; buffers EvaluatePackage and
    ResetAI; keeps script packages, the "reached today" records, restrained
    actors and look targets.
  - It runs the begin/end/change result scripts and the actor's
    OnPackageStart/Done/Change blocks.
  - `startFalloutActorPackages` is the one hook the ESM4 NPC and creature
    classes call, where they used to stack the wander.
- **Execution** (`apps/openmw/mwmechanics/falloutai*.cpp`): one procedure
  class per package family on the engine's AI.
  - Travel, FleeNotCombat and Find run as a travel. A furniture location
    sits the actor down and keeps it seated.
  - Wander and Sandbox use the same AiWander as before.
  - Eat, Sleep and UseItemAt: travel, then the activity is logged as
    missing, then wander.
  - Follow, Escort and Accompany use AiFollow.
  - Guard and Ambush travel to the location and hold.
  - Patrol walks to its first marker only.
  - Dialogue travels, then stops at the talk step.
  - UseWeapon and CastMagic log that they need combat.
  - A package change stands a seated actor up through the exit animation
    before the next package starts. ResetAI takes it out of the chair at
    once, as the original does.
- **Script functions** (`components/compiler/falloutpackageextensions.*`,
  `apps/openmw/mwscript/falloutpackageextensions.*`):
  - EvaluatePackage/evp, ResetAI, AddScriptPackage and RemoveScriptPackage.
  - GetIsCurrentPackage, GetCurrentAIPackage and GetCurrentAIProcedure.
  - SetRestrained and GetRestrained.
  - Look `<ref> [face]` (body facing when the flag is set; head tracking is
    only recorded) and StopLook.
  - GetSitting, GetSleeping, GetFurnitureMarkerID, IsCurrentFurnitureRef
    and IsCurrentFurnitureObj.
  - The optional argument some sources give after EvaluatePackage,
    RemoveScriptPackage and StopLook is accepted and ignored, as the
    original's functions read none.
- **Conditions** (`falloutconditionspackages.*`, answerer `Packages`):
  GetSleeping (49), GetCurrentAIPackage (110), GetCurrentAIProcedure (143),
  GetSitting (159), GetFurnitureMarkerID (160), GetIsCurrentPackage (161),
  IsCurrentFurnitureRef (162), IsCurrentFurnitureObj (163) and
  GetRestrained (244).
- **Console** (`--script-console`):
  - `fnvpackages "<ref>"` lists each package with its schedule, whether that
    schedule applies now, the condition result and the current package.
  - `fnvevp "<ref>" <reset>` makes the choice again now.
  - `fnvaddscriptpackage "<ref>" <package>` and
    `fnvremovescriptpackage "<ref>"`.
- **Changed existing behaviour, on the reference's evidence**:
  - The sandbox "No X" bits 0x08/0x10 were named the wrong way round (guessed
    from the GECK order). `TESPackage::SandboxSetAllowIdleMarkers` clears
    0x08 and `SandboxSetAllowFurniture` clears 0x10, so `AiWander` now gates
    furniture on 0x10.
  - No Goodsprings sandbox package sets either bit (census: Doc 0x0,
    GSPGSaloonSandbox 0x0, Ringo/Chet/Trudy 0x2), so the filmed scenes are
    unaffected.
  - Elsewhere in the game, the 30 Sandbox packages with 0x08 and without
    0x10 now may sit, and the 62 with 0x10 and without 0x08 no longer may
    (census of PKDT bytes 8–9).

## The original's rules (facts from the reference, by function)

- `PackageList::FindCurrentPackage` (packagelist.cpp):
  - The list is walked in order; the first package whose schedule matches
    and whose conditions hold of the actor wins. The other party is the
    package target's reference.
  - When none applies, the actor keeps the package it has.
  - A must-reach-location package already reached today is skipped (with
    `ExtraDataList::HasRunOncePackage`/`CheckRemoveRunOnceDayPackage`:
    cleared on a new day).
  - The month, date and day of week may name yesterday's when start + duration > 24.
  - On a change, the old package gets the "change" action flag and the new
    one the "start" flag.
- `IsHourInRange` (packagelist.cpp): the start hour always matches, even
  for a zero duration. A span past 23 wraps. The hour is truncated.
- `TESPackage::IsScheduledForDay` (package.cpp): 0–6 are single days
  (0 = Sunday), 7 weekdays, 8 weekends, 9 Mon/Wed/Fri, 10 Tue/Thu.
- `Calendar` (calendar.cpp): the day of week is days passed % 7. The month
  and day come from the globals.
- `HighProcess::EvaluatePackage` (highprocess.cpp): the choice is made again
  when there is no package, every 20 s (`fPackageEvalTimer = 20`), or when
  the integer game hour changes. `CanProcessActor`: not while sitting down
  or getting up (only sit states 0, 4 and 9 pass).
- `LowProcess::CheckForNewPackage` (lowprocess.cpp):
  - Must-complete with a duration holds until its hours are up, once its
    procedure is done; open-ended types (Wander, Sleep, Eat, Sandbox) are
    held straight away.
  - Must-complete without a duration holds until the procedure is done.
  - Must-reach-location holds until the actor is within the radius (not in
    combat), then is recorded as reached.
  - Anything else may change at every evaluation.
  - "Continue if PC near": the old package continues while the player is in
    the actor's cell.
- `LowProcess::ChangePackage`/`StartNewPackage`/`PackageDone` (lowprocess.cpp):
  the old package's OnChange script runs, then the new package's OnBegin
  script, and its OnEnd script runs when the procedure reaches "done"
  (`SetProcessTarget`, step 54). All of them run on the actor.
  `Script::SetActionFlag` flags 0x200/0x400/0x800 are the actor script's
  OnPackageStart, OnPackageDone and OnPackageChange blocks.
- `Actor::EvaluatePackage` (actor.cpp):
  - EvaluatePackage is buffered (`bEVPBuffered`) and the process is made
    due.
  - ResetAI also ends the current package, takes the actor out of its
    furniture at once (`GetOutofFurnitureQuick`) and drops the script
    package.
  - `Cmd_ResetAI_Execute`/`Cmd_EvaluatePackage_Execute`: dead, disabled and
    deleted actors are ignored.
- `Cmd_AddScriptPackage_Execute`: the old package gets the change flag, the
  new one the start flag, and it becomes the process's package at once.
  `Cmd_RemoveScriptPackage_Execute`: the "done" flag, then the process lets
  go and updates. The player is marked as AI-controlled.
- `TESPackage::Load` (package.cpp): the subrecords and their sizes,
  including the actions following POBA/POEA/POCA.
  `TESPackage::SetPackageType`: the type numbers and the sandbox flag
  meanings.
- `TESPackage::CalculateProcedureType` (package.cpp): the type → procedure
  mapping (Travel 0, Wander 1, Eat 5, Sleep 4, Sandbox 37, Patrol 38,
  Guard 41, Dialogue 10, Accompany 27, UseItemAt 28, Ambush 30,
  FleeNotCombat 32, UseWeapon 44, Follow 7/45/-1, Escort 8/9/-1, Find
  0/2/3/22/26).
- **The procedure step table** was read from FalloutNV.exe at 0x011a3ff0
  (49 pointers to rows of step codes ending on 54). For example: Travel
  [travel, done]; Sleep [travel, sleep, wander, done]; Sandbox [travel,
  sandbox, done].
- **The package type names** are the game's string table in FalloutNV.exe
  (Find … UseWeapon), which confirms the numbering.
- `HighProcess::UpdateActorStateWithOptions` (highprocess.cpp): a package
  other than Wander or Sandbox whose location reference is furniture walks
  the actor to its closest free marker and sits it. While the actor is
  sitting the travel step counts as done, and a failed path counts as
  arrived.
- Condition functions in `tesconditionfunctions.cpp`:
  - `GetCurrentAIPackage`: the type → number table (Travel 14, Sandbox 36 …),
    0 when there is no package.
  - `GetCurrentAIProcedure`: the step → number table.
  - `GetSitting`: sit states 1 → 1, 2/3 → 2, 4 → 3, 5 → 4.
  - `GetIsCurrentPackage`, `IsCurrentFurnitureRef` and
    `IsCurrentFurnitureObj` (the base object, or a form list holding it),
    `GetRestrained` and `GetSleeping`.
- `Cmd_SetRestrained_Execute`: restrained, and movement ended.
  `Cmd_Look_Execute`: the flag turns the body to the target; without it
  the target is a head-track target. `Cmd_StopLook_Execute` clears it.
- The SIT_SLEEP_STATE enum (`include/layout_support_rtti2_bgssaveloadgame.h`).

## Deliberate divergences (evident bugs in the original)

- **"Last month" wraps to 12** instead of 11 in `FindCurrentPackage`, so
  January never reaches back to December. It is also taken on every day of
  the month, not only on the first. Here the previous month counts only on
  the 1st, and January → December. A unit test covers both.
- **"Yesterday" for the date wraps to 30 when today is 0**, which never
  happens: days are 1-based. So on the 1st, the night of the last day of
  the previous month never matched. Here the previous month's last day
  counts.
- **The end of a timed must-complete package** subtracts 23 instead of 24
  when the span wraps. It then tests `hour >= end` without the start
  bound, so a 22:00–06:00 package could be replaced at 23:00. Here the end
  is start + duration − 24 and the package holds until then
  (`timed_must_complete_across_midnight`).
- **OnPackageDone for an open-ended timed package**: the original sets the
  flag at every evaluation while checking the time. Here it is sent once,
  when the hours are up.

## Not traced (and what was followed instead)

- **`TESPackage::IsPackageValidForActor`** (a virtual) and "once per day"
  (0x400) have no body in the decompilation. Every package is treated as
  valid and "once per day" is not enforced.
- **How a script package survives the periodic evaluation** is not traced.
  Followed instead (documented behaviour of AddScriptPackage/ResetAI): it
  stays until its procedure is done (or for good if it is open-ended),
  RemoveScriptPackage, ResetAI or another AddScriptPackage. EvaluatePackage
  keeps it.
- **EVP while seated.** The VCG01 stage 55 comment says "evp doesn't seem to
  get him out of the chair". The original's process reset was not traced
  far enough to reproduce that. Here a forced evaluation that picks another
  package stands the actor up through the exit animation.
- **Month lengths.** The game's table (`GetShortFromTable`) is data read by
  address and was not read. The usual month lengths are used; they only
  matter for the night after the last day of a month.
- **The GetCurrentAIProcedure sandbox sub-states** are two unnamed data
  tables. The sandbox step answers 45.
- **GetFurnitureMarkerID** answers the engine's seat slot, which is the
  marker's index in the furniture model. That this equals the game's marker
  id is not verified.
- **PKDD** is loaded raw; its field meanings are not named in the reference.
- **The heading at an XMarkerHeading destination.** The original turns the
  actor to the marker's heading. The marker comparison is against a pointer
  filled at run time (`DAT_011ca248`), so which base object it is could not
  be read; nothing is done.

## How it was tested

- **Unit tests** (components-tests):
  - `FalloutAI*`: 24 tests over schedules (spans within a day, across
    midnight, zero duration, day sets, month/date/day, the night after a
    scheduled day and after a month's last day), selection (empty list,
    order, a failing condition, conditions not asked outside the schedule,
    nothing applies, reached today), the hold rules and the procedure
    tables.
  - `Esm4LoadPack*`: 7 new tests (8-byte PKDT with 0xCD fill, schedule,
    16-byte target with PLD2, actions taking their own subrecords,
    wrong-size subrecords skipped without losing the place, idles and type
    data, an empty record).
  - `FalloutPackageCorpusTest` (3 tests over FalloutNV.esm): 4,163 records,
    the type counts the census gives, Doc's packages, schedules and targets.
- **Suites**: components-tests 2,009 passed, the 7 known
  `MiscToEulerAnglesZYXQuatTest` failures and the 1 `BhkScratch` skip (the
  baseline). openmw-tests: 653 passed.
- **Headless runs** (workspace `screenshots/fnv-packages-*`, each with
  `game.log`):
  - `fnv-packages-doc.txt` on `--mitchell-roam --script-console` (followcam
    on Doc, navlab tracer), 100 ms films. Doc's day as the opening drives
    it:
    - **Start**: only the unconditioned `VCG01DocMitchellFirstPosition`
      applies (the listing shows the other eight failing their
      GetStage/GetQuestCompleted conditions). It is a travel to `Chair01F`
      0x1059b0, the chair he is placed on: "takes seat slot 2 … (already on
      it)", then done ([start](doc-start-firstposition.jpg)).
    - **Stage 55**: its result script calls ResetAI. He is out of the chair
      at once (the original's quick exit; the film starts 6 frames later)
      and walks to `VCG01DocMarkerFaceTesterREF`. Stepping through the
      arrival at 100 ms shows him slowing and stopping, with no pop
      ([walk](doc-stage55-walk-to-tester.jpg),
      [arrival](doc-stage55-arrival-100ms.jpg)).
    - **Stage 80**: its result script calls `evp`, and he picks
      `VCG01DocMitchellTravelToExamSpot`, a travel to the armchair
      `SubChairDirtyF`. He walks there and sits through the existing
      furniture package, seated from about frame 2070 to the end of the
      leg ([walk and sit](doc-stage80-walk-and-sit.jpg),
      [sit-down at 100 ms](doc-stage80-sitdown-100ms.jpg)).
    - **Stage 200** completes VCG01 (and sets the hour to 8).
      GetQuestCompleted makes `VCG01DocMitchellSandbox` the choice. He
      stands up through the exit animation ("stood up … at the entry
      marker"), and his wander with furniture use starts
      ([sandbox](doc-quest-complete-sandbox.jpg)). He wandered but did not
      sit in these 30 s.
  - `fnv-packages-schedules.txt` on `--cell=GSProspectorSaloonInterior`:
    - The listings for Trudy, Ringo, Joe Cobb, Easy Pete and Sunny at 12:00,
      9:00, 12:30, 20:30, 23:00 and 03:00. Schedules switch as expected
      (Easy Pete's 8x4 chair, then his 12x2 eat; Trudy's 22x10 sleep still
      applies at 03:00; Ringo's 6x16 sandbox gives way to his 22x8 sleep).
      These actors are not in the scene there (disabled, or in other
      cells), so the listing is what shows it.
    - A settler in the room changed to his `GSSettler04SleepPackage22x8` by
      himself when the hour was set to 23. No `evp` was given; that is the
      hour-change evaluation. His sleep cell is another cell, so he stays
      (logged).
    - AddScriptPackage/RemoveScriptPackage on Trudy: the script package
      becomes current; `fnvevp` keeps it; after removal nothing in her list
      applies (her VFreeformGoodsprings variable 24 is 0), so she has none.
    - AddScriptPackage on the player is recorded (GetIsCurrentPackage
      answers it) and removed.
    - Sunny's `SunnyMeetPlayerDialoguePackage` reaches its talk step with
      the player as target.
  - `fnv-packages-saloon-sit.txt` on `--saloon-sit --script-console` with
    `OPENMW_FNV_SIT_SECONDS=10`: the furniture regression; see below.

## Furniture use, and what changes in the filmed scenes

- **What the original's rules choose** in the furniture milestones' scenes
  (those rigs start a new game and set no quest state):
  - **Doc in `GSDocMitchellHouse`**: before VCG01 stage 40 he runs
    `VCG01DocMitchellFirstPosition`, which keeps him seated in the bedside
    chair. Before, he ran his Sandbox from the start and roamed the house.
    His Sandbox applies only once VCG01 is completed
    (`GetQuestCompleted VCG01 == 1`). The `--mitchell-*` rigs, which film
    him roaming, therefore see him sit and stay. To film his furniture use
    there they need `fnvsetstage VCG01 200` first, as
    `fnv-packages-doc.txt` does.
  - **Joe Cobb in the saloon**: `GSPGSaloonSandboxPackage` asks
    `GetStageDone VMS16b 100` (the Powder Gangers won "Run Goodsprings
    Run"). At a new game none of his packages applies, so he stands.
    Ringo's saloon sandbox likewise asks `GetStageDone VMS16 100`. Trudy's
    bar, evening and sleep packages ask VFreeformGoodsprings variable 24.
- **The film**: with VMS16b stage 100 set by the test script, Joe Cobb runs
  his Sandbox and uses the saloon's furniture as before. He sat three times
  in 90 s of game time (two bar stools, one chair).
  - `tools/navtrace.py` on the per-frame trace: no off-floor episodes and no
    speed bursts.
  - The first sit-down (frames 270–432) and stand-up (1380–1530), stepped
    through at 100 ms, show a clean climb onto the stool and a clean
    stand-up along the exit animation
    ([sit-down](joe-saloon-sitdown-100ms.jpg),
    [stand-up](joe-saloon-standup-100ms.jpg)).
  - The instrument: frames every 100 ms of game time for 90 s; the tracer
    every frame. The third sit and the second stand-up were checked only
    in the trace, not frame by frame.

## Regression runs (`docs/plans/2026-11-28-round3-regression.sh packages`)

Each run was compared with `screenshots/fnv-round2-<run>/`: the console
answers, the quest and dialogue log lines (timestamps stripped), and the
shots pixel by pixel.

- **start60**: same. The quest list and every console answer are
  identical. The script census shows 2 more scripts compiled and 2 more
  quest instances: package conditions reading quest variables create them.
- **vcg01**: the same sequence of VCG01Intro lines and stages, but further
  along at the same frames:
  - The baseline is at stage 8 at frames 3000 and 4500; this run is at
    stages 15 and 36.
  - The intro's lines end when their voice ends, in real time. This run
    took 60 s of wall time for 4500 frames against the baseline's 15 s
    (load average about 9: the other agents' builds and games), so more
    lines finished per frame.
  - Doc's package there is FirstPosition (seated), and nothing in the
    dialogue path reads it. The order of lines and stages is identical up
    to where the baseline stops; the greeting and its window are the same
    in the shot (0.4% of pixels differ).
- **doc-talk**: the console answers are identical.
  - Shot 1 differs in 43% of its pixels: the same dialogue window and text,
    but the room is lit brighter.
  - 4 fewer quest-script runs over the same 209 frames.
  - Neither difference is explained, and nothing an AI package controls is
    in the frame. **Not checked further.**
- **saloon-talk**: same. The md5 of every `fnvtalk`, `fnvchoose`,
  `fnvchoices` and `fnvdialogue` answer is identical. The 130 differing
  log lines are timestamps written into the middle of other lines.
  Shot 1 differs in 3% of its pixels (lighting).
- **cast-saloon**: same log. The sunny shot differs in 5.3% of its pixels:
  the same people in the same places, with lighting differences.
- **conditions**: more items answered, as the spec asks. GetSleeping (14),
  GetCurrentAIPackage (23), GetCurrentAIProcedure (39), GetSitting (46),
  GetFurnitureMarkerID (75), GetIsCurrentPackage (6),
  IsCurrentFurnitureRef (2), IsCurrentFurnitureObj (51) and
  GetRestrained (1) left the unanswered list. The "first true" IDLE/INFO
  sweeps change accordingly. One more actor-value sheet is built.
- **saloon-trigger**: same. The quest list and answers are identical, and
  the three shots match up to lighting (4.2% / 0% / 0.2%).

## Measured performance

- The runtime's own cost, timed around `FalloutPackageRuntime::update` and
  logged with the 15 s census (`Fallout packages: N actors, … us/frame`):
  - In `--saloon-sit` (77 actors known, about 10 in the scene): 35 µs per
    frame on average over 5,405 frames, worst frame 1.7 ms.
  - 5,430 evaluations in 5,405 frames. Trudy has no applicable package, and
    an actor with none is evaluated at every update, as in the original
    (`HighProcess::EvaluatePackage`: "no package" passes the test every
    time).
- The Fallout scripts' per-frame figure rose in the regression logs (for
  example start60, 94 → 250 µs/frame). Those runs shared the machine with
  three other agents' builds and games, and the same logs show quest-script
  time alone rising 3×, so the figures are not comparable across these
  runs. The package runtime's own 35 µs is measured directly.

## Remaining deltas and follow-ups

- **Not supported yet** (each logged when it happens):
  - Walking through doors to a location in another cell.
  - Locations by object id or type, and linked references (XLKR is not
    loaded by any loader). This covers Patrol chains and linked-ref
    sandboxes.
  - The eating, sleeping and item-use steps.
  - Escort leading and the follow distance.
  - A Dialogue package starting the conversation.
  - Guard and Ambush reacting to intruders, UseWeapon and CastMagic (combat
    and detection are out of scope).
  - AlwaysRun and AlwaysSneak (AiTravel always walks).
  - Lock and unlock doors flags.
  - Begin/end idles and topics.
  - Head tracking (Look without its flag is recorded only).
- **Player packages**: AddScriptPackage on the player is recorded for
  GetIsCurrentPackage. The engine does not move the player or the camera by
  package (the opening's bed and get-up camera).
- **Actors outside the scene** choose when they enter it (their stats are
  built by scripts across the map). The original's low processes also move
  them through their schedules off-screen, and `FindMissedPackages` catches
  up what they missed; neither is reproduced.
- **Nothing is saved yet.** The runtime's state is one object with a reset.
- **Not verified**:
  - The stage 110/115 farewell (travel to the exit, then the conversation).
  - A creature's package.
  - Follow, Guard and Patrol in the engine (they were only reached through
    the census, the logs and the code, not filmed).
  - The doc-talk brightness difference.
