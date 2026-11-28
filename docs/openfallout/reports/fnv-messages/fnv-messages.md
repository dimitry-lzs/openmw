# FNV messages and notes: MESG, ShowMessage, buttons, notifications, AddNote

Roadmap areas: **Interface**, **Scripting**. Spec: workspace
`docs/specs/2026-11-28-fnv-messages.md`; coordination plan
`docs/plans/2026-11-28-round2-targets.md`. Branch `feature/fnv-messages`
(base `2a2d047ca1`), uncommitted.

The claim: **the game's own scripts now put their messages on the screen and
get the player's choice back.** Setting VCG01 to stage 17 makes `VCG01SCRIPT`
show "Choose Sex" with its two buttons. `fnvbutton 1` presses "Ma'am". The
script reads 1 from `GetButtonPressed` once and sets stage 20 itself. The
movement tutorials of `CGTutorial` stage 2 appear in the corner one after the
other, worded as the game words them. A bear trap's script fills its Repair
requirement into its message.

| | |
| --- | --- |
| ![choose sex](choose-sex.jpg) | Left: `VCG01ChooseSexMessage`, opened by `VCG01SCRIPT` when VCG01 reached stage 17 (game time stays at 10.150 s while it is up: the box pauses the game). Right: after `fnvbutton 1`. The log: `answered: button 1 'Ma'am'`, `GetButtonPressed for FormId:0x2104c00: 1`, `VCG01: stage 20 set` -- 0x104c00 is VCG01's script, the requester the original records for a quest script. |

![tutorial notifications](tutorial-notifications.jpg)

The corner notifications, top left: `CGTutorialMovement` (`Use &-sUActnForward;&-sUActnSldleft;&-sUActnBack;&-sUActnSldright; to move.` becomes "Use WASD to move."), then 10 s later `CGTutorialMovementRun` (`&sUActnToggleRun;` becomes "push CapsLock", the key this engine binds to always-run), then "Note Added: Goodsprings Schoolhouse Safe" once the tutorial's 10 s are up. Each is queued behind the one on screen, as the original's HUD does.

![conditioned buttons](conditioned-buttons.jpg)

Buttons with conditions. Left: `GSBrokenRadioMsg`. "Repair the radio." needs `GetActorValue Repair >= 20` on PlayerRef. The player has 15, so the button is hidden, and `fnvbutton 1` is refused. Middle and right: `VMcCarranMonorailBombNCRMessage` before and after `fnvaddnote VMS08BombPassword`. Its "Input deactivation code." button tests `GetHasNote` and appears once the note is known. It keeps its index 2 although button 1 stays hidden.

![bear trap](bear-trap.jpg)

`trapBearTrapScript` on the trap 0x165495 south of Goodsprings, run by `fnvactivate`. First, with Repair 15: `ShowMessage TrapLowSkillRepairMsg NQlvl.TRAPBearSkillReq01` shows "(Repair 23 or higher required)". The quest variable is filled into the text's `%.0f`, and the box has no buttons, so it shows OK. Then, with Repair forced to 100: `TrapBearDetectMsg` (leave it / disarm). `fnvbutton 1` disarms; the trap's GameMode block reads 1 and shows `TrapDisarmMsg` as a notification.

## What was missing

- No MESG loader and no MESG store. FalloutNV.esm has 1,144 MESG records.
- `ShowMessage` (1,001 call sites) compiled to a logged no-op. `GetButtonPressed` (141) always answered -1, so scripts that wait for a choice never got one.
- `AddNote` (141), `RemoveNote` (11) and `GetHasNote` (70) did nothing. NOTE was read for its name, model and icon only, and was not in the store.
- There was no FNV notification. Quest notices go to Morrowind's message box (bottom of the shots above).

## How it was implemented

**Loaders** (`components/esm4/loadmesg.*` new, `loadnote.*` completed):

- `ESM4::Message` reads EDID, FULL (the title), DESC (the text), INAM (menu icon), QNAM (owner quest), DNAM flags (bit 0: message box, bit 1: auto display), TNAM (display time) and ITXT buttons. A CTDA belongs to the button opened last.
- Without a DNAM a message is a message box, and without a TNAM it stays 2 s: the original's defaults (19 records rely on the first).
- NAM0-NAM9 are skipped: the original's loader does not read them.
- `ESM4::Note` gains its type (DATA: sound, text, image, voice) and the subrecords that depend on it: TNAM text or topic, SNAM sound or speaker, XNAM image, and the ONAM quests.
- Truncated subrecords are skipped without losing the stream's place.
- `Store<ESM4::Message>` and `Store<ESM4::Note>` were added. Their editor ids join the name index, which is what makes `ShowMessage GSBrokenRadioMsg` resolvable.

**Text and queue rules** (`components/falloutmessages/`, new, no engine code):

- `countVariables`: how many variables a message takes, counted as the game's compiler counts them (every `%` not part of `%%`).
- `formatText`: printf of the variables into the text.
- `expandAliases`: the interface's `&name;` and `&-name;` replacement. The resolver tries a control first ("push <key>", or just the key with `&-`), then a global (two decimals for a float), then `PCName`, then a game setting.
- `chooseButtons`: hidden buttons keep their index. With no button shown, a lone "OK" answers 0. At most 10 buttons.
- `NotificationQueue`: one notification at a time, in order. A repeat of the last one queued is dropped. Move-to-head replaces the one on screen.
- `MessageBoxQueue`: one box at a time. Each answer is kept for its requester and read once.

**Runtime** (`apps/openmw/mwscript/falloutmessages.*`, class `FalloutMessageRuntime`, owned by `FalloutScripts`):

- `showMessage` formats the text, then:
  - for a message box, evaluates each button's conditions on the player with no target and queues the box;
  - otherwise, queues a notification for the message's TNAM seconds.
- `getButtonPressed`, `pressButton`, `notify`.
- `addNote`, `removeNote`, `hasNote`. Notes are kept newest first; adding one shows "Note Added: <name>".
- `update` runs from `FalloutScripts::update`, so it also runs while the game is paused. It opens the next box, collects the answer of a closed one, and moves the notifications on.
- `clear` runs on a new game through `FalloutScripts::clear`. All the state is in this one object, ready for save/load later.

**Screen** (`apps/openmw/mwgui/falloutmessagepresenter.*`):

- A message box is the engine's interactive message box. It pauses the game: the date/time manager pauses for it. The title goes above the text.
- A notification is a `HUD_Box` in the top left corner, where the original's HUD puts them, with the icon beside the text. The neutral Vault Boy icon is taken from the game's BSA.
- MyGUI's `#` colour codes are escaped, and CRs are dropped.
- Two small hooks in shared GUI code:
  - `MessageBoxManager::pressInteractiveButton` and `InteractiveMessageBox::pressButton`, so the console presses a button the way a click does;
  - `MWGui::WindowManager::getMessageBoxManager()`.

**Script functions** (`components/compiler/falloutmessageextensions.*`, `apps/openmw/mwscript/falloutmessageextensions.*`):

- `ShowMessage <message> [variables...] [duration]`, registered as `c/ffffffffff` (segment 3). The opcode counts the conversions in the text to tell variables from the duration, as the game's compiler does.
- `GetButtonPressed`. It keeps the quests target's opcode `0x300011b`; the stub in `falloutextensions.cpp` was removed.
- `AddNote`, `RemoveNote` and `GetHasNote`, with explicit forms (`player.AddNote`). The explicit target is ignored: notes are always the player's.
- The requester of a box is the reference the script runs on, or the script itself when it runs on none (a quest script), as the original records it.

**Condition:** `GetHasNote` (382) is answered by a new `ConditionAnswerer::Messages`, through `falloutconditionsmessages.*`.

**Console** (`--script-console`):

- `fnvshowmessage <message>`;
- `fnvbutton <index>` (the message's own button numbering);
- `fnvnotes`, `fnvaddnote <note>`;
- `fnvnotify "<text>"`;
- `fnvmessages` (boxes waiting, notifications queued, notes known).

**Census tool:** workspace `tools/fnv-messages-census.py`:

- summary of MESG and NOTE records;
- `--formats`: the conversions and aliases in the texts;
- `--forms`: ShowMessage argument shapes against each message's variable count (0 mismatches in 998 parsed call sites);
- `--calls`, `--users <word>`, `--mesg`, `--note`.

## What the game files say

| | |
| --- | --- |
| MESG / message boxes / with buttons / buttons with conditions | 1,144 / 855 / 246 / 136 (259 CTDA) |
| Button condition run-on | subject 224, reference 35 |
| Conversions in DESC | `%.0f` 77, `%%` 6, `% C` 4, `%.2f` 2, `%.5f` 1, `%g` 1 |
| ShowMessage forms | 949 no variables, 40 one, 8 two, 1 with a duration (`VCG01CasualHardcoreMessage 1`) |
| NOTE types | text 853, voice 34, image 5, sound 2; ONAM on 70 |
| Calls (SCPT / stage / INFO) | ShowMessage 802/24/175, GetButtonPressed 141/0/0, AddNote 79/2/60, GetHasNote 64/3/3, RemoveNote 11 |

## Facts taken from the reference (`/Volumes/Storage/Developer/fnv_decomp`)

- `BGSMessage::ResetFormData`, `BGSMessage::Load` (`src/fallout_shared/bgsmessage.cpp`):
  - default flags 1 (message box) and display time 2;
  - the subrecords read: INAM icon, DNAM flags, TNAM time, ITXT opens a button, CTDA goes to the current button, NAM0-9 not read;
  - `GetIsMessageBox` is bit 0, auto display is bit 1.
- `Cmd_ShowMessage_Execute` (`src/fallout_shared/tesscriptfunctions.cpp`):
  - each button's conditions are tested on the player with no target;
  - a failing button keeps its slot ("blank" label) and is not shown;
  - "OK" when no button is shown; at most 10 buttons;
  - message box versus notification by the flag; a notification only when its text is non-empty;
  - the requester is the non-temporary reference, else the script;
  - the notification time is the message's own display time.
- `ScriptCompiler_MessageBoxCompile` (`src/fallout_shared/tesscriptcompiler.cpp`):
  - the variable count is the text's `%` count (not `%%`), at most 9;
  - variables must be variables, not literals;
  - a trailing integer is the duration.
- `Script_ParseString` (`src/staging/blk_005a0000_od.cpp`): the text is printf'd with up to 10 doubles.
- `Cmd_GetButtonPressed_Execute` (tesscriptfunctions.cpp), `Script_ClearButtonPressed`, `ShowMessageBox_Callback` (blk_005a0000_od.cpp):
  - the answer goes only to the requester, once, and is then reset to -1;
  - ShowMessage clears a pending answer.
- `QueueMessage`, `MessageMenu_LoadNextMessage`, `HandleTileSelection`, `ClearMessageQueueHead` (`src/fallout/interface/menus/messagemenu.cpp`):
  - the boxes are a queue, shown one at a time;
  - empty button slots are skipped while the index runs on, so the pressed index is the message's own;
  - `&` in a label marks its hotkey and is removed.
- `HUDMainMenu::ShowMessage`, `HUDMainMenu::HideMessage` (`src/fallout/interface/menus/hudmainmenu.cpp`):
  - notifications are a FIFO; a new one is dropped when its text equals the last one queued;
  - move-to-head; the next one's timer starts when it is shown;
  - no icon means the emotion icon, neutral for 0 (`glow_message_vaultboy_neutral.dds`).
- `Font::PrepText` (`src/bsmenu/font.cpp`), `Interface_FindTextReplacementString`, `Interface_TestConstantForGameSettings` (`src/fallout/interface/interface.cpp`), `Interface_GetControlPushTextFor` (`src/staging/blk_00700000_od.cpp`), `Interface_MatchTextReplaceConstantToGameSettings` (`src/fallout/ai/actor.cpp`):
  - the `&name;` / `&-name;` aliases and their order: control push text, then a global (`%.2f` or `%i`), then PCName/PCRace/PCSex, then a game setting;
  - 28 controls.
- The executable (`FalloutNV.exe`) supplied these strings:
  - "push" / "pull" / "<NOT BOUND>" (`sPCControlsTextPrefix` / `...TriggerPrefix` / `...TextNone`);
  - the order and names of the `sUActn*` controls;
  - the blank label `" "` and `"OK"` (`0x1020770`, `0x103934c`).
- `BGSNote::Load` (`src/fallout_shared/bgsnote.cpp`):
  - the DATA type decides what TNAM and SNAM hold;
  - ONAM quests (the original adds each at the head);
  - XNAM is the image.
- `PlayerCharacter::AddNote` (`src/fallout/ai/playercharacter.cpp`): add only if not known, at the head, then a 2 s notification with the `UIItemGenericUp` sound.
- `Script_GetHasNoteConditionFunction` (`src/fallout_shared/tesconditionfunctions.cpp`): it asks about the player whatever it runs on.

**Not from the reference** (stated so they can be checked):

- The default PC key for each control: Space for jump, Z for grab, and so on. This is my knowledge of the game. It is only used where the engine has no matching action.
- "Note Added: %s": the setting the original formats with is only an address in the reference. The text is `sComputersAddedNote`'s default in the executable, which I take to be that setting; not confirmed.

## Deliberate divergences from the original

- **One pending answer per requester, not one global slot.** In the original:
  - a second ShowMessage, from another script, before the first box is answered, takes the requester over, so the first script's answer goes to the second;
  - a notification-only ShowMessage also wipes a pending answer.

  Here each box carries its own requester, and only a new box from the same requester forgets its unread answer.
- **printf safety.** A conversion that is not a number (`% C` in HelpApparel, `%s`) is kept as written instead of handed a double. Rounding of `%.0f` follows this platform's libc; MSVC 9's CRT rounds an exact .5 away from zero. No shipped variable sits on a .5 that I found, but this was not checked exhaustively.
- **A float game setting in an alias prints its whole number.** The original prints it with `%i`, which is garbage for a float.
- **AddNote of a known note shows nothing.** The original queues an empty-text notification.
- **Move-to-head** drops the notification on screen at once. The original sets its time to 0 and re-identifies the head by its text.

## How it was tested

**Unit tests**:

- `components_tests/esm4/testloadmesg.cpp` (12 tests):
  - a box with conditioned buttons, a timed notification, the defaults without DNAM/TNAM (the NAM0-9 shape), the icon FormId;
  - truncated INAM/DNAM/TNAM/CTDA, a condition before any button, an empty record;
  - text, voice, sound and image notes, truncated note FormIds;
  - a corpus test against FalloutNV.esm's counts (1,144 messages, 855 boxes, 246 with buttons, 259 button conditions, 894 notes by type).
- `components_tests/falloutmessages/testmessagetext.cpp` (20 tests): variable counting, the game's formats, widths and integers, missing values, `%%` and unknown conversions, aliases, controls, hotkeys, hidden buttons keeping indices, "OK", the 10-button cap, the notification queue (order, timing, dedup, move-to-head, long frames) and the box queue (read once, requester only, hidden button refused, queued boxes, a new box forgetting an unread answer).
- `openmw_tests/mwscript/testfalloutscripts.cpp`:
  - new: `shouldPassShowMessageItsVariablesAndDurationInOrder` compiles and runs `ShowMessage` with two variables, with a duration, and bare;
  - changed: the existing "unknown function" test used `ShowMessage` as its example and now uses `ShowTutorialMenu`.

**Results, with `OPENFALLOUT_DATA_DIR` set:**

- `components-tests`: 1,909 run, 1,901 pass, 1 skipped (`BhkScratch`), and the 7 known `MiscToEulerAnglesZYXQuatTest` failures.
- `openmw-tests`: 625 run, 625 pass.

**In the engine, headless** (workspace `screenshots/fnv-messages-*`, each with `game.log` and `run.log`):

- `fnv-messages-opening.txt` (`--cell=Goodsprings --script-console`): the opening, choose sex, the tutorial notifications, the conditioned and GetHasNote buttons, and "Note Added".
- `fnv-messages-trap.txt` (same): the bear trap with a variable, a no-button box, a two-button box answered, and the follow-up notification.

## Measured performance

- The runtime's per-frame work runs inside `FalloutScripts::update`. Its timer covers it: 97 µs a frame for the whole Fallout script runtime over the 1,801 frames of the opening run. The foundations report measured 124 µs over the first minute without messages; the runs differ, so this is not a before/after comparison.
- The messages part was not timed on its own. Its per-frame work is a few pointer checks and one float add. A ShowMessage costs one store lookup, a printf, and a condition list per button.

## Known remaining deltas and follow-ups

- **Not done:**
  - the message's menu icon (INAM → MICN) is not loaded, so every notification shows the neutral Vault Boy and boxes show no icon;
  - the `UIItemGenericUp` sound and the message box's pop-up sound are not played;
  - voice and sound notes are not played: a voice note's topic needs dialogue;
  - there is no notes list in a menu (the Pip-Boy is out of scope);
  - `ShowWarning` (44, a developer aid) and `ShowTutorialMenu` (out of scope).
- **The look is OpenMW's**: the Morrowind interactive box and a HUD box, not the FNV menus.
- **Control names come from this engine's bindings**: "push CapsLock" where FNV's default reads "push Caps Lock". Block, VATS, grab and ammo swap have no engine action and use the FNV PC defaults.
- **Notifications count frame time**, real time without `step`, and keep counting while a box pauses the game. The original's HUD timer is real time too; whether it stops under a menu was not checked.
- **GameMode blocks keep running while a box is open** (no MenuMode split in the runtime yet, a scripting-milestone delta). Scripts that poll `GetButtonPressed` see -1 until the press, as they would.
- **Not verified:**
  - `RemoveNote` in the engine (unit-level only through `hasNote`);
  - the duration argument (`VCG01CasualHardcoreMessage 1`) in the engine (compile test only);
  - a ShowMessage in a dialogue result script (dialogue is another target);
  - a box opened while the console is up (the harness runs the console without opening it).
- The shots and logs were taken on the build before the final clang-format pass. That pass changes only whitespace, and the rebuilt tree passed the unit tests.
- `RepconHQFreeformScript` fails to compile (`.1stFloorAlarm`, a member name starting with a digit). This predates this branch: the foundations runs log it too.

## After integration (2026-11-28)

Merged with dialogue, inventory and factions; see
[the joint report](../fnv-gameplay-interaction/fnv-gameplay-interaction.md).

- Quest notices, inventory lines and reputation changes now use
  `showFalloutNotification`, so they share the notification queue with
  auto-display messages.
- While a box is open, scripts now run their MenuMode blocks (menu 1001)
  instead of GameMode, and do so once more on the frame the box closes.
- `FalloutMessageRuntime::update` now runs before the frame's scripts, so a
  box answered since the last frame records its button before any
  GetButtonPressed asks. With both, Doc Mitchell's chemistry set
  (`GSChemistrySetScript`, `MenuMode 1001`) reads button 1 and gives 5
  Stimpaks (`screenshots/fnv-round2-menumode/`).
- The new-warning fixes: designated initialisers for notifications, and the
  corpus test now checks 612 buttons.
