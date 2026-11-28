# FNV character creation and level-up menus

Roadmap areas: **UI/HUD**, **Gameplay systems**. Spec: workspace
`docs/specs/2026-11-28-fnv-chargen.md`; coordination plan
`docs/plans/2026-11-28-round3-targets.md`. Branch `feature/fnv-chargen`
(base `b7aecc1dae`), uncommitted.

The claim: **the opening now plays through character creation by itself.**
From VCG00 stage 0, Doc Mitchell's lines and VCG01SCRIPT open each menu with
the game's own call: the name (stage 10), the race and sex (36), the Vigor
Tester (on activating it at 60), the tag skills (90) and the traits (102).
After each menu closes, the game's own scripts set the next stage. RewardXP
past a level opens the level-up menu. The menus are engine-look MyGUI windows.
Each has the original's budgets, limits and order, and reports the
original's menu id to `MenuMode` blocks. Every menu can be driven from the
console, so a test script plays the whole opening headlessly.

| | |
| --- | --- |
| ![name](02-name-typed.jpg) | ![race](04-race-chosen.jpg) |
| Name entry (1051), "Six" typed. OK needs a printable name. | Race and sex (1036): the four playable RACE records, then Male/Female. |
| ![tester](06-tester-spent.jpg) | ![special](08-special-moved.jpg) |
| Vigor Tester (1074), `ShowLoveTesterMenuParams 40`: Strength 10, Charisma 4, Luck 6. Points left 0, so Done is allowed. | `SetSPECIALPoints 40` (1048): "33/33 Points Assigned"; Strength moved to Endurance. |
| ![tags](10-tags-picked.jpg) | ![traits](12-traits-picked.jpg) |
| `SetTagSkills 3` (1048). Picked skills show the +15 tag bonus (fAVDTagSkillBonus). A fourth pick is refused. Skill values follow the SPECIAL just set (Barter 13 with Charisma 4). | `ShowTraitMenu` (1084): the 10 trait PERKs, up to iTraitMenuMaxNumTraits = 2. |
| ![level-up skills](14-levelup-spent.jpg) | ![level-up perk](16-levelup-perk.jpg) |
| Level-up (1027) after RewardXP 250: "WELCOME TO LEVEL 2", 13 points (Intelligence 5 at an even level), all spent on Science (15 to 28). | Page two: one perk. The female-only perks are offered because the player chose Female; Lady Killer and Confirmed Bachelor are not. Perks above the player's level are listed dimmed and refused. |

Shots from workspace `screenshots/fnv-chargen-menus/` (test script
`scenarios/tests/fnv-chargen-menus.txt`).

## What was missing

- The opening stopped at VCG01 stage 10. `GetPlayerName`, `ShowRaceMenu`,
  `ShowLoveTesterMenuParams`, `SetSPECIALPoints`, `SetTagSkills`,
  `ShowTraitMenu` and `SexChange` compiled to "no implementation".
- There were no FNV chargen or level-up windows. RewardXP raised the level and
  logged "the level-up menu is not there yet".
- The player has no FNV race. GetIsRace on the player was unanswered, and
  GetIsSex/GetPCIsSex read the engine's stand-in ESM3 player record.

## How it was implemented

**Menu rules** (`components/falloutchargen/`, no engine code, unit-tested):

- One class per menu:
  - `NameEntry` (1051);
  - `RaceSexMenu` (1036);
  - `VigorTester` (1074);
  - `AttributeMenu` (1048, SPECIAL mode);
  - `TagSkillMenu` (1048, skill mode);
  - `TraitMenu` (1084);
  - `LevelUpMenu` (1027).
- They share a `Menu` interface: select, increase, decrease, text, reset,
  confirm, back, cancel. Each call returns false where the original refuses.
- Each produces a `View`: title, counter, rows and buttons with their
  enabled state. The window draws it, and the console prints the same text.
- The texts are the original's game settings, with the executable's defaults
  (sAttributesTitle, sSkillsCount, sLevelUpTitleText, ...). A GMST in the ESM
  overrides its default; FalloutNV.esm overrides sTraitMenuTitleText with
  "CHOOSE UP TO %d TRAITS (OR NONE)".

**Runtime** (`apps/openmw/mwscript/falloutchargen.*`, `FalloutChargenRuntime`,
owned by `FalloutScripts`, cleared in `FalloutScripts::clear`):

- The script calls queue a request. On the next update, the menu opens if no
  message box is up, with one menu at a time.
- Player input from the window and the console go through the same calls.
- A finished menu applies its result:
  - the name, through `MechanicsManager::setPlayerName` (so `PCName`
    substitutes it);
  - the race and sex, kept in the runtime;
  - SPECIAL values, through `FalloutActorValues`;
  - tags, traits and the level-up, through the services adapter.
- The level-up menu opens when the adapter reports a pending level-up and
  nothing else is on screen (no menu, no message box, GUI mode none).
- `SexChange` on the player sets the runtime's sex. A missing or unknown sex
  name toggles it, as the original does. An NPC target is logged and left
  alone (all 12 call sites target the player).
- The player's starting race and sex come from the game's player record,
  NPC_ "Player".

**Window** (`apps/openmw/mwgui/falloutchargenwindow.*`):

- One code-built MyGUI window (`MW_Dialog` skin) draws whichever menu is
  open.
- It pushes a new `GM_FalloutMenu` GUI mode, so the game pauses and the
  cursor shows.

**Services adapter** (`apps/openmw/mwgui/falloutchargenservices.*`, the
contract with the perks target):

- SPECIAL and skills go through `MWMechanics::FalloutActorValues` (player
  sheet base/permanent, `setBase`).
- Provisional bodies, to be re-pointed at the perks runtime:
  - `listTraits()` and `listLevelUpPerks()`. The ESM4 PERK loader does not
    keep DATA yet, so the adapter reads each PERK's DATA and GetIsSex
    conditions itself. It walks only the PERK top group of each ESM4 content
    file in the VFS (176 perks, logged once).
  - `addPerk`/`removePerk`/`getPerkRank`: a rank map kept in the adapter.
  - `setTagSkill`/`isTagSkill`/`getTagSkillCount`: a set, seeded from the
    player class's tags.
  - `getPendingLevelUp()`: the levels the actor values runtime raised that no
    menu has completed yet, the skill points by `FalloutAV::levelUpSkillPoints`,
    and a perk due every iLevelsPerPerk levels.
  - `completeLevelUp()`: raises the skills' bases, adds the perk, and counts
    the level done.

**Script functions** (`components/compiler/falloutchargenextensions.*`,
`apps/openmw/mwscript/falloutchargenextensions.*`):

- `GetPlayerName`, `ShowRaceMenu` and `ShowTraitMenu`.
- `ShowLoveTesterMenuParams [total]` (35 without it).
- `SetSPECIALPoints <n>`, `AddSPECIALPoints <n>` and `AddTagSkills <n>`
  (n <= 0 opens nothing).
- `SetTagSkills <n> [show tagged]` (default 1).
- `SexChange <male|female> [default face]`, with the explicit form
  (`player.SexChange`).
- Opcodes: segment 5 `0x3000b00`-`0x3000b05`, segment 3 `0x22b00`-`0x22b03`.

**Menu mode:** `currentMenu()` in `falloutscripts.cpp` answers the open
chargen menu's id after the message box (1001) and before the GUI-mode
switch (1009 for dialogue). VCG01SCRIPT's `begin MenuMode 1036` now runs
while the race menu is open, and sets stage 40.

**Conditions** (`falloutconditionschargen.*`): GetIsRace, GetIsSex and
GetPCIsSex on the player answer from the runtime's race and sex.

**Console** (`--script-console`, `0x3000490`-`0x300049b`):

- `fnvchargen`: the open menu as text, the queue, the player's race and sex.
- `fnvchargenopen <menu> <n>`: open a menu as its script call would ask for
  it. Menus: name, race, tester, special, addspecial, tags, addtags, traits,
  levelup.
- `fnvchargentext "<text>"`.
- `fnvchargenselect`, `fnvchargenup`, `fnvchargendown "<row>"`: a row by its
  label (spaces may be left out) or its number.
- `fnvchargenset "<row>" <value>`: steps a value up or down until it gets
  there or the menu refuses.
- `fnvchargenconfirm`, `fnvchargenback`, `fnvchargenreset`,
  `fnvchargencancel`.
- `fnvchargenwhen <menu id> "<command>"`: runs a console command once that
  menu has been open for a frame. Doc's lines last as long as their voice
  files in real time, so a test script cannot know the frame a menu opens on.

**Census tool:** workspace `tools/fnv-chargen-census.py`:

- call sites of the chargen functions;
- `--source <SCPT>`;
- `--menumode`: `begin MenuMode <id>` blocks by id;
- `--gmst <prefix>`;
- `--races`;
- `--traits`.

## What the game files say

| | |
| --- | --- |
| Call sites | GetPlayerName 2, ShowRaceMenu 2, SetTagSkills 2, ShowTraitMenu 2 (VCG01 stages and VCG04ActivatorScript), SexChange 12 (all on the player), ShowLoveTesterMenuParams 1 (VCG01VigorTesterSCRIPT), SetSPECIALPoints 1 (VCG04) |
| MenuMode ids used | 1001 ×21, any ×10, 1012 ×6, 1008 ×3, 1, 1056, 1009, **1036 ×1 (VCG01SCRIPT)**; no block names 1027, 1048, 1051, 1074 or 1084 |
| Playable races | 4 (RACE DATA flags bit 0): Caucasian, African American, Asian, Hispanic. No skill boosts (all FF/00) and no SPLO spells: a race changes nothing on the player's values |
| Traits | 10 PERKs with DATA `01 01 01 01 00` (trait, level 1, 1 rank, playable, not hidden), the same 10 VCG04 removes |
| GMSTs in the ESM | iTraitMenuMaxNumTraits 2, fAVDTagSkillBonus 15, sTraitMenuTitleText "CHOOSE UP TO %d TRAITS (OR NONE)", iMaxCharacterLevel 30 |
| The opening's sex choice | Doc's line at 15 sets 25 directly. Stage 17 (the "Mister/Ma'am" box) is not reached in the opening's own flow; sex is chosen in the race menu |

## Facts taken from the reference (`/Volumes/Storage/Developer/fnv_decomp`)

- **Menu ids:**
  - `CharGenMenu::GetMenuID` 0x418 = 1048 (`src/fallout/interface/menus/chargenmenu.cpp`);
  - LevelUpMenu 0x403 = 1027 (`levelupmenu.cpp`);
  - RaceSexMenu 0x40c = 1036 (`racesexmenu.cpp`);
  - TraitMenu 0x43c = 1084 (`traitmenu.cpp`);
  - `LoveTesterMenu_GetClassStatic` 0x432 = 1074 (`src/staging/blk_00780000_od.cpp`);
  - TextEditMenu 1051 (the class switch in `src/fallout/interface/menumanager.cpp`).
- **Name.** `Cmd_GetPlayerName_Execute` (`src/fallout_shared/tesscriptfunctions.cpp`)
  closes the console and queues the name menu for the player.
  `PlayerNameEntryMenu::IsValidName`/`Finish` (`playernameentrymenu.cpp`):
  - a valid name has a non-space character, and no `\` or `~`;
  - with no name, Finish leaves the name unchanged.
- **Race.** `Cmd_ShowRaceMenu_Execute` creates the race/sex menu.
  `RaceSexMenu::Close` re-equips the player and has no cancel path.
- **Vigor Tester:**
  - `Cmd_Shared_Execute_5cf5e0` (the pdb calls it SetCasinoCheatLevel: a wrong
    name; its logic creates the love tester) passes the argument;
    `Object_CreateLoveTesterMenu_Thunk` gives 0x23 = 35 without one;
  - `SPECIALBookMenu_GetTotalPointsUsed` (in `lovetestermenu.cpp`): the total
    is the sum of the seven SPECIAL;
  - `Object_IncreaseLoveTesterActorValue`, `Object_DecreaseLoveTesterActorValue`,
    `LoveTesterMenu::HandleButton`: a value rises to 10 at most while the
    total is under the budget, and falls to 1 at least;
  - `LoveTesterMenu_CloseCallback` / HandleButton case 4: the tester closes
    only with the total equal to the budget;
  - `UpdateDigitDisplay`: the points left are budget minus total.
- **SPECIAL points and tag skills:**
  - `Cmd_SetSPECIALPoints_Execute`, `Cmd_AddSPECIALPoints_Execute`,
    `Cmd_SetTagSkills_Execute`, `Cmd_AddTagSkills_Execute`: the CharGenMenu
    arguments (mode, points, only-add, show-tagged); SetTagSkills'
    show-tagged is "second argument == 1", default 1;
  - `CharGenMenu_Create`: no menu for points <= 0 or a mode outside 0..1;
  - `CharGenMenu::InitAttributeList`: unless only-add, the points are less 7
    and the used points start at sum(value - 1);
  - `CharGenMenu_SetAttributesFunc`: the result is the value + the points
    added;
  - `CharGenMenu::InitSkillList`:
    - skips actor values with flag 0x2000 (Big Guns);
    - a tagged skill is shown with fAVDTagSkillBonus, picked when show-tagged
      is set, and counted unless only-add;
    - the list is sorted by name;
  - `CharGenMenu::HandleSkillMenuCommand`: pick while under the count; unpick
    unless only-add protects a class tag. Reset is `callback_Tile_T` and
    `UpdateTagSkillTile`;
  - `CharGenMenu_Close` / `CharGenMenu_TagSkillsFunc`: the picked skills
    become the class tags;
  - `CharGenMenu::UpdatePointCounter`: the title and counter texts, "s" when
    the count is not 1.
- **Traits:**
  - `Cmd_ShowTraitMenu_Execute`;
  - `TraitMenu_Create`:
    - up to iTraitMenuMaxNumTraits;
    - a PERK is offered when its level > 0, its rank < its ranks, it has the
      trait flag (`GetByteAtOffset56` reads PerkData offset 0x38, m_bTrait;
      the accessor names are offsets), it passes `IsPerkAttainable` and
      `CheckPlayerConditions` (playable flag at 0x3b plus the GetIsSex
      condition items; `src/fallout_shared/bgsperk.cpp`), and with
      bHideUnavailablePerks set, it is available;
  - `Tile_UpdateState_007e7670`: shown available when its conditions hold
    and its level <= the player's;
  - `Trait_CompareForSorting`: available first, then by level, then by name;
  - `TraitMenu::HandleTileAction`: pick only available ones, up to the max;
  - `TraitMenu_Close`: each picked trait gets one rank more.
- **Level-up:**
  - `LevelUpMenu_Create`:
    - skill points from `GamePlayFormulas_GetLevelUpSkillPoints` (then perk
      entry point 10);
    - perks offered when level % iLevelsPerPerk == 0, filtered as traits
      but without the trait flag;
  - `ComputeIntelligenceResult` (`src/fallout_shared/gameplayformulas.cpp`):
    floor(INT × 0.5 + 10), +1 at an even level with odd INT; INT capped at
    10. The second argument (named GetActorValueOwnerType) is the level, as
    aiformulas.cpp uses it;
  - `SkillsMenu::LevelUpMenu_InitLists`: points clamped to
    count × 100 − the sum of the skills;
  - `LevelUpButtonHandler::OnButtonPressed`: a point raises a tag skill by
    iSkillPointsTagSkillMult; one perk at a time, only available ones;
  - `Target::SetPage`: past `_EndPage` the menu closes; `_EndPage` is 0 when
    no perk is offered;
  - `UpdateLevelUpMenu` (Close): finish the level-up, a rank for the perk,
    reopen while another level-up is ready;
  - the trigger (`src/staging/blk_00920000_od.cpp`, player update): ready to
    level up, not in combat or VATS, the XP meter done, Pip-Boy closed, no
    container menu queued, not in chargen.
- **SexChange.** `Script_SexChange`:
  - the reference it runs on if it is a character, else the player;
  - nothing if the sex is already that one; a missing sex toggles;
  - the female flag on the base NPC;
  - for the player with "default face", the race's first chargen preset.
- **Menu XML** (from `Fallout - Misc.bsa`, `menus/levelup_menu.xml`,
  `menus/chargen/char_gen_menu.xml`, `menus/trait_menu.xml`,
  `menus/dialog/texteditmenu.xml`):
  - Done/Continue need `_CurrPoints == _MaxPoints`;
  - an arrow up needs value < `_MaxValue` and points left;
  - an arrow down needs value > `_MinValue` and points added (or not
    `_OnlyAdd`, in the CharGen menu);
  - the trait menu's Done is always on;
  - the name menu has only OK.
- **From the executable** (`FalloutNV.exe`), read and never run:
  - the default 0.5 of the skill-point formula (0x01011588);
  - the settings' names and defaults from their initializers:
    iLevelsPerPerk 2, iTraitMenuMaxNumTraits 3 (2 in the ESM),
    bHideUnavailablePerks 0, iSkillPointsTagSkillMult 1;
  - the texts sDone, sReset, sContinue, sBack, sPluralPlain, sEnterName,
    sAttributesTitle, sAttributesCount, sSkillsTitle, sSkillsCount,
    sTraitMenuTitleText(Singular), sLevelUpTitleText,
    sLevelUpSkillCounter(Pl), sLevelUpPerkCounter(Pl);
  - the data file of the CharGen menu
    (`Data\Menus\CharGen\char_gen_menu.xml`).

**Not traced** (and what was followed instead):

- **The name menu's id on the PC.** GetPlayerName queues menu request 9.
  1051 is the TextEditMenu, whose XML prompts sEnterName; that request 9
  builds it was not traced.
- **The Vigor Tester's own title text and any derived values it shows.**
  The window shows "Vit-o-matic Vigor Tester" (my text) and the points left.
- **The perk entry point 10 adjustment of level-up skill points** (Educated,
  ...). Not applied; it belongs to the perks runtime.
- **The perks' conditions other than GetIsSex.** The provisional adapter
  does not evaluate them; the perks runtime will.
- **The combat, VATS and Pip-Boy checks before a level-up.** Only "no menu,
  no message box, GUI mode none" is checked.

## Deliberate divergences

- **Results are applied when a menu closes.** The original writes SPECIAL and
  skill values live while the player clicks. None of these menus can be
  cancelled, and no game script has a MenuMode 1027/1048/1074 block
  (census), so the end state is the same.
- **A level-up skill never leaves the menu above 100.** With a tag
  multiplier above 1, the original can step a skill at 99 to 101; the value
  is clamped here.
- **The name entry has a Cancel** (`fnvchargencancel`). It leaves the name as
  it was, which is the original's `Finish` with no name. The PC menu has OK
  only.
- **Queued menus.** The original creates most menus at once, and a second
  CharGenMenu replaces the first. Here a request opens on the next update,
  after the menu before it.
- **IsPerkAttainable ignores the comparison** of its GetIsSex items (it tests
  == 1). The provisional adapter applies the comparison. All of the base
  game's sex-conditioned perks compare == 1, so the result is the same.
- **When the dialogue window and a chargen menu are both open** (only a
  forced `fnvtalk` does this), MenuMode sees the chargen menu's id.

## Face editor: not built

The player in this engine is the `template.omwgame` ESM3 NPC, drawn by
OpenMW's NpcAnimation: the purple mannequin in the shots. It is not an FNV
NPC with FaceGen, so race, sex or face sliders would change nothing on
screen. The race menu sets race and sex only. Race and sex are the only
effects a race has in FalloutNV.esm (no skill boosts, no spells).

## How it was tested

**Unit tests:**

- `apps/components_tests/falloutchargen/testchargenmenus.cpp` (19 tests):
  - text formatting and row lookup;
  - name validation, OK and cancel;
  - race and sex, including no races at all;
  - the tester's budget, 1..10 limits and an over-budget start;
  - SetSPECIALPoints/AddSPECIALPoints points, limits and reset;
  - SetTagSkills with and without show-tagged, and AddTagSkills keeping old
    tags;
  - traits: maximum, unavailable, order, none;
  - level-up: points, tag multiplier, room clamp, perk page, back, no-perk
    path, the 100 cap, no skills.
- `apps/openmw_tests/mwscript/testfalloutscripts.cpp`, new
  `shouldCompileTheChargenCallsWithTheGamesArgumentForms`: the opening's call
  forms (`SetTagSkills 3 1;`, `ShowLoveTesterMenuParams 40;`,
  `sexChange female 1`, ...) compile with no missing function and reach their
  opcodes with the right arguments and optional counts.

**Results, with `OPENFALLOUT_DATA_DIR` set:**

- `components-tests`: 2,002 run, 1,994 pass, the 7 known
  `MiscToEulerAnglesZYXQuatTest` failures, 1 skipped (`BhkScratch`).
- `openmw-tests`: 655 run, 655 pass.

**In the engine, headless** (workspace `screenshots/<name>/`, each with
`game.log` and `run.log`):

- `fnv-chargen-opening` (`scenarios/tests/fnv-chargen-opening.txt`,
  `--cell=Goodsprings`): the opening from VCG00 0. Stages and menus as
  logged:
  - 10 (Doc's line), name menu 1051 open, done "Six", then 15 from the
    timer;
  - 36 (Doc's lines), race menu 1036 open, `menu mode (menu 1036)`, then 40
    from `begin MenuMode 1036` while it is open; done Hispanic female; then
    45, 50, 55;
  - 60 (by hand), objective 30 displayed by Doc's line, `fnvactivate` on the
    tester: 65 and tester 1074 open; done INT 9, Luck 6; then 70 from the
    timer;
  - 75, 76, 79, 80, then 85 (by hand), then 90 (timer): tag menu 1048, done
    Medicine Science Guns; then 95, 98 (Doc's line), 100, 102: trait menu
    1084, done Wild Wasteland and Small Frame (Fast Shot refused, two
    already); then 105, 110;
  - RewardXP 250: level-up 1027 "ASSIGN 15 SKILL POINTS" (INT 9 at level 2:
    14 + 1), Guns 22 and Lockpick 23. Educated refused (level 4). Lady
    Killer refused (not offered to a female player). Black Widow taken.
- `fnv-chargen-menus` (`fnv-chargen-menus.txt`, `--cell=GSDocMitchellHouse`):
  every menu at fixed frames for the shots above, including a name refused
  (spaces only) and cancelled.
- `fnv-chargen-docreaction` (`fnv-chargen-docreaction.txt`): see "Found
  outside this target".
- SexChange: the round-2 `messages-opening` replay now logs `Fallout
  SexChange: the player is now female` when the "Ma'am" button is pressed.

**Regression runs** (`docs/plans/2026-11-28-round3-regression.sh chargen`;
log lines and shots compared with `screenshots/fnv-round2-<run>/`):

- **menumode:** same. 8 of 8 key lines are identical; both shots differ in 0%
  of pixels.
- **doc-talk:** same. 13 lines identical; 3 shots at 0%.
- **start60:** same. The quest list is identical; the one textual
  difference is a log timestamp inside a wrapped line. The shot differs in
  0.01% of pixels.
- **messages-opening:** same, plus two lines:
  - `Fallout SexChange: the player is now female ...`: the new SexChange
    behind the box's button.
  - One more of Doc's lines (`INFO 02104bf0`) finished before the run
    quit. Lines end on real-time voice: the previous line ended 5.9 s of
    real time later here than in the baseline. Stages are identical (0 1 3
    17 20 25 55), and the 8 shots differ in 0% of pixels.
- **vcg01:** differs, as intended. Doc's chain reaches stage 10 and
  GetPlayerName now opens the name menu (`menu mode (menu 1051)`). The
  test's forced `fnvtalk` then opens the dialogue window under it, so
  MenuMode reports 1051 rather than the baseline's 1009, and shot
  `2-greeting.png` shows the name menu over the dialogue (30% of pixels
  differ).

  ![vcg01](vcg01-name-menu-over-dialogue.jpg)

## Measured performance

- The runtime's per-frame cost is a null check plus, with a menu open,
  polling an input vector. It runs inside `FalloutScripts::update`, whose
  timer covers it, and was not timed on its own.
- Opening a menu builds the view and the MyGUI widgets. Not timed.
- The provisional PERK scan reads FalloutNV.esm's PERK group once, on the
  first trait or perk list. Not timed separately: the open line follows the
  request within 40 ms in the logs (13:23:31.730 request, 13:23:31.814 open,
  scan included).

## Found outside this target

- **Doc always calls the tester score "pretty standard".** With Intelligence
  9 set by the tester, VCG01SCRIPT's reaction block leaves `nDocReaction` at
  0. `fnv-chargen-docreaction` shows it:
  `GetQuestVariable(VCG01, 5) ... -> 0.00 vs 2.00: false` for the "brain some
  good" INFO, true for the "standard" one. `fnvav` shows Intelligence 9, so
  the SPECIAL reached the actor values runtime. The script takes
  `abs fCurrentValue`, and `abs` is registered nowhere in
  `components/compiler/` (grep). My reading is that the deviation comes out
  0; I did not trace this through a log line. It is the compiler's or the
  commands target's gap, not chargen's.

## Known remaining deltas / follow-ups

- **Integration (coordinator).** Re-point `falloutchargenservices.cpp` at
  the perks runtime: traits, perks, ranks, tag skills (the +15 on the value
  comes with it), the pending level-up and perk entry point 10. The
  provisional PERK scan then goes.
- **The player's stand-in.** GetIsSex/GetPCIsSex on the player now answer
  the FNV record's sex (or the chosen one), no longer the ESM3 template's.
  Both are male at the start.
- **The window is engine-look**, with no FNV art or fonts. The Vigor Tester
  is a list, not the machine.
- **Not verified:**
  - mouse clicks in the window (all runs drive the menus through the
    console, which calls the same functions);
  - controller or keyboard navigation in the window;
  - the window over every resolution;
  - `AddSPECIALPoints`/`AddTagSkills` in the engine (unit-tested only: no
    call sites);
  - SexChange on an NPC (logged and refused: no call sites);
  - the VCG04 character revision path (`bShowSPECIAL`...): it calls the same
    functions but was not run;
  - save/load of any of this state (nothing is saved yet).
