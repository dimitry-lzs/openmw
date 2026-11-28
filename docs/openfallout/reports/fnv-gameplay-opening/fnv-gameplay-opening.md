# FNV gameplay, round 3: AI packages, perks, character creation and world commands together (2026-11-28)

Four features were built side by side and are merged here. Each has its own
report:

- [AI packages: PACK selection, schedules, conditions, script packages, EVP](../fnv-packages/fnv-packages.md)
- [Perks, traits, tag skills and levelling](../fnv-perks/fnv-perks.md)
- [Character creation and level-up menus](../fnv-chargen/fnv-chargen.md)
- [World and actor commands, and the compiler's last gaps](../fnv-commands/fnv-commands.md)

This report covers what only shows once they are together: how they were
built, how they were joined, what the join had to fix, and the tests and
runs of the combined tree. The work is uncommitted on the local branch
`feature/fnv-gameplay-round3` (base `b7aecc1dae`: round 2 and the
conventions commit). Each feature's own diff is also kept as a patch in the
workspace (`docs/plans/2026-11-28-fnv-{packages,perks,chargen,commands}-worktree.patch`).

## What the four give together

- **The opening plays through character creation.** From a new game in
  Goodsprings, the game's own scripts open each menu with the original's
  calls, and set the next stage after each one closes:
  - the name menu at stage 10;
  - the race and sex menu at 36 (VCG01SCRIPT's `MenuMode 1036` block runs
    while it is open);
  - the Vigor Tester's SPECIAL menu at 60;
  - tag skills at 90 and traits at 102;
  - then the level-up menu after RewardXP.

  Tags, traits and the level-up are applied by the perks feature. Tagging
  Medicine raises it 23 → 38, the +15 tag bonus. The level-up offers 15
  points for Intelligence 9 and takes Black Widow for a female character.
  Doc's reaction to the tester now depends on the score ("Maybe them
  bullets done your brain some good" for Intelligence 9). It needed `abs`,
  which the commands feature added; before, he always gave the "standard
  score" line.
- **Doc Mitchell moves on his own packages.** He starts in the bedside
  chair (his FirstPosition package). Stage 55's `ResetAI` walks him to the
  tester, stage 80's `evp` to the exam armchair, and stage 200 makes his
  Sandbox package current.
- **The rest of Goodsprings follows the original's schedules.** A settler
  goes to his sleep package at 22:00 and the gecko hunters travel. Packages
  this engine cannot carry out yet log why: Easy Pete's noon Eat package,
  for one, is in another cell.
- **Fewer calls do nothing.** Script calls with no implementation in the
  first minute of a new game fall from 86 distinct names to 50.
  Conditions nobody answers fall from 1,355 items to 837 over the same
  sweeps, and the functions behind them from 58 to 46. Every base-game
  script and INFO result script now compiles.

![Character creation and level-up through the perks runtime: tag skills with the +15 bonus, traits, level-up skill points, the perk page](chargen-on-perks.jpg)

![Doc Mitchell's packages: FirstPosition in the bedside chair, ResetAI to the tester (stage 55), evp to the exam armchair (stage 80)](doc-packages.jpg)

## How it was built

- **The user's request (2026-11-28):** after approving round 2, pick
  targets for four Opus agents at medium effort, never guess how the
  original works (look it up in the decompilation project), and keep the
  project modular so nothing that worked breaks. Both rules are now in the
  repo conventions (`CLAUDE.md`, commit `b7aecc1dae`).
- **Targets:** the largest groups of calls still compiled to "no
  implementation", counted over FalloutNV.esm's scripts, stage results,
  INFO, PACK and TERM scripts:

  | Target | Calls, sites | Why |
  | --- | --- | --- |
  | AI packages | `evp` 2,012, `addscriptpackage` 958, `resetai` 429, `stoplook` 233, `setrestrained` 199 | Every NPC ran its first Wander or Sandbox package all day. The opening moves Doc on packages. |
  | Perks | `removeperk` 211, `addperk` 128, condition `HasPerk` (170 items unanswered) | `RewardXP` (903) raised the level and nothing followed |
  | Character creation | `GetPlayerName`, `ShowRaceMenu`, `SetTagSkills`, `ShowTraitMenu`, the tester | The opening stopped at stage 10 |
  | World commands | `playgroup` 520, `setdestroyed` 266, `placeatme` 263, `movetomarkerwithfade` 225, controls 288 | Most-called of the rest; 8 scripts and 38 INFO results did not compile |

- **Setup:**
  - a spec for each target (workspace `docs/specs/2026-11-28-fnv-{ai-packages,perks,chargen,world-commands}.md`);
  - a coordination plan with file ownership, opcode ranges and the
    integration contracts (`docs/plans/2026-11-28-round3-targets.md`);
  - a common brief that puts the two standing orders first
    (`docs/plans/2026-11-28-agent-brief-round3.md`);
  - a regression runner that replays round 2's thirteen verification runs
    against any tree (`docs/plans/2026-11-28-round3-regression.sh`). Each
    agent ran the runs its spec named and reported, run by run, "same" or
    why not.
- **The agents:**

  | Agent | Time |
  | --- | --- |
  | perks | 58 min |
  | commands | 67 min |
  | packages | 67 min |
  | chargen | 69 min |

## What the join had to fix

- **AddSPECIALPoints and AddTagSkills were registered twice.**
  - Perks registered them as a request queued for the menus. Chargen
    registered them as calls that open the menus, which is what the
    original does.
  - Both declared `opcodeAddSpecialPoints` in the same namespace, so the
    merged tree did not compile.
  - Chargen's versions are kept. Perks' registrations, opcodes and its
    request queue are removed.
- **The chargen menus now run on the perks runtime.**
  - The menus called everything through one adapter
    (`mwgui/falloutchargenservices.cpp`) with provisional bodies, including
    a scan of the PERK records of its own.
  - The adapter now calls `MWMechanics::FalloutPerks` for traits, level-up
    perks, ranks, tag skills and the pending level-up. The provisional scan
    is gone.
  - The level-up menu hands over each skill's new value; perks takes points
    spent. They are the same number, because a skill point raises a tagged
    skill by `iSkillPointsTagSkillMult`. FalloutNV.esm does not set it, so
    the executable's default of 1 holds (the chargen agent read it from the
    executable).
- **Tagging could fail against perks' fixed slots.**
  - The tag menu applied its choices skill by skill, tagging and untagging
    in skill order. Perks keeps tags in the class's four fixed slots, so a
    new tag could find no free slot when the skill it replaced came later
    in the order.
  - It now untags first, then tags.
- **Compiler warnings.** Five new missing-initialiser warnings in the
  chargen window are fixed. The two `explicitRef` warnings in
  `falloutextensions.cpp` were there before round 3.
- **Two test scripts assumed the provisional behaviour.**
  - `fnv-chargen-opening.txt` set Guns to 22 in the level-up. Guns is
    tagged at stage 90, so with perks it starts at 30 and 22 would lower
    it; it now raises it to 37, the same 7 points.
  - It also activated the tester a fixed 2,000 frames after stage 60. The
    tester needs objective 30, which Doc's stage-60 line shows when its
    voice file ends, in real time (9.6 s here). On a fast run the
    activation came first. It now activates once more later; the tester's
    script only acts at stage 60 with the objective shown.
- **The furniture rigs.**
  - Under the original's package rules, Doc's Sandbox package needs
    `GetQuestCompleted VCG01` and Joe Cobb's needs `GetStageDone VMS16b 100`.
    The rigs start a new game with neither, so Doc stayed in his bedside
    chair and Joe stood.
  - The rigs' console files now set those stages (`fnvsetstage VCG01 200`
    in the Doc rigs, `VMS16b 100` in the saloon rigs). Those scenarios
    pass `--script-console`.
  - A console file runs before the quests exist, so `fnvsetstage` there is
    now queued and carried out when the quests start, with a log line.
    Scripts are not affected; only the console command is.
  - `--mitchell-roam` keeps a new game's state, in a console file of its
    own (`scenarios/mitchell-roam.txt`): the packages test plays the
    opening's stages on it.

## Review of how the four meet

- **Shared engine files** got small, additive hunks; each feature's code is
  in files of its own. Edits outside the shared list:
  - `Player::activate` refuses a destroyed object. It asks the commands
    runtime, which answers false when no Fallout content is loaded.
  - `aiusefurniture` holds a seat for a Travel-to-furniture package and
    reports the sit state. Both are additions.
  - `aiwander` uses the corrected sandbox flag name. The packages agent
    found the two flag bits named the wrong way round. I checked it against
    the reference: `TESPackage::SandboxSetAllowIdleMarkers` clears or sets
    `0x08`, `SandboxSetAllowFurniture` `0x10`. No Goodsprings package sets
    either bit.
  - `manualref.cpp` can build references of 14 ESM4 record types, for
    PlaceAtMe.
  - `mwlua/uibindings.cpp` names the new GUI mode, because Lua's mode table
    throws on an unknown one.
- **The player-controls fix stays on the Fallout side.** The engine's
  "playerlooking" switch resets the player's rotation when turned off
  (Morrowind's behaviour). The commands runtime restores the rotation after
  toggling it, so Morrowind's own path is unchanged.
- **Behaviour of earlier features that changed, on purpose:**
  - `PlayerREF` now resolves to FormId 0x14, as in the original. Its 47
    call sites compiled to an unknown call answering 0 before. With it,
    the requester id of the movement tutorials' messages is 0x14.
  - The player's sex and race in conditions now come from the chargen
    runtime; before, from the Morrowind template record. Both are male at
    the start.
  - NPCs now run the package the original's rules choose, not the first
    Wander or Sandbox one. That moves actors in several runs below.
- **Not reviewed line by line.** As in rounds 1 and 2, this review covered
  the joins and the behaviour rules; a full pre-merge review of the
  features is owed before `master`.

## How it was tested

### Unit tests

On the combined tree, with `OPENFALLOUT_DATA_DIR` set:

- `components-tests`: 2,057 pass; the 7 known
  `MiscToEulerAnglesZYXQuatTest` failures; `BhkScratch` skipped as before.
  (Round 2: 1,975 pass.)
- `openmw-tests`: 672 of 672 pass. (Round 2: 653.)

### Regression: round 2's thirteen runs on the combined tree

`docs/plans/2026-11-28-round3-regression.sh integration`, compared with
`screenshots/fnv-round2-<run>/`: the shots pixel by pixel (share of pixels
differing by more than 24 levels), and the game-state lines of the logs
(stages, dialogue, inventory, enables, conditions) with timestamps removed.
Output in `screenshots/fnv-r3-integration-regress-<run>/`.

| Run | Result |
| --- | --- |
| start60 | Same: shot 0.01%, same stages and enables. Missing calls 86 → 50 distinct. |
| vcg01 | Differs as intended. Doc's chain reaches stage 10 and the name menu opens over the dialogue the test forces (`2-greeting` 44%). Stage times differ: voice lines end in real time. |
| saloon-talk | Same: all 7 shots 0.00%. |
| doc-talk | Same: shots 0.71 / 0.39 / 0.00%. "L38TimerQuest: stopped" is missing; the unchanged round-2 binary gives the same, so it is timing (perks report). |
| messages-opening | Same stages; shots 1-7 0.00%. Shot 8 1.4%: one more of Doc's lines finished before the quit (real-time voice). VOVFiendEncountersScript enables different fiends (GetRandomPercent), as it does from run to run. |
| messages-trap | Same log lines; shots 2.2-2.5%: a Goodsprings actor now stands on the rocks above the trap. The log shows the gecko hunters on their Travel package and settlers sandboxing nearby. |
| inventory | Same inventories; conditions now answered that were not (HasPerk, GetIsCurrentPackage, GetCurrentAIPackage). Shot 1 3.0% brighter (below). |
| inventory-vcg01 | Same item changes; shot 1 2.9% brighter (below). |
| cast-saloon | Settler 0.00%. Sunny 7%: same pose, brighter, within the run-to-run spread round 2 recorded for her. |
| factions | Same relations and reputations; unanswered HasPerk and package functions gone. Shot 13% brighter (below). |
| conditions | More answered: Doc's IDLE lists true 139 → 170, PACK 387 → 390, Sunny's INFOs 959 → 961, Doc's INFOs unchanged at 1,042. Unanswered items 1,355 → 837, functions 58 → 46. A few functions show 1 more unanswered item each (IsMoving, GetDisposition, IsWeaponOut, GetIsUsedItemType): items before them now answer, so evaluation reaches them. |
| menumode | Same: 5 Stimpaks. Shot 1 31% brighter (below). |
| saloon-trigger | Same: the trigger enables Trudy and Joe Cobb. Shot 1 14% brighter (below). |

**The brighter first shots are not from round 3.** The first frames in
Doc's house come out brighter in some runs, by different amounts. The perks
agent reran the unchanged round-2 binary while other games were running:
its `doc-talk` first shot has a mean brightness of 48.0 against the
baseline's 22.5, the same as the packages branch's. The combined tree's
runs fall between (29 to 44). By frame 140 the shots agree again. So early
headless frames depend on machine load whatever the code. The cause is not
found; it is listed below.

### Each feature's own runs on the combined tree

`docs/plans/2026-11-28-round3-integration-runs.sh`, into
`screenshots/fnv-r3-integration-<name>/`:

| Run | What it shows |
| --- | --- |
| chargen-opening | The whole chargen flow above, on the perks runtime, menus driven through the console. |
| chargen-menus | Every menu at fixed frames; the composite above is from it. |
| chargen-docreaction | Doc's reaction INFO `02104be0` picked with `nDocReaction` 2 (Intelligence 9). |
| perks-goodsprings | Swift Learner 100 → 110 XP; level 2 pending with 13 points and a perk (Intelligence 5); tagging; the agent's run reproduced. |
| perks-saloon | Trudy's and Sunny's greetings unchanged with Wild Wasteland held. |
| commands-opening | Player controls at stage 0 (movement, Pip-Boy, fighting off) and after 55 (on), as the stages' lines say. |
| commands-placeatme | Three references placed with their bases resolved; the explosion refused with its reason. |
| packages-doc | FirstPosition, then ResetAI to the tester, evp to the exam armchair, stage 200 to the Sandbox, as the packages report filmed. |
| packages-schedules | A settler moves to his 22:00 sleep package on the hour, with no evp. |
| packages-saloon-sit | Joe Cobb sits 3 times. |
| rig-saloon-sit | The `--saloon-sit` rig on its own: VMS16b 100 queued at launch, Joe picks his Sandbox and sits and stands repeatedly. |
| rig-mitchell-rechair (3 min) | VCG01 200 queued at launch, Doc moves to his Sandbox. No sit in three minutes, and none either on a round-2-equivalent tree (the chargen build, whose AI is round 2's): the bedside chair's slot-2 entry has no navmesh within 40 units. This rig has not produced a sit since before round 3 (below). |

## Measured performance

| What | Cost |
| --- | --- |
| Fallout script runtime, first minute of a new game in Goodsprings (start60, alone; `screenshots/fnv-r3-integration-start60-alone{,2}/`) | 133 and 134 µs a frame in two runs (3,590 frames), of which the packages runtime 18 and 20 µs (worst frame 224 and 248 µs). Round 2 measured 94 µs. The work is the same (77,248 blocks run against 77,236), so round 3 costs about 40 µs a frame more, 0.8% of a 60 fps frame. The machine was not fully idle (load 2.7-3.3). |
| Packages runtime, per the packages report | 35 µs a frame on average, worst 1.7 ms, measured with other agents running. |
| Condition sweeps | 47,871 lists. The combined run was 1.9 µs a list, with a second game running; not comparable with round 2's 0.92. |
| Opening a chargen menu | About 85 ms from request to window, including the provisional PERK scan the join removed (chargen report). Not re-measured. |

## Known remaining deltas and follow-ups

- **Real time leaks into stepped runs.** Spoken lines end when their voice
  file ends, in real time, while a stepped run fixes the game time of each
  frame. So the opening's stage times differ from run to run, and a test
  that waits a fixed number of frames for a line can race it. Counting a
  line's length in game time would make these runs repeatable without
  changing normal play.
- **Early headless frames vary in brightness with machine load**, on the
  round-2 binary too. Cause not found.
- **`--mitchell-rechair` has not produced a sit since before round 3.**
  The bedside chair's slot-2 entry has no navmesh within 40 units, so Doc
  skips it and walks to far chairs, and the rig moves him back. Same on a
  round-2-equivalent tree; the August runs predate the furniture changes of
  the NPC-fidelity milestone.
- **Mesh animations are not played.** PlayGroup on activators and
  SetOpenState on doors change state but move nothing. The engine does not
  play a mesh's own NiControllerManager sequences. This is the main gap the
  commands report leaves.
- **Not yet done:**
  - Packages: cross-cell travel, linked references (no XLKR loader),
    eating, sleeping and item use, Dialogue packages starting a
    conversation (the stage-115 farewell), combat types.
  - The player's script packages (the opening's bed camera) are only
    recorded.
  - Perk entry points: about 50 used ones have no consumer yet (combat,
    VATS, barter); abilities wait for magic.
  - PlayIdle refuses a seated actor, so Doc's mirror hand-over does not
    play.
  - No face editor: the player is not drawn as an FNV NPC.
- **Not wired yet:**
  - The packages' sandbox idles do not call the commands' animation entry
    point.
  - The packages do not read SetPlayerTeammate.
- **Combat, magic, image-space modifiers, the Pip-Boy and save/load** are
  the next areas by count.
- **Before `master`**: a full pre-merge review of the round-1, round-2 and
  round-3 features, and the ROADMAP update in the same merge.
