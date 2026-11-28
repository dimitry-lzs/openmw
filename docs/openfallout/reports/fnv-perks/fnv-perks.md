# FNV perks, traits, tag skills and levelling (2026-11-28)

Round 3, perks target. Branch `feature/fnv-perks` (base `b7aecc1dae`),
uncommitted in the worktree `wt-perks`. Spec: workspace
`docs/specs/2026-11-28-fnv-perks.md`.

## What was missing

- `ESM4::Perk` kept the name and description only (for dialogue's
  "[Black Widow]" checks): no flags, level, ranks, requirements or entries.
- No actor held perks. `RemovePerk` (211 call sites), `AddPerk` (128),
  `HasPerk` (49) compiled to "no implementation"; the condition `HasPerk`
  (306 items in the ESM, 170 unanswered in the round-1 Doc/Sunny sweep) was
  always false, so no INFO needing a perk could pass.
- Tag skills came from the class only: `SetPlayerTagSkill` (23),
  `IsPlayerTagSkill` (23 + 0 condition items in INFOs, see the census),
  `AddTagSkills` (1), `AddSPECIALPoints` (10) did nothing.
- `RewardXP` (902 sites) raised the level and logged "the level-up menu is
  not there yet": no skill points, no perk, no pending level-up, no perk
  effect on the XP.

Census: [2026-11-28-fnv-perks-census.txt](2026-11-28-fnv-perks-census.txt)
(workspace `tools/fnv-perks-census.py`, new). 176 PERK records: 10 traits
(all playable), 101 playable, 5 hidden, 104 with a level above 0, 16 with no
entry; ranks 1 (161), 2 (6), 3 (8), 10 (Intense Training). 212 entries: 143
entry point, 49 ability, 20 quest stage; every entry has priority 0. 53 of
the 74 entry points are used, with four functions: Multiply Value (96), Set
Value (28), Add Value (14), Add Activate Choice (5). Requirements use
`GetPermanentActorValue` (99 items), `GetIsSex` (6), `HasPerk` (1),
`GetLevel` (1). No NPC_ or CREA record lists perks (no PRKR).

## How it was implemented

### Loader (`components/esm4/loadperk.*`)

- `ESM4::Perk`: EDID, FULL, DESC, ICON, the requirement CTDAs, DATA (trait,
  level, ranks, playable, hidden; the 3- and 4-byte forms keep the later
  fields at their defaults: ranks 1, playable, not hidden), and every entry
  (`ESM4::PerkEntry`): PRKE type/rank/priority, quest + stage, ability, or
  entry point + function + tab count; PRKC selects the tab of the CTDAs after
  it; EPFT (1 one value, 2 two values, 3 levelled list, 4 activate choice),
  EPFD, EPF2 (choice label), EPF3 (choice flags), the choice's script.
- Entries are kept in the game's order: rank, then priority (highest first),
  then type; an entry equal to one already there goes in front of it.
- Malformed data stops the record where the game's loader returns false (a
  DATA of the wrong size, an unknown entry type, function data before
  EPFT); what was read before stays and `mLoadFailed` is set. A CTDA for a
  tab past the entry's count is dropped (the game would write outside its
  array: a deliberate divergence from an evident bug). The whole ESM loads
  with no failure (corpus test).
- Dialogue's use of the name is unchanged.

### Engine-free logic (`components/falloutperk/`)

- `entrypoints.*`: the 74 entry points with their tab lists and function
  type, the ten functions and how each changes a value, with the original's
  argument check (an entry point of the function's kind; data, when present,
  of the type the function reads).
- `perkset.*`: one actor's perks with their ranks (newest first) and, per
  entry point, the entries in effect in the order they apply (priority
  highest first, then rank lowest first, later-added first among equals).
  Only the held rank's entries are in effect: rank r+1 holds the entries of
  rank r; raising 1 to 2 takes rank-0 entries out and puts rank-1 entries
  in; removing takes every entry out. `evaluateValueEntryPoint` runs a value
  through the entries whose tabs hold, each on the value the previous left.
- `progression.*`: the level-up and trait menus' eligibility rule, perk
  levels, skill points per level, the XP reward rounding and cap, the four
  tag slots, and the settings (`iLevelsPerPerk`, `iTraitMenuMaxNumTraits`,
  `bHideUnavailablePerks`).

### Runtime (`apps/openmw/mwmechanics/falloutperks.*`)

`MWMechanics::FalloutPerks`, one object reset from `FalloutScripts::clear`:

- Ranks for the player (own list and companion list). Anyone else has
  none: AddPerk does nothing and HasPerk is 0, as in the original.
- Adding/removing carries out what entries do: quest entries set their
  stage through the quests runtime (`FalloutQuests::setStage`); ability
  entries are recorded (`getAbilities`) and logged - **the magic system that
  would cast them does not exist yet**; entry point entries go in and out of
  the lists.
- Eligibility lists for the two menus, each perk with listed/available and
  why not (the failing requirement item and its value).
- `applyEntryPoint(entryPoint, owner, value, filters)`: tab 0 on the owner,
  tab i on filter i; every tab's conditions through `FalloutConditions`.
- Tag skills: the player's class's four slots, read from the player record's
  CLAS; changes are pushed into the actor value sheet
  (`Sheet::setTagSkill`, a new narrow setter) so the skill derives with the
  tag bonus (fAVDTagSkillBonus, 15 in FalloutNV.esm).
- Levelling: a queue of pending level-ups fed by RewardXP; skill points are
  worked out when asked (as the menu does when it opens) from the permanent
  Intelligence and Adjust Gained Skill Points; `completeLevelUp` spends
  points and takes the perk (checked against the list).
- `AddSPECIALPoints` / `AddTagSkills` open the character menu in the
  original; here they queue a `CharGenRequest` for the menus (chargen
  target) to take.

### Entry points wired

| Entry point | Where | Notes |
| --- | --- | --- |
| 9 Adjust Experience Points | `FalloutActorValues::rewardExperience` | Swift Learner x1.1 shown in the run |
| 10 Adjust Gained Skill Points | pending level-up skill points | Educated +2 (unit test) |
| 22 Get Max Carry Weight | `FalloutPerks::getMaxCarryWeight` | no FNV perk uses it; nothing in the engine reads carry weight yet |

Left (evaluated by `applyEntryPoint` if asked, no consumer yet): the combat
and VATS ones (0-8, 34-40, 43, 52-60, 67-68, 72-73), Adjust Book Skill
Points (no books), Modify Recovered Health, chems and addiction (23-25, 44),
disposition/attack/assist (14-16), Calculate Buy Price (no barter),
karma (18-19), terminals and locks (20, 30, 32, 45), Add Leveled List On
Death (21, a levelled-list function), Activate (27, activate choices), the
"Has ..." switches (29, 33, 46-48, 51, 61-66, 69-71), detection (31, 49-50),
movement (42, 54), Mysterious Stranger, Miss Fortune.

### Hooks into existing features (shared files)

- `falloutactorvalues.cpp`: `rewardExperience` takes the amount through
  `FalloutPerks::rewardedExperience` (Adjust Experience Points, ceil, no XP
  at iMaxCharacterLevel, never past its total) and calls
  `FalloutPerks::onPlayerLevelUp(level)` for each level; the log line no
  longer says "the level-up menu is not there yet" (see regressions).
- `components/falloutav/sheet.*`: `Sheet::setTagSkill(code, tagged)`.
- `falloutscripts.cpp`: the reset in `clear()`.
- `falloutconditions.{hpp,cpp}`: `ConditionAnswerer::Perks`; entries 449
  HasPerk, 462 IsPlayerTagSkill (`falloutconditionsperks.cpp`).
- Opcodes: segment 3 `0x22a00`-`0x22a05` (AddPerk, RemovePerk, HasPerk with
  the optional companion flag), segment 5 `0x3000a00`-`0x3000a07`
  (SetPlayerTagSkill, IsPlayerTagSkill, AddSPECIALPoints, AddTagSkills),
  console `0x3000480`-`0x3000485`. Registrations in
  `components/compiler/falloutperkextensions.cpp`, opcodes in
  `apps/openmw/mwscript/falloutperkextensions.cpp`.
- CMake lists, `falloutextensions.cpp` (both), `falloutdebugextensions.cpp`,
  `extensions0.cpp`: one line each.

### Console (`--script-console`)

`fnvperks <ref>`, `fnvperkchoices <levelup|trait>`,
`fnvperkcall <ref> <add|remove|setrank|addcompanion|removecompanion> <perk> <n>`,
`fnvperkentry <ref> <entry point> <value>`,
`fnvlevelup show - 0` / `fnvlevelup <perk|-> <skill|-> <points>`,
`fnvtagskill <skill> <0|1>`.

## Facts from the reference

`/Volumes/Storage/Developer/fnv_decomp`, branch `macos-apple-silicon`, and
the executable `FalloutNV.exe` 1.4.0.525 (read, not run):

- PERK layout and load rules: `BGSPerk::LoadForm` (DATA 3/4/5 bytes and
  their defaults, PRKE of exactly 3 bytes, unknown type fails),
  `BGSEntryPointPerkEntry::Load` (DATA 3 bytes, PRKC, CTDA per tab, EPFT 1
  byte, EPFD/EPF2/EPF3/script only after EPFT), `BGSQuestPerkEntry::Load` (8
  bytes), `BGSAbilityPerkEntry::Load` (4 bytes), `CreatePerkEntry` (types
  0-2), `BGSEntryPointFunctionData::CreateFunctionDataOfType` (data types
  1-4) - `src/fallout_shared/bgsperk.cpp`,
  `src/staging/blk_005e0000_od.cpp`.
- Entry order in a perk: `ComparePerkEntries` and the list's sorted insert
  (`bgsperk.cpp`); order in an actor's entry point list:
  `BGSPerk_PerkEntryPrioritySortFunction` (priority desc, rank asc).
- Rank changes: `PlayerCharacter::AddPerk` (`playercharacter.cpp`,
  0x00963790) and `PerkOperations::UpdateEntries` (0x005eb6a0, entries of
  rank+1 == old removed, == new applied); `RemovePerk` (0x00963900) and
  `PerkOperations::RemoveEntries` (every entry removed);
  `PlayerCharacter::GetPerkRank` (0x009639e0). Entry effects:
  `BGSQuestPerkEntry::ApplyEntryPointEffect` (SetStageDone),
  `BGSAbilityPerkEntry::Apply/RemoveEntryPointEffect` (add/remove spell).
- Non-player actors hold no perks: the Actor/Character/Creature vtables in
  the executable point AddPerk, RemovePerk, AddPerkEntry and RemovePerkEntry
  at empty stubs (0x008d05e0, 0x008d0600) and GetPerkRank and
  GetPerkEntriesForEntryPoint at functions returning 0 (0x008d0300,
  0x0050fbe0) (RTTI type descriptors `.?AVActor@@`, `.?AVCharacter@@`,
  `.?AVCreature@@`, slots 0x126-0x12b).
- Entry point evaluation: `ApplyPerkModifiers` / `BGSEntryPoint::HandleEntryPoint`
  (0x005e58f0, `src/fallout/interface/fovatseffectmanager.cpp`): fewer than
  74, teammates read the player's companion list, every filter and argument
  non-null or nothing applies, each entry's `CheckConditionFilters`
  (`bgsperk.cpp`: tab count equals filter count, tab i on filter i), then
  `BGSEntryPointFunction::ApplyFunction`.
- The entry point table (names, tab lists, function type) is filled at start
  by a static initialiser, so it was read from the executable's code: the
  writes into 0x01196ee0..0x011973a0 and the eight tab lists they copy from
  0x01196e94..0x01196edc. Function table at 0x01197388 ("Null Function",
  "Set Value", ...), argument counts by type at 0x01197400 (1, 1, 2, 0).
- Functions: `SetValueFunction`, `AddValueFunction`,
  `MultiplyValueFunction` (data type 1), `AddRangeToValueFunction` (type 2,
  random between the two), `AddActorValueMultFunction` (0x005e5df0; the
  executable reads value 1 as the multiplier and value 2, truncated, as the
  actor value, whose value is taken as a whole number),
  `AbsoluteValueFunction`, `NegativeAbsoluteValueFunction`,
  `CheckFunctionArguments` (0x005e5b80) - `bgsentrypointfunction.cpp`.
- Eligibility: `LevelUpMenu::Create` (0x00784c80) and `TraitMenu::Create`
  (`levelupmenu.cpp`, `traitmenu.cpp`): level > 0, rank < ranks, trait flag,
  `IsPerkAttainable` (GetIsSex items, the function's answer alone),
  `CheckPlayerConditions` (playable and the GetIsSex items in full),
  `bHideUnavailablePerks`; available = `BGSPerk::IsPerkAvailable` (the whole
  condition list on the player) and level <= the player's. Menu order
  `LevelUpMenu::SortPerksFunc`, `Trait_CompareForSorting` (level, then
  name). A perk is offered only when the level is a multiple of
  `iLevelsPerPerk`.
- Settings defaults from `src/generated/global_object_initializers*.cpp`:
  iLevelsPerPerk 2, iTraitMenuMaxNumTraits 3 (FalloutNV.esm: 2),
  iMaxCharacterLevel 20 (ESM: 30), bHideUnavailablePerks 0.
- Skill points: `GamePlayFormulas::GetLevelUpSkillPoints` (0x00648bc0 /
  0x00648c10): permanent Intelligence held at 10, `floor(INT * 0.5 + 10)`
  (0.5 at 0x01011588 in the executable), +1 on even levels for odd INT;
  then Adjust Gained Skill Points (LevelUpMenu::Create). The GMSTs
  `iLevelUpSkillPointsBase` and `...Interval` exist but nothing reads them.
- XP: `CharacterProgression::RewardExperience` (0x008d5100, `actor.cpp`):
  nothing at iMaxCharacterLevel, Adjust Experience Points, `ceilf`
  (0x004e4430 calls 0x004e4450 `ceilf`), held at the last level's XP.
  `CharacterProgressionData::CheckCanLevelUp` (0x008d55e0).
- Tag skills: `TESClass::IsTagSkill`, `TESClass::SetClassSkillAtIndex`
  (skill or none), slot count 4 (0x005d9660), `SetPlayerTagSkillFunction`
  (0x005d95d0), `IsPlayerTagSkill` function and condition (0x005d9670,
  0x005a5e90: any actor, the player's class).
- Script functions: `AddPerkFunction` (0x005d4d90: rank+1 if ranks left,
  returns the rank), `RemovePerkFunction`, `HasPerkFunction` /
  `HasPerkConditionFunction` (0x005a4630: rank != 0, optional companion
  flag), `AddSPECIALPoints` / `AddTagSkills` (open `CharGenMenu` with points
  to add) - `tesscriptfunctions.cpp`, `tesconditionfunctions.cpp`.

### Not traced, and what was followed

- How the level-up menu caps a skill (kept at 100 in `completeLevelUp`) and
  whether it lets the player leave points unspent (accepted, logged): the
  menu's rules belong to the chargen target.
- The original raises the level one at a time when each level-up menu opens
  (`CharacterProgression::BeginLevelUp`); the actor values runtime already
  raised it at once on RewardXP, and that is kept: the pending queue holds
  one level-up per level gained.
- `SetStageDone` vs the quests runtime's `setStage`: quest entries use the
  latter (start the quest, mark the stage, run its result script); the two
  were not compared line by line.
- The companion list's effects on teammates: recorded, not applied (who is
  a teammate belongs to the commands target).

### Deliberate divergences

- Set/Add/Multiply on an entry without data: the original dereferences the
  missing data; here the entry does nothing.
- A tab CTDA past the tab count is dropped instead of written past the array.

## How it was tested

- `components-tests`: 2004 passed, the 7 known `MiscToEulerAnglesZYXQuatTest`
  failures, 1 skip (`BhkScratch`). New: `ESM4PerkTest` (11: full record,
  ordering, tabs, activate choice, two values, no entries, short DATA, an
  EDID-only record, malformed data, an open entry at the end, a tab past the
  count), `FalloutPerk*Test` (16: table, functions, mismatches, rank
  replacement, rank 0, ordering and chained evaluation, eligibility, sex
  requirements, perk levels, skill points, XP rounding and cap, settings, tag
  slots), `FalloutPerkCorpusTest` (2: the census counts and Toughness,
  Intense Training, Black Widow from FalloutNV.esm).
- `openmw-tests`: 654 passed (with `OPENFALLOUT_DATA_DIR`).

### Headless run

`./play.sh --cell=GSDocMitchellHouse --script-console --headless
--test-script=scenarios/tests/fnv-perks-goodsprings.txt`, log and shots in
workspace `screenshots/fnv-perks-goodsprings/` (the perk, condition,
console and harness lines are excerpted here as
[perks-run.log](perks-run.log)).

- HasPerk in a dialogue condition: INFO 0x175766 (a Wild Wasteland
  GREETING, last item `HasPerk WildWasteland` on the player), evaluated on
  Doc: `HasPerk(...) on target == 1.00 [perks] -> 0.00 vs 1.00: false`,
  "0x2175766 is FALSE"; after `fnvperkcall player add WildWasteland`:
  `-> 1.00 vs 1.00: true`, "is TRUE"; after removing it, FALSE again.
- **Not shown: a choice appearing in a live conversation.** Doc's GREETING
  picks the VCG01 line first (shot below), and in the saloon Trudy and Sunny
  pick their VFreeformGoodsprings greetings before and after the perk
  (`scenarios/tests/fnv-perks-saloon.txt`, workspace
  `screenshots/fnv-perks-saloon/game.log`). No Goodsprings INFO with a perk
  check is reached before a higher one is picked.
- AddPerk from a script: `fnvsetstage VMS46 60` runs the stage result
  `Player.AddPerk KhanTrick`: "the player takes KhanTrick ... rank 1 of 1",
  Khan Trick's two entry points in `fnvperks` (shot below: the stage's
  message box). The same result's `RewardXP 300` gave 330 XP (Swift
  Learner).
- Quest-stage entry and a script call through it: Intense Training rank 1
  sets Generic stage 101, whose result runs `AddSpecialPoints 1`:
  "AddSPECIALPoints 1: the character menu is asked for".
- Rank replacement: Toughness rank 1 then 2; entry point 56 holds only
  "Add Value 6"; a third AddPerk leaves it at 2 of 2.
- Entry point on an engine value: `fnvperkentry player 9 100` "100 -> 110";
  RewardXP 100 then "the player gains 110 XP, now 210".
- Pending level-up: "the player reaches level 2 (200 XP)"; "level 2 pending
  ... gives 13 skill points and a perk" - Intelligence 5 at an even level:
  10 + 2 + 1. `fnvperkchoices levelup`: 85 listed, 5 available (Confirmed
  Bachelor, Intense Training, Lady Killer, Retention, Swift Learner for a
  male level-2 character with SPECIAL 5); the others with their failing
  requirement ("Friend of the Night ... Perception >= 6 (is 5)"), Black
  Widow absent (female only). `fnvlevelup Toughness Lockpick 50` refused (50
  of 13), `BlackWidow` refused (not listed), `- Lockpick 5` completed:
  Lockpick 15 -> 20.
- Traits: 9 listed (Wild Wasteland held), up to 2.
- Tag skills by script: `fnvsetvar VCG01Test bDoFinalCalculation 1` runs
  the Vigor Tester's quest script: "tag slot 0 is now MeleeWeapons ...
  Speech ... Unarmed", each 15 -> 30 in `fnvav` (tag bonus 15), Medicine
  (tagged from the console into slot 0 before) back to 15.
- Ability entry: Life Giver "gives the ability FormId:0x2031d88 (recorded;
  the magic system that would cast it is not there yet)".
- NPC: `fnvperkcall DocMitchellREF add Toughness` -> rank 0, HasPerk 0.

![Doc's greeting with Wild Wasteland held: still the VCG01 line](doc-greeting-wild-wasteland.jpg)
![VMS46 stage 60's message after its Player.AddPerk KhanTrick](vms46-khan-trick.jpg)

## Regression runs

`docs/plans/2026-11-28-round3-regression.sh perks start60 vcg01 saloon-talk
doc-talk conditions factions menumode`, outputs in workspace
`screenshots/fnv-r3-perks-regress-<run>/`, compared with
`screenshots/fnv-round2-<run>/` on every `Fallout`/`fnv`/harness line with
the timestamps taken off.

The other three agents were building and running games at the same time
(load average 5-12), so every timing number is noise: the same run of this
tree logs 114 and 1075 us/frame for the quest scripts at different
moments. To tell load from change, the round-2 binary (`openmw/build`,
`b7aecc1dae`, run read-only with `--no-build`) was run again on the runs
that differed, under the same load (`screenshots/fnv-perks-basecheck-*`).

- **start60**: same, except (a) the "no implementation" list: 86 -> 81
  distinct calls (five of the family are implemented now; `removeperk` 61,
  `setplayertagskill` and `isplayertagskill` drop out of the printed top 20,
  the other two are below the printed part); (b) the one-time line
  "Fallout perks: 176 perks; ... iLevelsPerPerk 2, iTraitMenuMaxNumTraits 2";
  (c) the us/frame figures (load). Blocks run, quest script runs and the
  quests running are identical.
- **vcg01**: the conversation went further in this run (stages 10, 15, 25
  reached, baseline stopped at 8). Not caused by this change: the round-2
  binary today reaches 36 (`fnv-perks-basecheck-vcg01/game.log`), and a
  second run of this tree reaches 36 with the same stages
  (`fnv-r3-perks2-regress-vcg01/game.log`); stage times differ between all
  of them (stage 5 at 9.4 s or 12.6 s): the run follows real time somewhere
  in the dialogue. Otherwise: the missing-calls list (99 -> 94) and the
  perks line.
- **saloon-talk**: same choices, INFOs tested and greetings; differences are
  the perks line, the missing-calls list (85 -> 80) and the microsecond
  timings (load).
- **doc-talk**: the baseline logs "Fallout quest L38TimerQuest: stopped"
  after the dialogue closes at frame 80; this tree does not (1042 blocks and
  213 quest script runs instead of 1058 and 217). The round-2 binary run
  now does exactly the same as this tree (`fnv-perks-basecheck-doc-talk/
  game.log`: L38TimerSCRIPT compiled before "game mode", 1042 blocks, 213
  runs, no "stopped"), and nothing of the perks ran before frame 80 (the
  runtime's first log line comes later): the quest script falling due on
  one side or the other of the menu-mode switch is a matter of load.
- **conditions**: answers more, never fewer. `unanswered HasPerk (449): 170`
  is gone; no function was added to the unanswered list. IDLE lists true
  139 -> 154, PACK 387 -> 392, Sunny's INFOs 959 -> 960, Doc's INFOs 1042 ->
  1042: items `HasPerk X == 0` now hold. The small shifts in other counters
  (GetHitLocation 248 -> 246, IsWeaponInList 3 -> 4, GetCurrentAIPackage
  23 -> 22) are lists now stopping at, or getting past, a HasPerk item.
- **factions**, **menumode**: same, apart from the perks line.

Dialogue's perk-name checks ("[Black Widow]") read only the name, which the
loader still fills; no regression run exercises one.

## Measured performance

- Entry point evaluations happen only on RewardXP and when a level-up is
  asked about; `FalloutPerks::getStats()` counts them (not printed per
  frame: no per-frame cost). Building the eligibility list of 176 perks
  evaluates every requirement list on the player; it runs on demand (menus,
  console), not per frame. Not timed separately.

## Integration (chargen and the coordinator)

`apps/openmw/mwmechanics/falloutperks.hpp`, `MWMechanics::FalloutPerks::get()`:

| chargen adapter | real call |
| --- | --- |
| `listTraits()` | `listTraits()` -> `PerkChoice{mPerk, mRecord, mRank, mStatus{mListed, mAvailable, mWhyNot}}`; `getMaxTraits()` |
| `listLevelUpPerks()` | `listLevelUpPerks()` (only when `getPendingLevelUp()->mLevelUp.mPerkDue`) |
| `addPerk(perk)` | `addPerk(player, perk)` (rank + 1, as AddPerk and the menus do) |
| `removePerk(perk)` | `removePerk(player, perk)` |
| `setTagSkill(skill, bool)` | `setTagSkill(code, tagged)` (first free slot / clear) |
| `isTagSkill(skill)` | `isTagSkill(code)` |
| `getTagSkillCount()` | `getTagSkillCount()` |
| `getPendingLevelUp()` | `getPendingLevelUp()` -> `{mLevelUp{mLevel, mSkillPoints, mPerkDue}, mQueued}` |
| `completeLevelUp(choices)` | `completeLevelUp(LevelUpChoices{mSkillPoints, mPerk}, error)` |
| AddSPECIALPoints / AddTagSkills | `takeCharGenRequest()` -> `{mKind, mPoints, mAdd}` |

## Known remaining deltas / follow-ups

- Abilities are recorded, not cast (no magic system); activate choices and
  levelled-list entry points are loaded and listed, nothing consumes them.
- Companions' perks and teammates: the companion list is kept; nothing
  applies it to teammates.
- Most entry points have no consumer yet (see the table above).
- The live-conversation demonstration of a perk-gated line is missing.
- Nothing is saved yet (one object with `reset()`).
- `GetPermanentActorValue` is unchanged: perks change permanent values only
  through abilities in the original.
