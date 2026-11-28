# FNV dialogue: topics, INFOs, conversations, result scripts, SayTo

Roadmap area: **Dialogue & quests**. Spec: workspace
`docs/specs/2026-11-28-fnv-dialogue.md`; coordination plan
`docs/plans/2026-11-28-round2-targets.md`. Branch `feature/fnv-dialogue`,
uncommitted.

The claim: **FNV NPCs talk.** Activating one (or `fnvtalk`) opens the
engine's dialogue window on the greeting the game's rules pick, the player's
choices are the list on the right, choosing one says its INFO and runs its
result scripts, and quest scripts' `SayTo` play the game's own scenes with
subtitles and voice files. In the opening, `VCG01`'s script has Doc Mitchell
say `VCG01Intro`; each line's end script says the next one or sets the next
stage, and the quest moves 3 → 5 → 7 → 8 by itself.

| | |
| --- | --- |
| ![Sunny's greeting](2026-11-28-fnv-dialogue-saloon-4-sunny-greeting.jpg) | ![Trudy after a choice](2026-11-28-fnv-dialogue-saloon-3-trudy-choice.jpg) |
| Sunny Smiles' first greeting, "Cheyenne, stay." (`GREETING` INFO `104e7e`), and the topics the game offers her (top level, by priority). | Trudy's second greeting ("Feeling thirsty?", the first one is say-once) and the player's choice above her answer. The NCR/Legion/Dam topics it unlocks (link-from) are further down the list. |
| ![Sunny goodbye](2026-11-28-fnv-dialogue-saloon-6-sunny-choice-0.jpg) | ![SayTo subtitle](2026-11-28-fnv-dialogue-saloon-7-trudy-sayto-subtitle.jpg) |
| "Doc Mitchell said you could teach me..." is a goodbye INFO: its begin script starts `VCG02` and sets stage 10 (Back in the Saddle), the conversation ends, the window keeps the line and a goodbye link. | `fnvsayto TrudyRef player GREETING`: the subtitle, and the voice file found in `Fallout - Voices1.bsa`. |
| ![Doc intro](2026-11-28-fnv-dialogue-vcg01-1-intro-subtitle.jpg) | ![Doc greeting](2026-11-28-fnv-dialogue-doc-1-greeting.jpg) |
| The opening: `VCG01SCRIPT` runs `DocMitchellREF.SayTo player VCG01Intro` on its own. | Doc Mitchell during his tests: "We can chat later" is a goodbye INFO, so nothing else is offered. |

## What was missing

- `ESM4::DialogInfo` kept one response line, the first result script, and
  none of the choices (`TCLT`), link-from (`TCLF`), follow-ups (`TCFU`), add
  topics (`NAME`), speaker (`ANAM`), prompt (`RNAM`), skill check
  (`KNAM`/`DNAM`), idles or the end script. Nothing linked an INFO to its
  topic, and nothing kept the order of a topic's INFOs.
- No `Store<ESM4::Dialogue>`; topics were not even in the editor-id index, so
  scripts naming a topic resolved nothing.
- No runtime: activating an FNV NPC did nothing; `SayTo` (693 call sites),
  `Say` (155), `StartConversation` (93), `AddTopic` (9), `GetTalkedToPC` and
  `IsTalking` were missing.

## How it is implemented

**Census first** (workspace `tools/fnv-dialogue-census.py`, new): 18,215
topics (2,283 top-level, 1,893 with `INFC`/`INFX` links), 23,247 INFOs, all in
their topic's group, none with `PNAM`; 29,674 response lines (TRDT always 24
bytes); 6,348 INFOs with choices (21,757 links), 645 link-from, 1,107
follow-ups, 420 add topics, 11,355 speakers, 1,411 prompts, 1,097 skill
checks (538 Speech, 210 Barter, ..., 21 perks), **3** speech challenges;
every INFO has `NEXT` (begin/end scripts); 7,185 result scripts compiled by
the GECK. `--orders`, `--topic`, `--info`, `--speaker`, `--calls`,
`--voice <bsa listing>`.

**Loaders** (`components/esm4/loadinfo.*`, `loaddial.*`):
- INFO: `DialogResponse` per `TRDT` (emotion, value, line number, sound, flag,
  `NAM1`-`NAM3`, `SNAM`/`LNAM` idles), choices, link-from, follow-ups, add
  topics, speaker, prompt, skill or perk, difficulty, `mScript` (begin) and
  `mEndScript` (after `NEXT`), the topic from the enclosing group
  (`Reader::groupDepth()`, new), and the record's file offset (group order).
  FormId subrecords of the wrong size are skipped, a zero FormId stays empty,
  line parts before any `TRDT` are dropped as the game drops them.
- DIAL: `mQuestInfos` (one entry per quest, the `INFC` links that follow its
  `QSTI`, an `INFX` giving the last link's index and merging a repeated INFO
  into the first link), flags (`Flag_TopLevel`), priority defaulting to 50.
- Minimal `AVIF`, `PERK` (name only, for "[Speech 50]" / "[Black Widow]")
  and `VTYP` (editor id, for the voice directory) loaders, new files.
- Stores: `Dialogue`, `ActorValueInfo`, `Perk`, `VoiceType` (shared
  `esmstore.hpp`, `store.{hpp,cpp}`).

**Selection rules and conversation** (`apps/openmw/mwscript/falloutdialogue.*`,
new, no GUI and no world calls; the world comes in as callbacks, so it is unit
tested alone):
- `FalloutDialogueIndex`: per topic, per quest in `QSTI` order (a quest the
  topic does not name gets an entry after them), the INFOs in file order, the
  linked INFOs inserted at their index (dropped when already there or
  missing). 2,432 links resolved in FalloutNV.esm.
- `FalloutDialogue::findInfo` (the game's GetMatchingInfo): quests must run
  and their own conditions hold; per INFO: not deleted, not said today if
  say-once-a-day, not said if say-once, the intelligence gate
  (`iDialogueDummySpeakThisIntOrBelow` = 4), the conditions (speaker subject,
  listener target); then link-from (`TCLF`, `ANY` = 0xd3) when filtered or
  after a topic of type Topic; the first plain INFO wins, random INFOs
  collect until a plain INFO or a random-end one closes the group, then one is
  drawn; a disposition-only failure is returned as a refusal when not
  filtered. `findFollowUp` is the same over `TCFU`.
- The conversation (the game's menu topic manager + dialogue menu): greeting
  (forced topic or `GREETING`), its begin script, its lines, its end script,
  follow-ups said in turn, then the next list: the INFO's choices (`TCLT`, in
  that order) or the topics the player knows (top-level + learned, sorted by
  priority), each topic offered with the INFO it would say, prompt from the
  dumb text / `RNAM` / topic name with `{notes}` removed, skill checks shown
  as `[Speech 30/50]` (and flagged failed) or `[Speech 50]`; a goodbye INFO
  ends it, the `GOODBYE` topic ends it, an empty list ends it. Running a
  result script marks the INFO said (and said today); `AddTopic` and `NAME`
  add to the known topics; `GetTalkedToPC` is set when a conversation opens.
- State in one object with `clear()` (said once, said today, talked to the
  player, known topics), reset with `FalloutScripts::clear()`. Nothing saved.

**Engine glue** (`falloutdialogueruntime.*`, new): index built lazily from the
store (7 ms), quests from `FalloutQuests`, conditions from
`FalloutConditions`, actor values from the conditions' integration, settings
from the ESM4 GMSTs, result scripts compiled as fragments and run on the
speaker (`FalloutScripts::runResultFragment`, shared file, cached per INFO and
begin/end), voice file paths, Say/SayTo lines spoken over time (subtitle in
the message box, voice through the sound manager; a line is over when its
voice is and a reading time has passed), then the end script and the
speaker's `SayToDone <topic>` block (`runBlock` matches the topic parameter).

**Activation** (`FalloutScripts::onActivate`, shared): when no `OnActivate`
block takes the activation, or the block calls `Activate` (the default
action), the player activating an actor talks to it.

**Window** (`apps/openmw/mwgui/dialogue.*`): an ESM4 actor puts the window in
a Fallout mode: the lines go to the history (the chosen prompt as each
answer's title), the choices are the topics list (word-wrapped, by index),
Goodbye leaves; it reads the runtime's state and redraws when its serial
changes. Morrowind's path is unchanged.

**Script functions** (`falloutdialogueextensions.cpp`, new; `opcodes.hpp`,
`falloutextensions.cpp` registration): `SayTo` `cc/ll` (0x22500/1), `Say`
`c/lcl` (0x22502/3), `StartConversation` `c/cccll` (0x22504/5), `AddTopic`
`c` (0x3000500), `GetTalkedToPC` (0x3000501/2), `IsTalking` (0x3000503/4).
**Conditions**: `ConditionAnswerer::Dialogue`; `GetTalkedToPC` (50) and
`IsTalking` (141) in `falloutconditionsdialogue.cpp`, two table entries.
**Console** (`--script-console`, 0x3000430-0x3000435): `fnvtalk <ref>
<topic|->`, `fnvchoices`, `fnvchoose <n>`, `fnvdialogue <topic> <speaker>
<target>` (every INFO tested and its verdict), `fnvsayto <speaker> <target|->
<topic>`, `fnvbye`.

### Behaviour taken from the reference

Read in `/Volumes/Storage/Developer/fnv_decomp`; the code here is written
independently.

| Fact | Where |
| --- | --- |
| INFO subrecords: `NAME` add topics; `TCLT`/`TCLF`/`TCFU` and a conversation-type INFO create the conversation data; `KNAM` is an AVIF or a PERK; `DNAM` difficulty; persuasion type read as topic; INFO inserted into its topic's list for its quest after `PNAM`, appended when there is none (`kNoPreviousTopicInfo` = 0xFFFFFFFF) | `TESTopicInfo::LoadForm` (`testopicinfo.cpp`), `TESTopic::InsertInfo` (`testopic.cpp`, `AddTopicInfo`), `game_constants.h` |
| Response lines: `TRDT` opens a line, `NAM1` and the idles belong to it and are dropped without one; empty lines are not shown | `TESTopicInfo::GetResponseList` (`testopicinfo.cpp`), `MenuTopic::FillResponseList` (`menutopic.cpp`) |
| `NEXT` splits the begin script (0) from the end one (1); record flag 0x2000 = has a result script | `TESTopicInfo::GetResultScript`, `HasResultScript` (`testopicinfo.cpp`) |
| DIAL: `QSTI` finds or creates the quest's entry, `INFC`/`INFX` are links into the last one, a repeated INFO moves the earlier link; priority default 50 | `TESTopic::Load` (`testopic.cpp`, `TESTopic_Load`), `TESTopic::TESTopic` |
| Links resolved at init, dropped when the INFO is already in the quest's list or missing; inserted at their index (past the end = append) when matching | `TESTopic::InitItem`, `GetMatchingInfo` (`testopic.cpp`) |
| Top-level topics (flag 0x2) are given to the player at init | `TESTopic::InitItem` → `PlayerCharacter::NotifyTopic` |
| The matching rules (quest enabled and its conditions; say once a day; validity; link-from with `ANY`; plain/random/random-end; deferred INFO) | `TESTopic::GetMatchingInfo` (`testopic.cpp`, `FindMatchingTopicInfo`) |
| Validity: deleted, say once and said, intelligence gates on flags2 0x10/0x20 with actor value 9 against `iDialogueDummySpeakThisIntOrBelow` (name and default 4 read from `FalloutNV.exe` at the address `build/units.json` gives for `g_011d0dc8`), then conditions | `TESTopicInfo::IsInfoValidForDialogue` (`testopicinfo.cpp`) |
| Follow-ups: same rules over `TCFU`, each with its own quest | `TESTopic::GetMatchingFollowUpInfo` (`testopic_decl_variant.cpp`) |
| Topic order: priority, then name | `TESTopic::CompareTopics`, `AddTopicToSortedList` (`testopic.cpp`) |
| Greeting: forced topic or `GREETING`; its add topics and begin script; goodbye greeting forces goodbye | `MenuTopicManager::Initialize` (`menutopic.cpp`), `DialogMenu::Create` (`dialogmenu.cpp`) |
| Prompt: dumb text for a dim player, else `RNAM`, else topic name, braces removed; "is choice" = the INFO has `TCLT` | `MenuTopic::MenuTopic` (`menutopic.cpp`) |
| Next list: add topics, then the INFO's choices or the player's topics with the said topic as previous; persuasion topics (0xFD, 0x118) never listed; topic-level intelligence gates; entries without lines dropped; non-choice lists by priority | `MenuTopicManager::LoadNextTopicList`, `FillTopicList` (`menutopic.cpp`) |
| After the lines: end script, follow-up pushed and said, else next list; empty list = invalid choice list = close | `DialogMenu::LoadNextScreen` (`dialogmenu.cpp`) |
| Choosing: begin script unless run-for-rumors; goodbye flag → forced goodbye, `GOODBYE` topic → natural goodbye | `DialogMenu::HandleSelection`, `SetGoodbyeState` (`dialogmenu.cpp`), `MenuTopicManager::ProcessCurrentTopic` (`menutopic.cpp`) |
| Skill check text `[Name cur/req]`/`[Name req]` from the first GetActorValue (14) condition; speech challenge shows a chance; said INFOs dim, "always darken" dim | `DialogMenu::LoadTopicsList` (`dialogmenu.cpp`) |
| A result script runs on the speaker with its locals, then marks the INFO said, and records "said today" | `TESTopicInfo::RunResult` (`playercharacter.cpp`, 0x0061f170) |
| Voice file `Data\Sound\Voice\<plugin>\<voice type EDID>\<quest>_<topic>_<INFO & 0xFFFFFF>_<line>`; quest+topic cut to 25 (10 + 15 + what a short quest leaves); voice type from the INFO's speaker, else the NPC/creature, else the talking activator | `TESResponse::GetAudioFilename`, `GetAudioQuestTopicCombined` (`tesresponse.cpp`), `TESResponse::GetAudioFullPath` (`staging/blk_00600000_od.cpp`) |
| SayTo/Say: matched with the "conversation" filter, begin script and said at once; at the end of the speech the end script (not for run-immediately) and the `SayToDone` event | `Script::SayToFunction` (`tesscriptfunctions.cpp`), `TESObjectREFR::VoiceSoundFunction` and `MobileObject::StopCurrentDialogue` (`mobileobject.cpp`) |
| StartConversation: the player starting one activates the other; an actor starting one with the player talks to the player | `Script::StartConversation` (`tesscriptfunctions.cpp`) |
| AddTopic: added at the head unless known, list resorted | `Script::AddTopicFunction` (`tesscriptfunctions.cpp`), `PlayerCharacter::AddTopic`/`AddTopics` (`staging/blk_00940000_od.cpp`) |
| GetTalkedToPC: 0 unless the reference is an actor that has talked to the player | `GetTalkedToPCConditionFunction` (`tesconditionfunctions.cpp`) |
| Speech challenge chance formula; setting names and executable defaults (multiplier 1, speech base 50, disposition base 50, auto success 0.8; difficulties 0/25/50/75/100 — FalloutNV.esm overrides most) | `GamePlayFormulas::GetSpeechChallengeChance` (`staging/blk_00640000_od.cpp`), `TESTopicInfo::GetDifficultyLevel` (`testopicinfo.cpp`), `FalloutNV.exe` |

Checked against the data: the voice file rule names 28,767 of the 29,674
lines' files as they are in `Fallout - Voices1.bsa`
(`fnv-dialogue-census.py --voice`); the 907 others have no file in any BSA
(unvoiced lines, e.g. `VMS44` greetings).

### Deliberate divergences

- **Topic name order** is alphabetical (case-insensitive). The original
  compares first letters, then the whole names the other way round, which
  orders some names backwards.
- **The greeting stays first** in a non-choice list. The original sorts the
  whole list, greeting included, and then skips the first entry, so a topic
  above the greeting's priority (90) would take its place.
- **End scripts run when the lines are shown**, which in this window is at
  once; the original runs them when the speech stops. The order relative to
  the follow-up search is the same.
- **After a goodbye the next list is not built** (only its topics learned);
  the original builds it and closes.
- **The window stays up after a goodbye INFO** with its line and a goodbye
  link; the original closes once the line has been spoken.
- **Result scripts nested more than 16 deep** stop (an INFO whose script
  says itself would recurse).
- **Unvoiced Say/SayTo lines last** 1.5 s + 0.06 s per character of game
  time; the original waits for the voice.

## How it was tested

### Unit tests

| Suite | Cases | What they pin |
| --- | --- | --- |
| `components_tests/esm4/testloaddialogue.cpp` | 8 | the common INFO order whole (two lines, conditions, choices, add topic, speaker, skill, prompt, begin and end scripts with references); group order and the INFO-to-topic link; link-from, follow-ups, difficulty; truncated `QSTI`/`TRDT`/`TCLT`/`DNAM`, zero FormId, line parts before a `TRDT`; empty INFO; DIAL quests, links, `INFX` merge, flags, priority; default priority and links before any quest; **corpus**: FalloutNV.esm counts equal the census (18,215 / 2,283 / 23,247 / 29,674 / 21,757 / 645 / 1,107 / 420 / 11,355 / 1,411 / 1,097 / 59,664) |
| `openmw_tests/mwscript/testfalloutdialogue.cpp` | 21 | index order and links; first valid INFO of a running quest; random groups closed by a plain INFO and by random end; say once (and `clear()`); intelligence gates; disposition refusal and the filter; link-from with a topic, `ANY`, none, filtered; a whole conversation (greeting scripts in order, priority order, braces, said INFOs dimmed, talked to PC); choice lists in their own order and learned topics; goodbye INFO; empty list; no greeting; follow-up chains; skill-check text; `AddTopic` order; voice path cutting; braces; speech chance; the condition table entries |
| `components_tests/compiler/testfalloutcorpus.cpp` | +1 | every INFO result script the GECK compiled |

INFO result scripts in FalloutNV.esm: **7,147 of 7,185 compile** (3,878 with
every call implemented, 3,269 with at least one unimplemented: `additem` 916,
`removeitem` 870, `evp` 694, `addreputation` 371, ... — inventory's and
factions' calls), 38 fail on compiler gaps from the scripting milestone
(member names starting with a digit, `.1stFloorAlarm`; numeric literals
where an id is expected).

- `components-tests`: **1,878 pass**, 7 fail (the known
  `MiscToEulerAnglesZYXQuatTest`), with `OPENFALLOUT_DATA_DIR` set.
- `openmw-tests`: **645 pass**.

### In the engine, headless

```
OPENFALLOUT_BUILD_DIR=.../wt-dialogue/build OPENFALLOUT_CONFIG=.../wt-dialogue-run/config \
OPENFALLOUT_USERDATA=.../wt-dialogue-run/userdata OPENFALLOUT_JOBS=3 \
./play.sh --cell=<cell> --script-console --no-build --headless \
  --test-script=scenarios/tests/fnv-dialogue-<name>.txt --log=... --shots=...
```

| Run | Shows (logs and shots in workspace `screenshots/fnv-dialogue-<name>/`) |
| --- | --- |
| `saloon` (`GSProspectorSaloonInterior`) | Trudy's say-once greeting, then a different one; her 7 choices; a choice and the 9-entry list after it (link-from topics added); `GetTalkedToPC` on Trudy 0 → 1; Sunny's greeting and 6 choices; a two-line answer; the goodbye choice whose script starts `VCG02` stage 10 (→ `CGTutorial` 54); `SayTo` with subtitle and voice file found |
| `vcg01` (`Goodsprings`, VCG00 0 set) | the opening plays by itself: `VCG01SCRIPT`'s `SayTo VCG01Intro`, four lines, their end scripts (`SetStage VCG01 5`, then `SayTo` again), stages 5, 7, 8; all four voice files found; stops at "Can you tell me your name?", whose end script sets stage 10 (the name menu, not implemented) |
| `doc` (`GSDocMitchellHouse`) | why Doc's greeting is "We can chat later" (the first INFO whose conditions hold; a goodbye INFO), the window after it, and `fnvactivate DocMitchellREF` (his `OnActivate` block calls `Activate`) opening it |

```
fnvconditions: INFO 0x2140699, 3 conditions, subject trudyref, target player
  [0] GetTalkedToPC(0, 0) on subject == 0.00  [dialogue] -> 0.00 vs 0.00: true
Fallout dialogue: conversation with Trudy opens
Fallout dialogue: Trudy says (INFO 02104c5b line 1): Well, you've been causing quite a stir. ...
Fallout dialogue: voice file sound\voice\falloutnv.esm\femaleadult02\vfreeformg_greeting_00104c5b_1.ogg found
fnvconditions: INFO 0x2140699, 3 conditions, subject trudyref, target player
  [0] GetTalkedToPC(0, 0) on subject == 0.00  [dialogue] -> 1.00 vs 0.00: false
...
Fallout dialogue: the player says "Doc Mitchell said you could teach me to survive in the desert." ...
Fallout dialogue: running INFO 0210a1e4 begin result script on Sunny Smiles
Fallout quest VCG02: running (StartQuest)
Fallout quest VCG02: stage 10 set, current stage 10 (t 3.150 s)
Fallout quest CGTutorial: stage 54 set, current stage 54 (t 3.150 s)
```

```
Fallout quest VCG01: stage 3 set, current stage 3 (t 6.200 s)
Fallout dialogue: Doc Mitchell says VCG01Intro to Player: INFO 02104bee "You're awake. How about that."
Fallout dialogue: voice file sound\voice\falloutnv.esm\maleuniquedocmitchell\vcg01_vcg01intro_00104bee_1.ogg found
Fallout dialogue: running INFO 02104bee end result script on Doc Mitchell
Fallout quest VCG01: stage 5 set, current stage 5 (t 27.617 s)
Fallout quest VCG01: stage 7 set, current stage 7 (t 30.883 s)
Fallout quest VCG01: stage 8 set, current stage 8 (t 30.900 s)
Fallout dialogue: Doc Mitchell says VCG01Intro to Player: INFO 02104bef "Whoa, easy there. Easy. ..."
```

## Measured performance

- Index: 18,215 topics, 23,247 INFOs and 2,432 links in ~7 ms, once.
- A top-level list (the player knows 2,283 topics): 1,976 INFOs tested in
  8.7–9.3 ms the first time in a cell (first compiles and lookups), then
  1.2–1.5 ms. A choice list: 11–20 INFOs in 18–38 µs. Paid when the player
  picks something, never per frame.
- Per frame: Say/SayTo lines in progress only (a list, usually empty).
- Load time of the fuller INFO/DIAL records and the four new stores: not
  measured.

## Known remaining deltas and follow-ups

- **Not done:** the speech challenge roll and its failure topic (3 INFOs in
  FalloutNV.esm; the chance is shown, the INFO is said as a plain choice and a
  warning logged); the info-refusal substitution of a disposition refusal
  (`GetDisposition` is 15 conditions); rumors (one topic); NPC-to-NPC
  conversations (`StartConversation` between two actors, the game's
  `CreateConversation`, and its history checks); the speaker walking over
  before `StartConversation` opens the menu; `Say`'s optional actor argument;
  idles, emotions, lip sync, camera; skill-check statistics and XP;
  save/load.
- **Not verified:** a `SayToDone` block actually running (none of the three
  scenes reached one; the dispatch is there and matches the topic name);
  `Say` (as opposed to `SayTo`); the low-intelligence prompts and INFOs in
  the engine (unit tested only: the player's Intelligence is not 4 or below
  in these runs); say-once-a-day across a day boundary; the window with a
  controller; long prompts beyond what the list shows (they word-wrap).
- Say/SayTo depend on the voice's real-time length as well as game time, so
  a headless run with a fixed step needs generous frame counts (the vcg01
  script waits ~4,500 frames).
- `RepconHQFreeformScript` and 38 INFO result scripts do not compile
  (`.1stFloorAlarm`-style member names): a scripting-milestone compiler gap,
  now visible because more scripts run.

## After integration (2026-11-28)

Merged with inventory, factions and messages; see
[the joint report](../fnv-gameplay-interaction/fnv-gameplay-interaction.md).

- While the dialogue window is open, scripts now run their MenuMode blocks
  (menu 1009) instead of GameMode, as in the original; quest scripts' GameMode
  blocks pause for the conversation. Result scripts are fragments and run as
  before.
- The faction, reputation, item and note condition functions the other three
  answer now reach INFO selection with no further wiring. Over the condition
  sweeps, unanswered items fell from 4,527 (round 1) to 1,355.
- Subtitles stay on the engine's message box; quest notices raised by result
  scripts go to the corner notification.
- The combined runs (`screenshots/fnv-round2-{saloon-talk,vcg01,doc-talk}/`)
  show the same conversations as this report's.
