# FNV gameplay foundations: quests, actor values and conditions together (2026-11-28)

Three features were built side by side and are merged here. Each has its own
report:

- [Quests: stages, objectives and stage result scripts](../fnv-quests/fnv-quests.md)
- [Actor values and character progression](../fnv-actor-values/fnv-actor-values.md)
- [Conditions (CTDA): function table, reader, evaluator](../fnv-conditions/fnv-conditions.md)

This report covers what only shows once they are together: how they were
built, how they were joined, the review of the agents' work, and the tests and
in-engine runs of the combined tree. The work sits uncommitted on the local
branch `feature/fnv-gameplay-foundations` (base `b7e29963b4`, the tip of
`feature/fnv-creatures`), as the conventions require until the reports are
approved. Each feature's own diff is also kept as a patch in the workspace
(`docs/plans/2026-11-28-fnv-{quests,actor-values,conditions}-worktree.patch`).

## How it was built

- **The user's request (2026-11-28):** pick the next two or three targets,
  give the bulk of the work to up to three Opus agents at medium effort, and
  take the original game's behaviour from the decompilation project instead of
  guessing it, writing our own code that does the same thing.
- **Targets:** the scripting milestone's own work order (quest state and
  objectives are the largest batch of calls that did nothing), the roadmap's
  empty "Gameplay systems" area, and conditions, which dialogue, AI packages,
  idles and quests all decide through.
- **Setup:**
  - A spec for each target (workspace `docs/specs/2026-11-28-fnv-*.md`).
  - A coordination plan saying which files each agent owns, the opcode ranges
    and the query interfaces the integration would call
    (`docs/plans/2026-11-28-parallel-targets.md`).
  - A common brief (`docs/plans/2026-11-28-agent-brief-common.md`).
  - Each agent had its own git worktree, build directory, game config and user
    data, so all three could build and run the game headlessly at the same time.
    The build trees share the compiler cache: the second and third built in
    2 min 20 s against 7 min 30 s for the first.
- **The agents:**
  - Quests: 42 min, then a 16 min follow-up on the side effects of quest
    scripts running.
  - Actor values: 55 min.
  - Conditions: 51 min.

  All three read the reference for behaviour and list in their reports which
  facts came from which function.

## Review of the agents' work

The rules each agent took from the original were checked against the
reference before merging:

- **Quests.** `SetStage` follows `TESQuest::SetStageDone`,
  `TESQuestStage::SetDone` and `TESQuestStageItem::SetDone`:
  - only an existing stage can be set;
  - setting one starts the quest unless it is completed and does not allow
    repeated stages;
  - the current stage only rises;
  - every log entry of the stage runs in file order, each gated by its own
    conditions on the player and by its own "already happened" mark;
  - the result script runs on the player.
- **Conditions.** The list evaluator follows `TESCondition::IsTrue`: OR binds
  tighter than AND, a group that is already true stops evaluating, and a
  disposition failure is kept unless a definite failure overrides it. Two
  differences remain:
  - The engine stops at a definite failure even after an earlier disposition
    failure; the original keeps evaluating. The result is the same. Only the
    side effects of evaluating the later items differ, such as random-number
    draws.
  - The agent's deliberate divergence: a *true* OR group after a disposition
    failure counts as a definite failure in the original but not a single true
    item does. The agent took this for a bug. It only matters for dialogue's
    disposition-failure responses, and `GetDisposition` is used by 15 of the
    game's 68,005 conditions.
- **Actor values.** The player's starting values agree with the game as
  players know it: all-5 SPECIAL gives every skill 15, action points 80,
  carry weight 200, health 200 at level 1, and 5 more per level.
- **A problem the review found.** Quest scripts now run from the first frame,
  and calls with no implementation answer 0.
  - `VOVFiendEncountersScript` tests the hour with `GetCurrentTime`, which
    answered 0, so the script believed it was midnight and enabled the
    night-time Fiend encounters near Vegas at the start of every game.
  - The quests agent was sent back to census the calls the start-of-game quest
    scripts branch on and to implement the ones the engine can answer. It
    implemented `GetCurrentTime`, `GetDayOfWeek`, `IsInInterior`,
    `GetInWorldspace`, `GetInSameCell`, `GetGlobalValue`, `IsInCombat` and
    `GetButtonPressed`.
  - It also made the calendar globals the engine's clock, and started a new
    game at FalloutNV.esm's own date (12:00, 18 September 2281).
  - It then traced every Enable, Disable and SetStage of the first 60 s to the
    script and branch that did it (quests report, "Side effects of running
    quest scripts").
  - One difference was left for this integration; see below.

## What the integration did

- **Merging.** The three diffs met in 16 places. All but one were additions to
  the same lists (build files, opcode constants, function registration, the
  store tuple, the debug commands, the changelog) and keep every side. In the
  one real overlap, the quests and conditions agents had both made
  `FalloutScripts::findReference` find placed creatures (`ACRE`); the two
  fixes were identical and one was kept.
- **Conditions answered by the other two** (`falloutconditionsintegration.cpp`):
  - Quest functions: `GetStage`, `GetStageDone`, `GetQuestRunning`,
    `GetQuestCompleted`, `GetObjectiveDisplayed`, `GetObjectiveCompleted`.
  - Actor value functions: `GetActorValue`, `GetBaseActorValue`,
    `GetPermanentActorValue`, `GetLevel`, `GetHealthPercentage`.
  - `GetActorValue` on a disabled actor answers from its record, as
    `GetActorValueConditionFunction` does.
  - `GetHealthPercentage` is current health over *base* health, 1 when the
    base is 0, as `Actor::GetHealthPercentage` computes it. The conditions
    agent's note had it over permanent health.
- **Quest stage entries evaluate their conditions.** The quest loader now
  reads `CTDA` with the shared `ESM4::Condition` reader, which adjusts FormIds
  to the load order and takes the 20-byte form. A stage entry's conditions are
  tested with the player as subject and no target, as
  `TESQuestStageItem::SetDone` tests them. The log now says, for each entry,
  whether its conditions held.
- **One version of each shared query.** The conditions table's
  `GetCurrentTime`, `GetInSameCell`, `IsInCombat`, `IsInInterior` and
  `GetInWorldspace` now call the quests agent's `FalloutQueries`. For
  `IsInCombat` that changes the player's answer: the player has no AI
  sequence, so the question is whether anyone fights them. `GetDayOfWeek`
  (condition 170) was added the same way.
- **The tutorial difference the quests agent left.** `VCGTutorialSCRIPT` set
  the "hurt", "crippled" and "broken weapon" tutorial stages (200, 210, 218)
  in the first second of every game:
  - `getav <limb>Condition` now answers 100 from actor values.
  - `GetHealthPercentage` and `GetWeaponHealthPerc` are new script functions.
    The second answers 100 for an actor holding no weapon, as
    `GetWeaponHealthPercConditionFunction` does; nothing in this engine equips
    an FNV weapon yet.

## How it was tested

### Unit tests

Run on the combined tree with `OPENFALLOUT_DATA_DIR` set, so the corpus tests
read FalloutNV.esm:

- `components-tests`: 1,877 run, 1,869 pass. The 7 failures are the known
  `MiscToEulerAnglesZYXQuatTest` ones, and `BhkScratch.dump_real_files` is
  skipped as before.
- `openmw-tests`: 624 run, 624 pass.

### In the engine, headless

Six runs on the final build, with the shots looked at one by one. The logs and
shots are in the workspace, `screenshots/fnv-foundations-*`.

| Run | Test script | What it shows |
| --- | --- | --- |
| `start60` | `fnv-quests-start60.txt`, Goodsprings, 60 s at 1/60 s | The first minute of a new game. The quest scripts change only ten random-encounter actors (disabled by the VEFR02 quests' patch block, as the original does) and ControlRumble's stage 0. No CGTutorial stage is set; before the integration, stages 200, 210 and 218 were. |
| `vcg01` | `fnv-quests-vcg01.txt`, Goodsprings | Setting VCG00 to stage 0 runs its result script: McMurphy and Jessup are disabled, the hour is set to 23:00, the player is moved into Doc Mitchell's house. The game's own scripts then take VCG00 to 100 and VCG01 to 3 on their timers. Stages 55 and 60, set from the console, put the objective notices on screen. Setting VCG01 to 55 sets CGTutorial 2, whose two conditioned entries now decide: "log entry 0: its conditions hold" (the PC movement messages), "log entry 1 not run: its conditions do not hold" (the Xbox one). |
| `conditions` | `fnv-foundations-conditions.txt`, Doc Mitchell's house | Doc's "I expect you'll be wanting to go outside" greeting: `GetIsID` and `GetScriptVariable` hold, and `GetQuestCompleted VCG01` is now answered by quest state (0, so the greeting is false). Sweeps evaluate every INFO, IDLE and PACK against Doc and Sunny. Afterwards no quest or actor value function is in the unanswered list. |
| `av` | `fnv-actor-values-goodsprings.txt`, Doc Mitchell's house | The player at level 1: action points 80, carry weight 200, health 200. Doc and Sunny's values, the modifier layers through Damage/Restore/Mod/ForceAV, and RewardXP levelling the player. |
| `victor` | `fnv-actor-values-victor.txt`, Goodsprings | Victor's and a bighorner's values; Victor in front of his shack. |
| `saloon` | `fnv-quests-saloon.txt`, `--saloon-trigger` | The scripting milestone's scene still works: `GSSaloonExitTriggerScript` enables Trudy, Joe Cobb and the trigger reference, and disables itself. |

![The opening quests: before, after VCG00 stage 0, and the objective notices](opening-quests.jpg)

![The saloon exit trigger: before and after](saloon-trigger.jpg)

The notices use the engine's Morrowind message box until there is an FNV HUD.

## Measured performance

| What | Cost |
| --- | --- |
| Fallout script runtime, first minute of a new game in Goodsprings | 124 µs a frame (3,590 frames), of which quest scripts 42 µs. 172 quest instances, 84 reference instances. Before quest scripts ran only while their quest runs, the scripting milestone measured 48 µs for 85 instances. |
| Condition lists, whole-ESM sweeps against Doc and Sunny | 47,855 lists, 1.1 µs a list on average. The first time a list names a reference in a cell nobody has visited, that cell's references are loaded; that is why PACK lists cost more in the sweep (6.6 µs). |
| Actor values, building an actor's values | 0.1 to 0.16 µs an actor; nothing runs per frame unless a script asks. |

## Known remaining deltas and follow-ups

- **Nothing but quest stages calls the conditions evaluator yet.** Dialogue,
  AI package choice and idle choice are its callers to come, and dialogue is
  the natural next target: 59,664 of the game's conditions are on `INFO`
  records.
- **Calls still answered by no one.**
  - Conditions answer 93.4% of the game's conditions by use. The largest gaps
    are `GetReputationThreshold` (2,012 items in the Doc/Sunny sweep), `GetItemCount`
    (inventory), `GetHitLocation`, `HasPerk`, `GetEquipped`, `GetTalkedToPC`
    and `GetGroupMemberCount`.
  - In running scripts, the most-executed calls with no implementation in the
    first minute are `playgroup`, `resurrect`, `addscriptpackage`, `evp`,
    `showmessage`, `removeperk`, `placeatme`, `getreputationthreshold` and
    `additem`.
- **Quest scripts now run everywhere**, about 170 of them from the first
  frame. The first 60 s were traced; nothing after that was. A call that is
  still a no-op can still send a script down a wrong branch later. The runtime
  logs every Enable, Disable and SetStage with the script that did it, which is
  where to look.
- **The new game's date changed.** It used to be the engine template's 8:00 on
  day 1; it is now FalloutNV.esm's 12:00 on 18 September 2281. Every scenario
  starts in noon light, and shots taken before today are not comparable
  frame for frame.
- **No save/load.** Quest state, actor values and script variables are all
  rebuilt from the files at each launch.
- **No level-up menu, no FNV inventory or equipment.** Health 0 does not kill
  (`CreatureStats` keeps its placeholder vitals).
- **Not reviewed line by line.** The integration was reviewed for the
  behaviour rules above and for how the pieces meet. A full pre-merge review
  of the three features, and of the two commits already on the branch
  (`64ab958cc6`, `a2298ea86a`), is still owed before anything reaches
  `master`.
