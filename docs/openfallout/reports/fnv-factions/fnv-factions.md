# FNV factions and reputation (2026-11-28)

Round 2, factions target. Branch `feature/fnv-factions` (base `2a2d047ca1`),
uncommitted in the worktree `wt-factions`. Spec: workspace
`docs/specs/2026-11-28-fnv-factions.md`.

## What was missing

- No `FACT` or `REPU` loader: FalloutNV.esm's 682 factions and 13 reputations
  never reached the store, so a script naming a faction or a reputation could
  not even resolve the name.
- `GetInFaction` and `GetFactionRank` answered from the NPC_/CREA record only;
  scripts could not change membership and the player's factions were the
  record's.
- No script function of the family did anything. Call sites in SCPT sources,
  quest stage results and dialogue results (workspace
  `tools/fnv-factions-census.py --calls`, saved as
  [2026-11-28-fnv-factions-census.txt](2026-11-28-fnv-factions-census.txt)):
  `RemoveFromFaction` 574, `AddReputation` 498, `AddToFaction` 372,
  `SetEnemy` 370, `SetReputation` 255, `GetReputation` 202, `GetInFaction` 146,
  `GetReputationThreshold` 130, `SendAssaultAlarm` 93, `SetAlly` 81,
  `SetFactionRank` 34, then 11 more with fewer than 20.
- Conditions: `GetReputationThreshold` was the most used function nobody
  answered (1,598 items in the ESM, 2,012 evaluations in round 1's Doc/Sunny
  sweep); `GetReputation`, `GetFactionRelation`, `GetFactionRankDifference`,
  `GetMajorCrimeCount`, `GetPCEnemyofFaction`, `GetActorFactionPlayerEnemy`
  and `GetFactionCombatReaction` were unanswered too.

## How it was implemented

### Loaders (`components/esm4/loadfact.*`, `loadrepu.*`)

- `ESM4::Faction`: EDID, FULL, every XNAM (other faction, modifier, group
  combat reaction 0-3), DATA flags (four bytes, or the one byte of 34 older
  records), CNAM (kept, unused, as the game ignores it), ranks (RNAM opens
  one; MNAM, FNAM, INAM name the rank opened last; a title before any RNAM is
  dropped), WMI1 (the REPU). FormIds go through the load order.
- `ESM4::Reputation`: EDID, FULL, ICON, MICO, DATA (the maximum).
- Truncated subrecords are skipped with a warning; the rest of the record is
  still read.
- `REC_REPU` / `REC_REPU4` added to the record type lists; `Store<ESM4::Faction>`
  and `Store<ESM4::Reputation>` in the ESM store, so editor ids of factions and
  reputations resolve in script source through the existing name index.

### Pure logic (`components/falloutfaction/`)

- `factions.*`:
  - `Reactions`: one faction's list of (other, modifier, combat reaction) with
    the game's set/modify rules for the modifier and the combat reaction.
  - `makeFriendshipsMutual`: the game's after-load check (a friend/ally that is
    not returned makes the other side a friend). FalloutNV.esm needs no change
    from it (logged: "0 one-sided friendships made mutual").
  - `combine`: how pair reactions combine (neutral < enemy < friend < ally).
  - `MembershipChanges`: an actor's changes over its record (rank -1 =
    expelled), newest first, ranks kept in a signed byte as the game does.
  - `currentFactions`, `isInFaction`, `gameFactionRank`, `recordRank`,
    `keptRank`, `setFactionRank`, `modifyFactionRank`, `relationBetween`.
- `reputation.*`: `Reputation` (fame, infamy, maximum) with the five calls,
  `getLevel` (0-3 against fReputationThresholdOne/Two/Three), `getThreshold`
  (the 0-6 code), `getFraction`; `ReputationSettings` holds the game settings
  with the executable's defaults (thresholds 0.15, 0.5, 1.0; bumps 1, 2, 4, 7,
  12), overridden by any GMST of the same name in the files (FalloutNV.esm has
  none).

### Runtime (`apps/openmw/mwmechanics/falloutfactions.*`)

- `MWMechanics::FalloutFactions::get()`: one object for the session. Built
  from the store on the first query after `reset()`; `FalloutScripts::clear()`
  (new game, load) calls `reset()`.
- Holds each faction's flags and reactions, per-actor membership changes keyed
  by the reference's FormId (the player's apart; the player's record is NPC_
  "Player", 22 factions including `PlayerFaction`), and the 13 reputations.
- A reputation change shows the game's line ("Goodsprings" + `sRepPositiveGain`
  "Fame Gained!" etc., icon path from the `sRep...Icon` settings) through a
  replaceable notifier; until messages lands it is the engine's message box,
  as the quests notifier does. A level change is logged (the game opens the
  title message there; not built).
- SetEnemy/SetAlly change the reactions and log that no combat follows (no FNV
  combat AI yet). SendAssaultAlarm/SendTrespassAlarm log and do nothing else.

### Script functions (`apps/openmw/mwscript/falloutfactionextensions.*`)

43 functions (45 names with `addfac`/`removefac`), argument forms taken from
the game's own command table (read out of `FalloutNV.exe`):

- membership: `AddToFaction`, `RemoveFromFaction`, `RemoveFromAllFactions`,
  `SetFactionRank`, `ModFactionRank`, `GetFactionRank`, `GetInFaction`,
  `GetPCInFaction`, `SameFaction`, `SameFactionAsPC`, `GetFactionRankDifference`;
- reactions: `SetEnemy`, `SetAlly` (two optional flags: segment 3),
  `GetFactionReaction`, `SetFactionReaction`, `ModFactionReaction`,
  `GetFactionRelation`, `GetFactionCombatReaction`;
- the player's standing: `Set/GetPCEnemyofFaction`, `ClearFactionPlayerEnemyFlag`,
  `Set/GetPCExpelled`, `Set/GetPCFactionAttack`, `Set/GetPCFactionMurder`,
  `GetActorFactionPlayerEnemy`;
- crime (state only): `GetActorCrimePlayerEnemy` (0), `GetMajorCrimeCount`,
  `GetMinorCrimeCount` (nothing commits crimes yet: 0), `SendAssaultAlarm`,
  `SendTrespassAlarm` (logged);
- reputation: `AddReputation`, `AddReputationExact`, `RemoveReputation`,
  `RemoveReputationExact`, `SetReputation`, `GetReputation`,
  `GetReputationPct`, `GetReputationThreshold`.

A faction or actor argument that is a `ref` local rather than an editor id is
read from the running script's locals.

### Conditions (`apps/openmw/mwscript/falloutconditionsfactions.*`)

New answerer `ConditionAnswerer::Factions`; 18 table entries: `SameFaction`
(42), `GetFactionRankDifference` (60), `GetInFaction` (71, rewired),
`GetFactionRank` (73, rewired), `GetMinorCrimeCount` (116),
`GetMajorCrimeCount` (117), `GetPCInFaction` (132), `SameFactionAsPC` (133),
`GetPCExpelled` (193), `GetPCFactionMurder` (195), `GetPCEnemyofFaction`
(197), `GetPCFactionAttack` (199), `GetFactionCombatReaction` (411),
`GetFactionRelation` (450), `GetActorFactionPlayerEnemy` (460),
`GetReputation` (573), `GetReputationPct` (574), `GetReputationThreshold`
(575). The record-only helpers they replace were removed.

### Console (`--script-console`)

`fnvfactions "<ref>"`, `fnvfaction "<faction>"`, `fnvfactionrelation "<ref>"
"<ref>"`, `fnvfactioncall "<ref|faction>" "<call>" "<faction>" <value>`
(addtofaction, removefromfaction, removefromallfactions, setfactionrank,
modfactionrank, setenemy, setally, setreaction, setpcenemy, setpcexpelled),
`fnvreputations`, `fnvrepcall "<rep>" "<call>" <side> <value>`.

## Behaviour taken from the original, and where it diverges

Facts from the reference (`/Volumes/Storage/Developer/fnv_decomp`), checked
against the disassembly of `FalloutNV.exe` where the decompilation looked
doubtful:

| Fact | Where |
| --- | --- |
| FACT layout: XNAM 12 bytes (faction, modifier, combat reaction), DATA 1 byte before form version 9 else 4, RNAM opens a rank, MNAM/FNAM/INAM fill the last one, WMI1 the REPU; CNAM ignored | `TESFaction::Load` (`FactionLoader::LoadFactionRecord`), `src/fallout_shared/tesfaction.cpp` |
| REPU: DATA is the maximum (`ReputationLimitData`) | `TESReputation::Load`, `src/tesreputation.cpp`; `include/ReputationLimitData.h` |
| Combat reaction enum 0 neutral, 1 enemy, 2 ally, 3 friend | `_FightReaction`, `include/TESFaction.h` |
| Flags: 0x8 expelled, 0x10 PC enemy, 0x20 PC attacked, 0x40 PC murder in the faction's flag word; 0x100 tracks crime | `TESFaction::GetPCAnEnemy` (`tesconditionfunctions.cpp`), `TESFaction::SetPCAttack`/`SetPCAnEnemy` (`src/staging/blk_00460000_od.cpp`), `TESFaction::SetPCExpelled` (`tesscriptfunctions.cpp`), `Actor::HasFactionThatCaresAboutCrime` (`src/fallout/ai/actor.cpp`) |
| Reaction list rules: set (remove when modifier and combat are both 0, add only non-zero), modify (add, remove at 0), set combat (add only when not neutral, new entry modifier 0), first match answers | `TESReactionForm::SetReactionValue`, `ModReaction`, `SetFightReaction`, `GetFactionCombatRelation`, `src/fallout_shared/tesreactionform.cpp`; `TESReactionForm::GetReaction`, `src/fallout/ai/actor.cpp` |
| After-load reciprocity check (friend/ally not returned → other side made friend) | `TESFaction::CheckFactionReactions`, `tesfaction.cpp` |
| SetEnemy/SetAlly argument meaning (optional flags: neutral instead of enemy, friend instead of ally) | `Script::SetEnemyFunction`, `Script::SetAllyFunction`, `tesscriptfunctions.cpp` |
| Membership: record entries with rank > -1, then changes (rank -1 expels, others add); `IsInFaction` counts any record entry not expelled; changes stored newest first, rank a signed byte | `Actor::IntegrateFactionLists`, `Actor::IsInFaction`, `Actor::AddFaction`, `Actor::RemoveFaction`, `Actor::SetFactionRank`, `Actor::ModFactionRank` (`actor.cpp`); `ExtraFactionChanges::SetFactionRank`, `RemoveFaction`, `ExpelFromAllFactions` (`src/fallout_shared/extradataobjects.cpp`) |
| `GetFactionRank` answers 1 for a member, -1 otherwise (see below) | `Actor::GetFactionRank` at 0x8b8290, disassembly |
| Record rank for SameFaction / GetFactionRankDifference; for the player an expelling faction does not count | `TESActorBaseData::GetFactionRank`, `src/fallout_shared/tesactorbasedata.cpp`; `Script::SameFactionConditionFunction`, `GetFactionRankDifferenceConditionFunction` (`tesconditionfunctions.cpp`) |
| Actor-to-actor relation: pairs of current factions combined in order, ally stops, a faction of mine with the PC-enemy flag makes the answer enemy towards the player ("from crime") | `Actor::GetFactionFightReaction`, `UpdateFightReaction` (`CombineFightReaction`), `actor.cpp`; `GetFactionRelationConditionFunction`, `GetActorFactionPlayerEnemyConditionFunction` |
| Reputation arithmetic: bump sizes 1-5 only, fame/infamy clamped to the maximum on add and to 0 on remove, exact add clamps only above, exact remove only below, set unclamped | `TESReputation::ApplyReputationChange`, `RemoveReputation`, `AddReputationValue`, `RemoveReputationExact`, `SetReputationValue`, `src/tesreputation.cpp` |
| Level 0-3 from value/maximum against the three thresholds | `TESReputation::GetReputationLevel` (0x616950), `tesreputation.cpp`; ratio functions at 0x616a20/0x616a40, `src/staging/blk_00600000_od.cpp` |
| Threshold code table (modes 0, 1, 2; 1 when both levels are 0) | 0x616a90, `src/staging/blk_00600000_od.cpp`, confirmed against the disassembly |
| Setting names and defaults (fReputationThreshold*, fReputationBump*), message settings per call (sRepPositiveGain/Loss, sRepNegativeGain/Loss and their icons) | static initialisers in `FalloutNV.exe` (string and float operands read from the executable) |
| Script command argument forms (which arguments are optional, 0..1 / 0..2 range checks) and which handler each name runs | the command table in `FalloutNV.exe`; handlers 0x5ddbb0-0x5ddf10 |
| Condition versions don't range-check the side/mode | `Cmd_GetReputation_Eval`, `Cmd_GetReputationThreshold_Eval`, `Cmd_GetReputationPct_Eval`, `tesconditionfunctions.cpp` |

Deliberate divergences:

- **`ModReaction` dropping a combat reaction.** The game removes an entry whose
  modifier comes back to 0 even when it carries a combat reaction, so
  `ModFactionReaction` can silently erase an enemy/ally setting. Here the
  entry stays while its combat reaction is not neutral.
- **The fourth branch of `Actor::GetFactionFightReaction`** (both actors with
  changes) does not set the "from crime" flag the other three set. Here every
  path sets it, so `GetActorFactionPlayerEnemy` answers the same whether or
  not scripts touched the actors.
- **`RemoveReputation` on infamy** shows the "infamy gained" icon in the game;
  here the "infamy reduced" icon, as `RemoveReputationExact` uses.
- **A reputation with a maximum of 0** divides by zero in the game; here its
  fraction is 0. No REPU in FalloutNV.esm has a maximum of 0.
- **Out-of-range side/mode in a script** makes the game's command fail; here
  the call does nothing (getters answer 0) and logs a warning.

Kept although it looks wrong — **`GetFactionRank` answers 1 for any member.**
In 1.4.0.525 `Actor::GetFactionRank` walks the merged faction list and
answers 1 when the faction is in it, -1 otherwise, whatever the rank (its
locals in the PDB, `irank`, say a rank was meant). The content is authored
against that: 55 of the 64 `GetFactionRank` conditions are terminal
conditions testing `>= 1` on factions whose members are at rank 0, which a
true rank would make false. Two dialogue conditions test `== 2` and `== 8`
(Brotherhood); they are dead in the shipped game and stay dead here.
`ModFactionRank` starts from this answer too, as in the game. The true kept
rank is in `getKeptRank` and the console dumps.

## How it was tested

### Unit tests

- New: `esm4/testloadfact.cpp` (7: full record, one-byte DATA, truncated
  subrecords, titles before a rank, empty record, REPU, truncated REPU DATA),
  `falloutfaction/testfactions.cpp` (19: reaction rules, reciprocity, combine
  order, membership/expel/expel-all, signed-byte rank, Set/ModFactionRank,
  player record rank, actor relation, reputation levels, bumps, clamps,
  threshold codes for every case), `falloutfaction/testfactionscorpus.cpp` (3:
  FalloutNV.esm counts match the census — 682 FACT, 13 REPU, 1,314 XNAM with
  179/264/472/399 neutral/enemy/ally/friend, 111 ranks, 46 WMI1; every WMI1
  names a REPU; friendships are mutual after the check), and an
  `openmw-tests` case that the 18 functions are answered by factions.
- `components-tests` (with `OPENFALLOUT_DATA_DIR`): 1,905 run, 1,898 pass,
  the 7 known `MiscToEulerAnglesZYXQuatTest` failures.
- `openmw-tests`: 625 run, 625 pass.
- The conditions census test now shows a factions column. By use over the
  ESM's 68,005 conditions: nobody answers 4.2% (6.6% before); on INFO 1.1%
  (3.8%); lists answered whole 92.7% (the column now counts every answerer
  other than "nobody", not only the engine's).

### In the engine, headless

| Run | Test script | Log | What it shows |
| --- | --- | --- | --- |
| Goodsprings | `scenarios/tests/fnv-factions-goodsprings.txt`, `--cell=GSDocMitchellHouse --script-console` | workspace `screenshots/fnv-factions-goodsprings/run.log`, excerpt [2026-11-28-fnv-factions-goodsprings.log](2026-11-28-fnv-factions-goodsprings.log) | see below |
| First minute | `scenarios/tests/fnv-factions-start60.txt`, `--cell=Goodsprings --script-console`, 60 s at 1/60 s | `screenshots/fnv-factions-start60/run.log` | the game's own scripts in the first minute |

Goodsprings run:

- Factions against the records (`tools/fnv-factions-census.py --members`):
  Doc Mitchell `GoodspringsMilitiaFaction`, `GoodspringsFaction`,
  `DoctorsDialogueFaction`, all rank 0; Sunny six factions including
  `SunnySmilesFaction`; the player the 22 of NPC_ "Player". Same as the records.
- `GoodspringsFaction`: flags 0x101, reactions as the record. Doc to the
  player: 0 (neutral); Doc to Sunny: 2 (ally, through `GoodspringsFaction`'s
  ally reaction to itself).
- Every reputation at 0: thresholds 1 1 1.
- Goodsprings made an enemy of the player from the console: Doc to the player
  becomes 1. Then `fnvsetstage VMS16 100` runs the game's own stage result
  script: `SetEnemy GoodspringsFaction PlayerFaction 1 1` and the same for
  `GoodspringsRingoAlliesFaction` (both now neutral both ways; Doc to the
  player 0 again), `AddReputation RepNVGoodsprings 1 5` (fame 0 → 12 of 15,
  level 2, thresholds mixed 0 / fame-led 5 / infamy-led 0) and
  `AddReputation RepNVPowderGanger 0 5` (infamy 0 → 12 of 30, level 1,
  thresholds 0 / 0 / 4). These are the values the table gives.
- Membership from the console: RemoveFromFaction, AddToFaction rank 2,
  ModFactionRank +3 (rank 1 + 3 = 4, the game's arithmetic),
  RemoveFromAllFactions (every record faction and every change at -1), and
  SetFactionRank on the player (adds `NCRFactionNV` at 1).
- Reputation from the console: RemoveReputation size 2 (12 → 10),
  AddReputationExact 999.9 infamy (clamped to 15, thresholds 2 0 0),
  SetReputation fame 0 (thresholds 0 0 6).
- Condition sweeps (`fnvconditionsall INFO` against Doc and Sunny): no faction,
  reputation or crime function left in the unanswered list. Round 1's sweep
  had `GetReputationThreshold` 2,012, `GetFactionRelation` 17,
  `GetReputation` 10, `GetFactionRankDifference` 4, `GetMajorCrimeCount` 4,
  `GetPCEnemyofFaction` 2, `GetActorFactionPlayerEnemy` 2 unanswered. True
  INFO lists against Doc: 1,034 (round 1: 985), Sunny 953 (905).

First minute: no faction call changes anything (the only faction log line is
the runtime being built); reputations stay 0. The script census of calls with
no implementation went from 106 distinct to 97; `getreputationthreshold` (48
executions in the first minute in round 1) is gone from it, and so are
`removefromfaction` and the rest of the family.

No screenshots: nothing here changes the picture; the evidence is the log.
The message box a reputation change opens was not looked at (the runs hide
the interface).

## Measured performance

- Condition sweeps: 0.27 µs per INFO list against Doc on the second sweep
  (6,068 µs for 22,471 lists), the same order as round 1's 0.17-1.1 µs. The
  first sweep in a session costs more (2.6 µs per list against Doc) because it
  loads the cells of references conditions name, as before.
- Fallout script runtime, first minute: 136 µs a frame against round 1's 124 µs
  on the same script. The machine was shared with three other agents' builds,
  and no faction call runs in that minute, so this difference was not
  attributed; not measured in isolation.
- Building the runtime (682 factions, 1,314 reactions, the settings scan)
  happens once per session on the first query; not timed.
- Each membership query merges the actor's record list with its changes on
  the fly (lists of a handful of entries; the player's has 22). Not cached.

## Known remaining deltas and follow-ups

- **No AI acts on any of it.** SetEnemy/SetAlly change reactions, but nothing
  starts or stops combat; SendAssaultAlarm and SendTrespassAlarm only log.
- **Crime**: counts exist on each faction but nothing commits a crime, so they
  stay 0; `GetCrime` (122) and the crime → reputation penalty
  (fReputationMinorCrimeNeg 2, fReputationMajorCrimeNeg 30) are not built.
- **Reputation title message** (the modal "title" notice on a level change,
  `GetReputationTitle` and the `sRepTitle...` settings) and the Pip-Boy page
  are not built; a level change is logged. Disguises, companions, save/load:
  not done (out of scope).
- **The notification** goes through the engine message box until messages'
  corner notification is wired (`FalloutFactions::setNotifier`).
- **Not verified**: the message box's look; dialogue result scripts calling
  these functions (they run once dialogue lands); creature faction lists from
  templates (`ESM4::Creature` is read directly, NPC templates are followed).
- `GetIsPlayableRace` (254) is a race function, left alone.

## After integration (2026-11-28)

Merged with dialogue, inventory and messages; see
[the joint report](../fnv-gameplay-interaction/fnv-gameplay-interaction.md).

- Reputation changes now go to the corner notification, the reputation's name
  over the line, with the icon the game setting names
  (`FalloutFactions::setNotifier`, set from `falloutscripts.cpp`).
- Reviewed against the reference: `Actor::GetFactionRank` (0x008b8290) answers
  1 for any member and -1 otherwise, so keeping that answer is right.
- Dialogue now asks these condition functions through INFO selection.
