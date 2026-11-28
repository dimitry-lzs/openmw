# FNV gameplay interaction: dialogue, inventory, factions and messages together (2026-11-28)

Four features were built side by side and are merged here. Each has its own
report:

- [Dialogue: topics, responses, choices, result scripts, SayTo](../fnv-dialogue/fnv-dialogue.md)
- [Inventory: actors' and containers' contents, levelled items, equipment](../fnv-inventory/fnv-inventory.md)
- [Factions and reputation](../fnv-factions/fnv-factions.md)
- [Messages and notes: MESG, ShowMessage, buttons, notifications, AddNote](../fnv-messages/fnv-messages.md)

This report covers what only shows once they are together: how they were
built, how they were joined, what the review found, and the tests and runs of
the combined tree. The work is uncommitted on the local branch
`feature/fnv-gameplay-round2` (base `2a2d047ca1`, the tip of
`feature/fnv-gameplay-foundations`). Each feature's own diff is also kept as a
patch in the workspace
(`docs/plans/2026-11-28-fnv-{dialogue,inventory,factions,messages}-worktree.patch`).

## How it was built

- **The user's request (2026-11-28):** after approving round 1, pick the next
  targets, use up to four Opus agents at medium effort, and take the original
  game's behaviour from the decompilation project instead of guessing it.
- **Targets:** the largest groups of script calls that still did nothing, and
  what dialogue needs. Call sites in FalloutNV.esm (scripts, quest stage
  results, dialogue results):
  - inventory: `AddItem` 1,319, `RemoveItem` 1,104, `GetItemCount` 436,
    `EquipItem` 152;
  - factions and reputation: `AddReputation` 498, `AddToFaction` 372,
    `SetEnemy` 370, and `GetReputationThreshold`, the most-used condition
    function nobody answered;
  - messages: `ShowMessage` 1,001, `GetButtonPressed` 141, `AddNote` 141;
  - dialogue: 59,664 of the game's 68,005 conditions sit on INFO records.
- **Setup:**
  - A spec for each target (workspace `docs/specs/2026-11-28-fnv-*.md`).
  - A coordination plan with file ownership, opcode ranges and the
    integration contracts (`docs/plans/2026-11-28-round2-targets.md`).
  - A common brief (`docs/plans/2026-11-28-agent-brief-round2.md`).
  - One worktree, build tree and run directory per agent, building at
    `-j 3`. The coordinator built the four trees first from the compiler
    cache, in 1 to 3 minutes each.
- **The agents:**

  | Agent | Time |
  | --- | --- |
  | messages | 47 min |
  | factions | 58 min |
  | inventory | 66 min |
  | dialogue | 70 min |

  Each read the reference for behaviour, and each report lists the facts
  taken from it and the deliberate divergences.

## Review

- **Factions: GetFactionRank answers 1 for any member.** The agent kept the
  shipped game's behaviour. The reference confirms it: `Actor::GetFactionRank`
  (`src/fallout/ai/actor.cpp`, 0x008b8290) sets the answer to 1 when the
  faction is in the actor's list and -1 otherwise. The game's content relies
  on it: 55 of the 64 GetFactionRank conditions test `>= 1` on rank-0 members.
  The true rank stays available.
- **Scripts ran GameMode under menus.**
  - The engine runs local scripts every frame, menus included, and the
    Fallout runtime always ran GameMode blocks. It never ran a MenuMode
    block.
  - FalloutNV.esm has 46 MenuMode blocks, 21 of them `MenuMode 1001` (the
    message menu). With messages and dialogue now opening real menus, this
    mattered. Fixed below.
- **A MenuMode block could not read its own button.**
  - With menu mode in place, `GSChemistrySetScript` (Doc Mitchell's chemistry
    set) still gave nothing: its `begin MenuMode 1001` block never saw the
    button that closed its box.
  - First cause: the box closes the moment the button is pressed, so the next
    frame was already GameMode.
  - Second cause: the runtime recorded a box's answer only after that frame's
    scripts had run.
  - Fixed below. Found with a temporary log line in the block loop, since
    removed.
- **Inventories were not reset when a save is loaded.** The inventory agent
  reset them on a new game only. The reset now sits with the other three
  runtimes', which run on both.
- **Smaller fixes:**
  - New compiler warnings in the messages feature (missing initialisers, an
    unused counter) are fixed.
  - The unused counter now has a test: 612 MESG buttons, matching a count of
    the file.

## What the integration did

- **Merging.**
  - Applied in the order messages, factions, inventory, dialogue, the
    later three conflicted in 11, 10 and 13 files. Every conflict was
    additions to the same list (build files, opcode constants, registrations, store tuple, enum
    values, condition table entries, install calls, includes) and keeps
    every side.
  - The condition table stays in code order; its lookup is a binary search.
  - Where the round-1 entry for GetItemCount (47) and inventory's new one
    met, inventory's was kept.
- **Notifications.** The messages feature's corner notification
  (`MWScript::showFalloutNotification`) now carries:
  - the quest notices (quests notifier, `falloutscripts.cpp`);
  - inventory's "added", "removed" and "was equipped" lines (`announce()` in
    `falloutinventory.cpp`);
  - reputation changes (`FalloutFactions::setNotifier`), with the icon the
    game setting names.

  They share one queue, first in first out, as the original HUD's does.
  Dialogue subtitles stay on the engine's message box.
- **GetWeaponHealthPerc** answers the equipped weapon's condition in percent,
  100 for an actor holding no weapon, and 0 for anything but an actor
  (`Script::GetWeaponHealthPercConditionFunction`, 0x005a5270). Both the
  script function and condition function 500 now use it. In round 1 it was
  100 for every actor.
- **Menu mode** (`falloutscripts.cpp`, `falloutmenumode.hpp`):
  - While a menu is open, scripts run their MenuMode blocks instead of
    GameMode, quest scripts included: every block without a menu number, and
    those naming the open menu. Trigger volumes are not updated under a menu.
  - Menu ids are the original's: 1001 for the message menu and 1009 for the
    dialogue menu (`include/Interface.h` of the reference). Any other window
    of this engine answers 0, which only blocks without a number take.
  - The console stays out of menu mode, so console-driven tests behave as
    before.
  - On the frame a menu closes, scripts still see it. In the reference a
    click queues the menu's closing, which `Main::OnIdle_PostThreadsProcess`
    carries out; the scripts run from `Main::PostSwapProcess`. The order of
    the two in a frame was not traced. What decided it is the content: the
    game's `MenuMode 1001` blocks read the button of the box that is
    closing, which only works if they run once more.
  - Message boxes answered since the last frame are recorded before the
    scripts run.
  - Not traced: where the original's script runner skips GameMode blocks
    under a menu. The reference's `Script_GameMode` (0x005c42a0) only
    answers false during save/load or a pause fade, so the skip is in code
    the reference has not named. The rule follows the documented FNV block
    types (GameMode runs when no menu is open, MenuMode while one is) and
    what the game's 46 MenuMode blocks expect.

## How it was tested

### Unit tests

Run on the combined tree with `OPENFALLOUT_DATA_DIR` set:

- `components-tests`: 1,983 run, 1,975 pass. The 7 failures are the known
  `MiscToEulerAnglesZYXQuatTest` ones; `BhkScratch.dump_real_files` is
  skipped as before.
- `openmw-tests`: 653 run, 653 pass, 7 of them new for menu mode.

### In the engine, headless

Thirteen runs on the combined build. Logs and shots are in the workspace,
`screenshots/fnv-round2-*`, and the runner is
`docs/plans/2026-11-28-round2-runs.sh`. I looked at every shot.

| Run | Test script | What it shows |
| --- | --- | --- |
| `start60` | `fnv-quests-start60.txt`, Goodsprings, 60 s | The first minute changes the world exactly as in round 1: the same ten encounter actors disabled and ControlRumble's stage 0. Calls with no implementation fall from 106 distinct names to 86. |
| `vcg01` | `fnv-dialogue-vcg01.txt` | The opening plays on its own: `VCG01SCRIPT` makes Doc Mitchell SayTo the player, with subtitles and voice files, through to "Can you tell me your name?" (the name menu does not exist). |
| `saloon-talk` | `fnv-dialogue-saloon.txt` | Trudy's greeting, choices and a second greeting; Sunny's answer and goodbye; a SayTo subtitle. Trudy's greeting runs its own result script, `CompleteQuest VCG02`, and "Quest completed: Back in the Saddle" appears in the corner. |
| `doc-talk` | `fnv-dialogue-doc.txt` | Doc's conversation opened from the console and through his own OnActivate block calling `Activate`. |
| `messages-opening` | `fnv-messages-opening.txt` | Choose Sex box, answered, then `VCG01SCRIPT` sets VCG01 20 itself; tutorial notifications behind the quest notices; conditioned buttons; a note added. |
| `messages-trap` | `fnv-messages-trap.txt` | The bear trap's boxes, with the variable filled in; its GameMode block reads button 1 and disarms. |
| `menumode` | `fnv-round2-menumode.txt` (new) | Doc Mitchell's chemistry set: with Science 50, its `MenuMode 1001` block reads button 1 and gives 5 Stimpaks (count 0, then 5). With Science 15, only "Leave it alone." is offered, as its conditions say. |
| `inventory` | `fnv-inventory-goodsprings.txt` | Inventories of Doc, Sunny, a dresser, Victor and the player; VMS38 stage 45 gives a Hunting Rifle and rounds, with the notices in the corner. |
| `inventory-vcg01` | `fnv-inventory-vcg01.txt` | The opening's item changes; McMurphy and Jessup gone, the hour 23:00. |
| `cast-saloon` | `fnv-inventory-cast-saloon.txt` | Against the baseline from before round 2: the settler is pixel-identical; Sunny differs by no more than 8 levels in any pixel (her framing varies run to run on the baseline too). |
| `factions` | `fnv-factions-goodsprings.txt` | Faction relations, SetEnemy and VMS16's stage script making it neutral again; AddReputation to fame 12/15 and infamy 12/30, queued as notices. |
| `conditions` | `fnv-foundations-conditions.txt` | Every INFO, IDLE and PACK list evaluated against Doc and Sunny. Unanswered items fall from 4,527 (round 1) to 1,355, and functions nobody answers from 70 to 58. |
| `saloon-trigger` | `fnv-quests-saloon.txt`, `--saloon-trigger` | The scripting milestone's scene still plays: the trigger enables Trudy and Joe Cobb. |

The script logs say when they switch: the message boxes put the scripts in
`menu mode (menu 1001)`, the dialogue window in `menu mode (menu 1009)`,
and they return to `game mode` after.

![Trudy's greeting and Sunny's answer in the dialogue window](conversations.jpg)

![The opening: Doc Mitchell's SayTo subtitle, and the Choose Sex box](opening.jpg)

![Doc Mitchell's chemistry set: the box, then the MenuMode block's 5 Stimpaks](menu-mode.jpg)

The windows are OpenMW's dialogue window and message box until there is an
FNV interface.

## Measured performance

| What | Cost |
| --- | --- |
| Fallout script runtime, first minute of a new game in Goodsprings | 94 µs a frame (3,590 frames), of which quest scripts 32 µs. Round 1 measured 124 µs. Same machine, not isolated: the difference is not claimed as a gain. |
| Condition lists, whole-ESM sweeps against Doc and Sunny | 47,855 lists, 0.92 µs a list (round 1: 0.85 µs). |
| Building an inventory | 20 to 60 µs, once per reference on first ask (inventory report). |
| Starting a conversation | The top-level list: 8.7 to 9.3 ms the first time in a cell, then 1.2 to 1.5 ms. A choice list: 18 to 38 µs. Paid when the player picks, never per frame (dialogue report). |
| Menu mode | One window-manager query a frame. |

## Known remaining deltas and follow-ups

- **Menu ids.** Only 1001 and 1009 are mapped. The other menus' scripts
  (`MenuMode 1012`, the sleep/wait menu, 6 blocks; `1008` container, 3;
  `1036` race menu, 1; `1056` VATS, 2) wait for those menus.
- **Chargen menus.** The opening stops at Doc's "Can you tell me your name?":
  the name, race, SPECIAL and tag-skill menus do not exist.
- **Calls still answered by no one.**
  - In conditions, the largest are `GetHitLocation` (248 items in the
    sweep), `HasPerk` (170), `GetGroupMemberCount`, `IsLastIdlePlayed`, the
    furniture and sitting functions, and `GetIsCurrentPackage`.
  - In running scripts, the most-called no-ops in the first minute are
    `playgroup`, `resurrect`, `addscriptpackage`, `evp`, `removeperk`,
    `placeatme` and `movetomarkerwithfade`.
  - Perks, AI packages and combat are the next areas by count.
- **Nothing acts on hostility.** SetEnemy changes reactions; no FNV combat
  AI exists to act on them.
- **Equipment is not drawn from the inventory.** EquipItem changes what the
  model says an actor wears, not the picture.
- **The notification queue is one queue.** Quest notices, item lines and
  tutorial messages wait for each other at 2 to 10 s each. That is the
  original's behaviour, but a burst of notices takes a while to clear.
- **No save/load.** Quest state, actor values, inventories, factions,
  reputations, dialogue memory, notes and script variables are all rebuilt
  from the files at each launch.
- **Script compiler gaps** seen by several agents: member names starting
  with a digit (`.1stFloorAlarm`) and some numeric literals.
  `RepconHQFreeformScript`, `VHDKimballSpeechSCRIPT` and 38 INFO result
  scripts fail to compile.
- **Not reviewed line by line.** The review covered the behaviour rules
  above and how the pieces meet. A full pre-merge review of the four
  features is owed before `master`, together with round 1's.
