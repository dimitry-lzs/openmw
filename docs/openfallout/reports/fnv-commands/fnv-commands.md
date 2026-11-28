# FNV world and actor commands, and the compiler's last gaps (2026-11-28)

Round-3 target "commands": spec `docs/specs/2026-11-28-fnv-world-commands.md`,
coordination `docs/plans/2026-11-28-round3-targets.md` (workspace). Branch
`feature/fnv-world-commands`, worktree `wt-commands`, base `b7aecc1dae`.
Uncommitted.

## What was missing

- **8 game scripts and 38 INFO result scripts did not compile.** Corpus test
  first errors: a member name starting with a digit
  (`RepconHQFreeform.1stFloorAlarm`), a number after a declared name
  (`HD00LabScript`), a stray `.` (`VHDKimballSpeechSCRIPT`, 20 INFOs), an
  operand where an operator belongs (2 INFOs), and "unexpected end of file"
  (`Lucky38MrHouseTerminalCodeSCRIPT`).
- **The most-called world and actor commands compiled to logged no-ops**:
  `playgroup` 520 sites, `setdestroyed` 267, `placeatme` 263,
  `movetomarkerwithfade` 236, `playidle` 198, `playsound` 188, `setopenstate`
  161, `disableplayercontrols` 151, `enableplayercontrols` 137,
  `setplayerteammate` 139, `setunconscious` 107, `removeme` 92, `getisid` 87,
  `getgs` 85, `playsound3d` 70, `setghost` 42, plus `showmap` 173,
  `enablefasttravel` 66, `swaptexture` 242 (counts: workspace
  `tools/fnv-commands-census.py --calls`, every SCTX in FalloutNV.esm).
- **PlayerREF named nothing.** It is not a record of the files (the game
  reserves FormId 0x14 for it), so its 47 call sites compiled as an unknown
  call yielding 0: `if GetActionRef == PlayerREF` was always false.

## How it was implemented

### Compiler (under `Compiler::Dialect`, Morrowind unchanged)

- **Member names starting with a digit** (`components/compiler/scanner.{hpp,cpp}`):
  in the Fallout dialect a `.` right after a word starting with a letter is
  the member operator even when a digit follows; before, `.1` was read as a
  float. The rule is the GECK's word reader. `Parser::isFalloutDialect()`
  (new, public) lets the scanner ask.
- **Text after a declared name** (`declarationparser.{hpp,cpp}`): a number
  after the name skips the rest of the line with a warning, as the GECK reads
  one word after the type. Morrowind keeps its error (unit test).
- **An operand where an operator belongs** (`exprparser.{hpp,cpp}`,
  `generator.{hpp,cpp}`): `If (getstage VMQYesMan01a 110 != 1)` compiles as
  the GECK compiled it (its SCDA keeps 110 as an operand), followed by
  `Fallout::opcodeExpressionError`. At run time that opcode logs a warning
  and stops the script, which is what the original does with operands left
  over. Only a whole expression does this; an argument parser's next number
  is still the next argument (unit test).
- **`Abs`** registered and implemented; and an unknown call's argument
  skipper now takes `Ref.Member` (the 20 INFOs were `abs VFreeformSSHQ.TempTotal`).
- **PlayerREF** (`falloutscripts.cpp`, `resolveName`): resolves to FormId
  0x14, which `isPlayerRecord`/`findReference` already treat as the player.
  `readPlayerRecords` was written to put PlayerRef first and never found it;
  `getScriptIdOf(player)` now answers 0x14, as the game's `GetActionRef` does.
- **Lucky38MrHouseTerminalCodeSCRIPT** was a test artifact: its comments hold
  a cp1252 apostrophe (0x92), which the scanner reads as end of input. The
  engine reads ESM4 text through its win1252 encoder; the corpus test passed
  no encoder. It now reads through the same encoder
  (`testfalloutcorpus.cpp`), and the script compiles. Its misnested
  `if/else/endif` already compiled the way the original runs it (see Facts).

| Corpus (FalloutNV.esm) | before | after |
| --- | --- | --- |
| scripts not readable | 8 | **0** |
| scripts with an unimplemented call | 171 | 160 |
| distinct unimplemented calls | 232 | 204 |
| stage results with an unimplemented call | 172 | 141 |
| INFO results not readable | 38 | **0** |
| INFO results with an unimplemented call | 1,875 | 1,410 |
| add-ons not readable | 18 | 17 |

The corpus test now requires 0 unreadable base-game scripts and INFO results.

### Commands

- **Files of my own:**
  - `components/compiler/falloutcommandextensions.{hpp,cpp}`: the
    registrations, with argument forms.
  - `apps/openmw/mwscript/falloutcommands.{hpp,cpp}`: `FalloutCommandRuntime`
    (all state, one `clear()`, called from `FalloutScripts::clear`) and
    `FalloutCommandRules` (pure rules, unit-tested).
  - `apps/openmw/mwscript/falloutcommandextensions.{hpp,cpp}`: the opcodes
    and three console commands.
  - `apps/openmw/mwscript/falloutconditionscommands.{hpp,cpp}`: condition
    answerers (`ConditionAnswerer::Commands`).
  - `apps/openmw/mwmechanics/falloutanimcommands.{hpp,cpp}`: the one
    animation entry point (PlayGroup, PlayIdle, IsAnimPlaying), for the
    packages target's idles too.
- **What each command does now:**

  | Command | Now | Waits for |
  | --- | --- | --- |
  | Disable/EnablePlayerControls, GetPlayerControlsDisabled | Seven bits as the game keeps them. Movement → the engine's `playercontrols`, looking → `playerlooking` (player rotation kept), fighting → `playerfighting` + `playermagic`, POV → `playerviewswitch` and first person when disabled. | Pip-Boy, rollover text, sneaking: state only (no engine switch). `playercontrols` also blocks activation and the inventory, which FNV's movement bit does not. |
  | SetDestroyed / GetDestroyed | Flag per reference; the player cannot activate a destroyed non-actor (hook in `MWWorld::Player::activate`). | Destruction stages, the crosshair. |
  | PlaceAtMe | Count, distance along the four directions, the ring of eight 100-unit spots from a random eighth of a turn; LVLC/LVLN resolved at the placer's level (`ESM4Impl::resolveLevelled`). Returns the new reference (0xFF + engine counter). | EXPL/PROJ (no such objects here); the ring's wall test; the actor fade-in; scripts on placed references. |
  | RemoveMe | Logged once: scripts of carried items do not run here, so there is never a container. | Item scripts in inventories. |
  | MoveToMarkerWithFade | The MoveTo move. | The fade. |
  | Set/GetOpenState | State for DOOR/ACTI/CONT/TERM with the original's act-or-not rule; tries the "open"/"close" group. | Playing a mesh's own Open/Close sequences (not loaded as animation sources): logged "not animated". |
  | PlayGroup, IsAnimPlaying | Actors: scripted group through the character controller. Objects: the group if their animation has it. | Objects' own NiControllerManager sequences (activators' Forward/Left/...): every call in the runs logs "no animation group". |
  | PlayIdle (+ IsLastIdlePlayed) | Adds the IDLE's kf as a source, plays it as a scripted group, records the last idle. Refused while the actor sits (see Screenshots). | Idle AI choosing idles. |
  | PlaySound / PlaySound3D | Through the sound manager with SOUN records: 2D, and 3D following the reference when it has 3D. | |
  | SetPlayerTeammate, SetUnconscious, SetGhost (+ Get…, GetPlayerTeammateCount) | Flags per actor; never on the player. | Following, knock-out, collision: combat and AI. |
  | GetIsID, GetGS/GetGameSetting, Abs | Answered (GMST int/float; string or missing 0). | |
  | ShowMap, EnableFastTravel, SwapTexture | Recorded and logged. | A world map; texture swaps. |

- **Condition functions** (table entries, `A::Commands`):
  - GetPlayerControlsDisabled (98), GetOpenState (157), GetDestroyed (203),
    GetIsGhost (237), GetUnconscious (242), IsLastIdlePlayed (451),
    GetPlayerTeammate (454), GetPlayerTeammateCount (455).
  - GetIsID (72) was already answered.
  - Codes checked against `components/esm4/conditiontable.cpp`.
- **Console** (`--script-console`):
  - `fnvcommandstate <ref>`: destroyed, open state, actor flags, last idle,
    last group.
  - `fnvcontrols`: the seven bits and the engine's switches.
  - `fnvplaceatme <placer> <object> <count>`.
- **Shared files, small additive hunks:**
  - `opcodes.hpp` (segment 5 `0x3000c00-0x3000c1e`, segment 3
    `0x22c00-0x22c13`, debug `0x30004a0-0x30004a2`);
  - `falloutextensions.cpp` (compiler and runtime), `extensions0.cpp`,
    `falloutdebugextensions.cpp`;
  - `falloutscripts.{hpp,cpp}` (owner and reset, PlayerREF, the 0xFF
    reference lookup);
  - `falloutconditions.{hpp,cpp}`;
  - CMake lists;
  - `mwworld/manualref.cpp` (ESM4 ACTI/ALCH/AMMO/ARMO/BOOK/CLOT/CONT/DOOR/
    FURN/LIGH/MISC/MSTT/NPC_/WEAP);
  - `mwworld/player.cpp` (destroyed hook);
  - `mwrender/esm4npcanimation.{hpp,cpp}` (public `addScriptedIdleSource`).

## Facts taken from the reference (fnv_decomp, macos-apple-silicon)

- `ScriptCompiler::GetNextWord` (0x005af5f0, `tesscriptcompiler.cpp`): a word
  is letters, digits, `.`, `-`, `_`; a `.` in a word starting with a letter
  ends a reference and the next word is the member.
- `ScriptCompiler::CompileLine` (0x005aff40, `tesscriptcompiler_ctx_variant.cpp`):
  a declaration reads one word after the type, the rest of the line is ignored.
- `CExpression::Eval` (0x00593db0, `speedtree/libspline_source/idvspline.cpp`):
  operands left at the end are a syntax error and the value is 0.
  `ScriptRunner::EvaluateLine` (0x005e1550, `tesscriptrunmanager.cpp`): an
  if/elseif expression error skips the branch, warns, zeroes the script's
  data size and stops. INFO 0x1588e5's SCDA confirms the GECK kept the extra
  operand.
- `ScriptCompiler::CountIfLines` (0x005b13e0) and `VerifyBlocks` (0x005b1180):
  no global if/endif balance check; the runtime's per-depth flags make a lone
  `elseif` act as `if`, a lone `endif` do nothing and an `elseif` after
  `else` never run, which our control parser already did for Lucky38.
- `Script::AbsFunction` (0x005dc480).
- Player controls: the help string and name table in FalloutNV.exe
  (0x0118c608: Movement, Looking, Pipboy, Fighting, POV Switch, Rollover Text,
  Sneaking for bits 0x01..0x40); argument order and defaults read from the
  machine code of `DisablePlayerControlsFunction` (0x005cae30, defaults
  1 1 1 0 0 0 0) and `EnablePlayerControlsFunction` (0x005cad20, all 1);
  `GetPlayerControlsDisabledFunction` (0x005caf40, all 1) with
  `TestConditionFlags` (0x005a03f0, any bit); `PlayerCharacter::SetControlsDisabled`
  (0x0095f530 OR/AND-NOT, 0x0095f590 keeps 7 bits unless 0xFF, POV forces
  first person).
- `Script::SetDestroyedFunction` (0x005ce2f0) → `TESForm::SetDestroyed`
  (0x00484650, flag 0x800000, machine code checked); readers:
  `TESObjectDOOR::Activate` (0x005180b0) refuses a destroyed door,
  `TESObjectREFR::GetTargetType` (0x00579280) gives a destroyed non-actor no
  target; `GetDestroyedConditionFunction` (0x005a2330).
- `PlaceAtMeFunction` (0x005c4a70, defaults count 1, distance 0, direction 0)
  and `PlaceAtMeFunctionBase` (0x005c4b30, `tesscriptfunctions_o2_variant…cpp`):
  direction axes, the nine-spot ring, levelled lists at the placer's level.
- `RemoveMeFunction` (0x005b53d0), `MoveToFadeFunction` (0x005cd0e0).
- `SetOpenStateFunction` (0x005ced30, comparisons `> 2` and `< 3` checked in
  the machine code), `BGSOpenCloseForm::GetOpenState` (0x0047b250: 1 open,
  2 opening, 3 closed, 4 closing, 0 otherwise), `HasOpenCloseComponent`
  (0x0047a490: ACTI, TERM, CONT, DOOR).
- `PlayGroupFunction` (0x005c0df0), `IsAnimPlayingFunction` (0x005c14a0),
  `PlayIdleFunction` (0x005cb2d0: actors only, same idle → nothing, busy
  actor → nothing), `IsLastPlayedIdleConditionFunction` (0x005a4780).
- `PlaySoundFunction` (0x005c21e0, not positioned), `PlaySound3DFunction`
  (0x005c22f0, needs 3D, follows the reference).
- `Actor::SetPlayerTeammate` (0x008bca90, never the player),
  `SetPlayerTeammate` (0x005d9370), `SetUnconsciousFunction` (0x005d0760),
  `SetGhostFunction` (0x005cffb0, `> 0`), the Get…ConditionFunctions
  (0x005a2a60 ghost, unconscious, teammate, 0x005a48a0 teammate count).
- `Script::GetIsID` (0x005c7bb0), `GetGameSettingFunction` (0x005be900).

**Not traced / followed instead:**

- The level at which a non-actor places a levelled list: the player's.
- The ring's wall test and the actor fade-in: not done.
- Where the original's PlayIdle "busy" test meets furniture: an actor
  playing this engine's sit/stool groups counts as busy. This was decided
  from the film below, not from the reference.
- The fade of MoveToMarkerWithFade.

**Deliberate divergence:** in `PlaceAtMeFunctionBase` the first object
placed with a distance goes to the placer's own position, ignoring the
distance; the ring is centred on the offset point. This looks like a bug, so
here the first object goes to the offset point. It was read from the
decompilation only, not checked in the machine code.

## How it was tested

### Unit tests

- `apps/openmw_tests/mwscript/testfalloutcommands.cpp`, 17 cases:
  - each dialect construct compiled and run (digit member read and written,
    `.5` floats, declaration text, the stray operand stopping the script, an
    argument's number, `abs` of a member, an unknown call with a member);
  - every command's argument form;
  - Morrowind still rejecting `short a 1`;
  - the rules: control masks with the opening's own sequences, the 7-bit
    rule, SetOpenState's act rule, placement offsets and ring, created ids.
- `openmw-tests`: **670 pass** (653 before).
- `components-tests` (with `OPENFALLOUT_DATA_DIR`): **1,975 pass**, the 7
  known `MiscToEulerAnglesZYXQuatTest` failures, 1 skip (`BhkScratch`).

### Headless runs (workspace `screenshots/`)

| Run | Script | Shows |
| --- | --- | --- |
| `fnv-commands-opening/` | `scenarios/tests/fnv-commands-opening.txt`, `--cell=Goodsprings` | After VCG01 stage 0: `fnvcontrols` movement/Pip-Boy/fighting/POV/sneaking off, looking and rollover on; engine `playercontrols=0 playerlooking=1 playerviewswitch=0`; `fnvcommandstate GSDocMitchellHouseIntDoorREF` destroyed=1. After stage 55: movement, POV, looking on, Pip-Boy/fighting/sneaking still off (as its two lines say); the door still destroyed (INFO 0x1057E7 restores it). |
| `fnv-commands-placeatme/` | `fnv-commands-placeatme.txt`, `--cell=GSDocMitchellHouse` | Three fire geckos, a container and a levelled Freeside thug placed at the player (log positions; shots at four headings); the explosion refused with its reason. |
| `fnv-commands-playidle/` and `-control/` | `fnv-commands-playidle.txt` (and the same without the stage), `--mitchell-roam` | Doc's PlayIdle on a seated Doc, filmed every 100 ms of game time, and a control with no PlayIdle. |

Every shot kept was looked at.

## Screenshots

| | |
| --- | --- |
| ![stage 0](opening-stage0.jpg) | VCG01 stage 0: on Doc's table, controls disabled but looking. |
| ![stage 55](opening-stage55.jpg) | Stage 55: movement back, objective "Walk to the Vit-o-matic Vigor Tester". |
| ![before](placeatme-before.jpg) | Doc's hallway before PlaceAtMe. |
| ![placed](placeatme.jpg) | After: a fire gecko, the supply cache and the thug round the player (heading 270). Crowded, because the first of each is placed at the placer, as in the game. |

![PlayIdle on a seated Doc against the control run](playidle-seated-vs-control.jpg)

- **PlayIdle on a seated actor, frames 588 to 660** (top: PlayIdle; bottom:
  control).
- The idle was asked for at frame 300 and nothing showed until frame 600.
- Between frames 600 and 606 Doc pops forward, and by 636 he is folded over
  the chair. The control run, with no PlayIdle, stays seated.
- `VCG01DocGiveMirror` is a standing animation laid over the sit loop. So
  PlayIdle now refuses an actor that is sitting ("busy: seated").
- In this engine Doc sits in his chair at stage 30 (his packages are the
  packages target's), so the opening's PlayIdle does not play now.
- **Not verified: an idle playing correctly on a standing actor.** No frame
  shows it.

## Regression runs

`docs/plans/2026-11-28-round3-regression.sh commands …` against
`screenshots/fnv-round2-<run>/`.

**In every run, two new things in the logs:**

- the commands' own log lines;
- PlayGroup "not played, no animation group" on plant and window activators
  (`MaizeScript`, `WastelandWindowScript` and the like): these were no-ops
  before as well.

**Timings are not comparable.** Three games ran at once (load average 7 to
9). The perks target's start60 on the same base shows 528 and 947 µs a frame
without this code, against 94 in the baseline.

| Run | Result |
| --- | --- |
| start60 | Same: shot differs in 0.013 % of pixels. New lines: `SetUnconscious 0` from SafehouseQuestScript, RepconHQFreeformScript now compiles. |
| vcg01 | Shot 1 identical, shot 2 0.5 %. The dialogue goes further (to VCG01 stage 25, not 8): Doc's lines end on their voice files' real length, the baseline ran its 4,570 frames in about 13 s and this run in about 41 s under load. New: the opening's control changes, Doc's door destroyed. VOVFiendEncountersScript enables different fiends: it uses GetRandomPercent. |
| messages-opening | Shots 1 to 3 and 8 identical, 4 to 7 differ by 1.4 to 3.3 %: Doc's subtitles (same timing cause). The movement tutorial notices now name FormId 0x14 (PlayerREF) as requester, not the Player NPC record. |
| messages-trap | Shots differ by 0.01 to 0.7 %; same log apart from `SetUnconscious 0`. |
| inventory | **First run differed: shots faced the wall.** Cause: the engine's `playerlooking` switch, when turned off, resets the player's rotation (Morrowind's behaviour, `ControlSwitch::set`). FNV's looking bit does not. Fixed by keeping the rotation; rerun: shots 2 and 3 identical, shot 1 (frame 75) is brighter with the same view. **Not explained**; identical by frame 140. |
| saloon-trigger | Same scene: Trudy and Joe Cobb enabled by the trigger. Shot brightness and Joe Cobb's facing differ; they differ as much between earlier runs (round 1 against round 2: 28.7 %) and in the packages target's run. New: GoodspringsRadioScript `SetDestroyed 1`. |
| cast-saloon | Settler identical; Sunny 21.6 % against the baseline but 0.4 % against the packages target's run (brighter windows in both, so not this change). |
| menumode | Same: 5 Stimpaks. Shot 1 is brighter like inventory's frame-75 shot (same cell, early frames, not explained), shot 2 identical. New: the chemistry set's own script destroys it after use (`SetDestroyed 1`, GSChemistrySetScript). |

## Measured performance

- No per-frame work of its own; a command costs a lookup when a script calls
  it.
- Not measured in isolation: the machine was loaded by three games during
  every run.

## Known remaining deltas and follow-ups

- **Object animation.** A mesh's own NiControllerManager sequences
  (activators' Forward/Left/Right/Backward, doors' Open/Close) are not loaded
  as animation sources, so PlayGroup and SetOpenState change state without
  motion. This is 520 PlayGroup sites; it is the next piece for this area.
  No film of a door or activator was taken: there was no motion to film.
- **PlayIdle** has not been seen playing correctly on a standing actor.
- **Controls.** The engine's movement switch also blocks activation and the
  inventory. Pip-Boy, rollover and sneaking have no engine switch.
- **PlaceAtMe** places no explosions or projectiles. Placed references get
  no script instance. There is no ring wall test or fade-in.
- **Teammates, unconscious and ghosts** are flags only. Map markers, fast
  travel and texture swaps are recorded only.
- Brighter early frames in Doc's house (inventory and menumode shot 1) are
  unexplained.
- Not reviewed line by line by a second pass.
