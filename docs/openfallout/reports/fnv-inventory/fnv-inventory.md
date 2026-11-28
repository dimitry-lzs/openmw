# FNV inventories: contents of actors and containers, levelled items, equipment (2026-11-28)

Round 2 target "inventory" (spec: workspace `docs/specs/2026-11-28-fnv-inventory.md`,
coordination: `docs/plans/2026-11-28-round2-targets.md`). Branch
`feature/fnv-inventory`, base `2a2d047ca1`. Uncommitted, as the conventions
require until the report is approved.

## What was missing

- No FNV reference had an inventory. ESM4 NPCs and creatures owned an empty
  Morrowind `ContainerStore`; the NPC's `CNTO` list was only read to pick the
  armour the renderer draws.
- The loaders dropped what inventories need: `COED` (owner, global or rank,
  item condition) after `CNTO` and after `LVLO`, `LVLG` (a global that
  replaces the chance of nothing), the armour damage threshold (`DNAM`) and
  the weapon's type and ammunition (`DNAM`, `NAM0`). `KEYM` records had no
  store, so no script could name a key.
- `AddItem` (1,228 call sites in FalloutNV.esm's scripts, stage results and
  dialogue results), `RemoveItem` (1,060), `GetItemCount` (411), `EquipItem`
  (127), `AddItemHealthPercent` (107), `GetEquipped` (100), `UnequipItem`
  (43), `RemoveAllItems` (42) and `Drop` (4) compiled to "missing function"
  no-ops (counts: workspace `tools/fnv-inventory-census.py --calls`).
- The condition `GetItemCount` (1,035 CTDA items in the file, 939 on INFO)
  answered from the record's list with levelled lists unresolved, and not at
  all for the player; `GetEquipped` (206 items) and `GetWeaponAnimType`
  answered nothing.

## What the game files say

`tools/fnv-inventory-census.py --records` over FalloutNV.esm:

| Fact | Number |
| --- | --- |
| NPC_ / CREA / CONT / LVLI records | 3,816 / 1,578 / 2,478 / 2,738 |
| CNTO (all 8 bytes): NPC_ / CREA / CONT | 16,166 / 1,568 / 6,595 |
| COED (all 12 bytes) after a CNTO: NPC_ / CREA / CONT | 1,345 / 16 / 94 |
| LVLO (all 12 bytes) / COED after an LVLO / LVLI with one | 13,319 / 1,926 / 437 |
| LVLG | 37 |
| LVLF values 0 / 1 / 2 / 3 / 4 | 445 / 97 / 540 / 1,128 / 528 |
| CNTO naming a levelled list: NPC_ / CREA / CONT | 13,378 / 596 / 4,826 |
| COED owners | 2 NPC_; every other one has none (it carries a condition) |

- A COED never appears without a CNTO or LVLO before it; it belongs to that
  entry (the original's `TESLevItem::LoadForm` attaches it to the last LVLO).
- The item argument of every inventory call is an editor id
  (`--firstargs`), except two malformed calls; `RemoveAllItems`' target is a
  quest's reference variable in 14 of its 42 calls.
- No `iLevItemLevelDifferenceMax` or message GMST is in FalloutNV.esm: the
  executable's defaults apply (0; "added", "removed", "(s)", "was equipped",
  "was unequipped"), read out of `FalloutNV.exe`.

## How it was implemented

### Loaders (`components/esm4/`)

- `inventory.{hpp,cpp}`: `ItemStackData` (owner, global-or-rank, condition)
  and `readItemStackData`, which skips a COED of any size but 12. An owner of
  0 stays 0 (adjusting it into the file's load order slot turned "no owner"
  into a FormId — caught in the engine, see below).
- `loadnpc`, `loadcrea`, `loadcont`: `mInventoryData`, one entry per CNTO,
  the default where no COED follows.
- `loadlvli`: `mLvlObjectData` per LVLO, `mChanceNoneGlobal` (LVLG), and the
  members that were left uninitialised (`mHasLvlItemFlags`, ...) now start
  cleared.
- `loadarmo`: `mArmorRating` and `mDamageThreshold` from DNAM (4 bytes FO3,
  12 FNV). `loadweap`: `mAnimationType` (DNAM's first field) and `mAmmo`
  (NAM0), FO3/FNV only.
- `Store<ESM4::Key>` joined the ESM store (`esmstore.hpp`, `store.cpp`,
  `components/esm/records.hpp`): keys get names and editor ids. No cell
  reference list was added, so placed keys stay unloaded as before.

### Pure logic (`components/falloutinv/`, new)

- `levelledlist.{hpp,cpp}`: levelled item resolution with the original's
  rules (see "Facts taken from the reference"). A list is kept sorted by
  level as the game keeps it; the chance of nothing comes from the global
  when one is set; "all below" caps the level at the list's highest entry and
  takes every entry down to the level difference (0: no limit); "each in
  count" makes n picks; otherwise one pick (or, with "use all", every entry
  after one chance roll) times the count; nested lists recurse with the
  pick's count; stacks merge when item, data and list agree. Random numbers
  come from a seeded generator, so a reference resolves the same way on every
  run. `components/esm4/levelledpick.*` (the creature work's pick) is left
  untouched: its rules differ (no level-0 rule, chance rolled after
  eligibility), and changing it would change which creatures stand where.
- `inventory.{hpp,cpp}`: `Inventory` of `Stack`s (item, count, condition,
  owner, equipped, the two EquipItem/UnequipItem locks, origin, source list).
  `remove` takes the worn stack first, as RemoveItem on an actor wearing the
  item does; `equip` splits one off the best-condition stack.
- `equipment.{hpp,cpp}`: `chooseStartingArmor` (the original's outfit
  choice), `chooseWeapon` (simplified, see deltas), the condition factors,
  and the weapon-type → animation-group table GetWeaponAnimType answers with.

### Runtime (`apps/openmw/mwmechanics/falloutinventory.{hpp,cpp}`, new)

- One inventory per reference FormId (the player under a key of its own),
  built the first time anything asks, kept for the session, dropped by
  `reset()` on a new game (`statemanagerimp.cpp`). Nothing is saved.
- Built from: an NPC's "use inventory" template record
  (`ESM4Npc::getInventoryRecord`), a creature's template chain (the same
  chain and seed `ESM4Creature` resolves, flag "use inventory"), a
  container's base, the player's NPC_ "Player" record. Levelled entries
  resolve at the actor's level (`FalloutActorValues::getLevel`), or the
  player's for containers and for script calls (no encounter zones yet); an
  entry's own COED condition overrides what the list gave.
- Actors (NPCs, creatures, the player) then put on their outfit:
  `chooseStartingArmor` over the armour they carry, then a weapon.
- Item names and types come from the stores (`ESMStore::find`).
- Notices to the player go through the Morrowind message box, as the quests
  notifier does, with the original's wording and only for the item types the
  original announces (not notes).

### Script functions (`apps/openmw/mwscript/falloutinventoryextensions.{hpp,cpp}`, new)

| Function | Arguments | Opcode |
| --- | --- | --- |
| AddItem | item, count, [hide message] | `0x22600/1` |
| RemoveItem | item, count, [hide message] | `0x22602/3` |
| EquipItem | item, [no unequip], [hide message] | `0x22604/5` |
| UnequipItem | item, [no equip], [hide message] | `0x22606/7` |
| AddItemHealthPercent | item, count, health fraction, [hide message] | `0x22608/9` |
| RemoveAllItems | [target], [retain ownership], [hide message] | `0x2260a/b` |
| GetItemCount | item | `0x3000600/1` |
| GetEquipped | item | `0x3000602/3` |
| Drop | item, count | `0x3000604/5` |

A levelled list is resolved where the original resolves one (AddItem,
AddItemHealthPercent; RemoveItem takes what the list gave this inventory); a
form list stands for each item in it (AddItem, RemoveItem, GetItemCount,
GetEquipped).

### Conditions (`apps/openmw/mwscript/falloutconditionsinventory.{hpp,cpp}`, new)

`ConditionAnswerer::Inventory`; table entries 47 `GetItemCount`, 108
`GetWeaponAnimType` (new) and 182 `GetEquipped` (new).

### Console (`--script-console`)

- `fnvinv <record>`: every stack, its condition, whether it is worn, and
  where it came from (record, levelled pick from which list, script, moved).
- `fnvinvcall <record> <additem|removeitem|equipitem|unequipitem|count|equipped|removeallitems> <item> <count>`.
  (`count`/`equipped` because `GetItemCount` is a Morrowind function name the
  console's dialect will not take as a word.)

## How it was tested

### Unit tests

- `apps/components_tests/esm4/testloadinventory.cpp` (9): COED belongs to the
  CNTO before it; a COED with no CNTO and a truncated COED are skipped; LVLO
  COED and LVLG; a list without flags starts cleared; ARMO DNAM read and a
  DNAM of another size skipped; WEAP type and ammunition; and a corpus test
  that reads FalloutNV.esm for the census counts.
- `apps/components_tests/falloutinv/testfalloutinv.cpp` (27): the seeded
  generator; eligibility with and without "all below", the level difference,
  nothing below the lowest entry, level-0 entries; chance of nothing from the
  global and as a share of picks; count scaling, "each in count", "use all",
  nested lists with their data, a cycle, a zero count, condition clamping;
  stack merging, removal order, equip/unequip splitting and merging,
  `takeAll`; the outfit choice (best per slot, ties, full-body pieces,
  broken/locked pieces, overlap), the condition factors, the animation table
  and the weapon choice.
- `openmw_tests/mwscript/testfalloutscripts.cpp`: the "unknown call on a
  reference" case used `GetItemCount` as its unknown call; it now uses
  `IsSpellTarget`.

Counts on the final tree, with `OPENFALLOUT_DATA_DIR` set so the corpus
tests read FalloutNV.esm:

- `components-tests`: 1,913 run, 1,905 pass, the 7 known
  `MiscToEulerAnglesZYXQuatTest` failures, `BhkScratch.dump_real_files`
  skipped. 36 of them are new.
- `openmw-tests`: 624 run, 624 pass.

### In the engine, headless

Every run with the worktree's own build, config and user data
(`./play.sh ... --headless --no-build --test-script=... --log=... --shots=...`).
Logs and shots in the workspace, `screenshots/fnv-inventory-*/` (`game.log`
in each).

| Run | Script | What it shows |
| --- | --- | --- |
| `--cell=GSDocMitchellHouse --script-console` | `scenarios/tests/fnv-inventory-goodsprings.txt` | `fnvinv` of Doc Mitchell, Sunny Smiles, Cheyenne, the dresser in Doc's house, Victor and the player; the script calls through the game's own stage results and the console; the INFO condition sweep |
| `--cell=Goodsprings --script-console` | `fnv-inventory-vcg01.txt` | the opening (the quests report's VCG00/VCG01 chain) with the player and McMurphy dumped before and after |
| `--saloon-sit`, `--saloon-trudy`, `--mitchell-sitting`, `--cell=GSProspectorSaloonInterior` | `fnv-inventory-cast.txt`, `fnv-inventory-cast-saloon.txt` | the saloon cast and Doc Mitchell, before (baseline `2a2d047ca1`, the work stashed and the tree rebuilt) and after |

**Inventories against the records** (`fnvinv` beside
`tools/fnv-inventory-census.py --inventory`):

- Doc Mitchell (level 1): his record's Field Hand Outfit (OutfitRepublican02,
  worn) and Stimpak, and one pick from each of his five levelled lists:
  LootChemsHealing100 gave Dirty Water, the two LootChemsHealing75 gave
  Dirty Water and a Stimpak (the second came up empty, its chance of nothing
  is 25), CapsChange100 8 caps, ClutterDoctor100 an Earnings Clipboard,
  FoodGeneric100 a Nuka-Cola. GetItemCount Stimpak answers 2.
- Sunny Smiles (level 2): Leather Armor at the record's COED condition 0.30,
  worn; WithAmmoNVVarmintRifleLoot ("use all") gave the 5.56mm round, 9 of
  the 10 "75%" rounds, the 5 of 8 cases that passed their 25% chance of
  nothing, and from CondNVVarmintRifleLoot ("all below", level 2: the three
  level-1 entries) a Varmint Rifle at its entry's condition 0.35, drawn.
- Victor (creature, inventory from his template VSecuritronMk1TEMPLATE
  through the "use inventory" flag 0x100): the template's launcher, SMG,
  missiles and robot rounds, 14 of 20 and 23 of 30 rounds from the two 75%
  lists, the SMG drawn.
- Cheyenne: no CNTO, nothing. The dresser: its one entry is a "use all" list
  with 90% chance of nothing, which came up empty.
- The player: the Player record's Pip-Boy and glove, worn.

**Script functions.** VCG00 stage 0's `Player.RemoveItem Pipboy 1 1` and
`PipboyGlove 1 1` removed both silently. VMS38 stage 45 gave a Hunting Rifle
at 65% (`AddItemHealthPercent`) and nine .308 rounds, with the notices on
screen; the console then equipped the rifle ("Hunting Rifle was equipped.")
and removed four rounds ("4 .308 Round(s) removed"). VCG03 stage 10's
`Set VCG03.nHealingPowdersAtStart to Player.GetItemCount NVHealingPowder`
read 3 after three were added (log: `Fallout script GetItemCount ...: 3
(VCG03 stage 10 result)`). On Doc: a levelled list added three times
(Med-X, Dirty Water, ...), armour added, equipped with the lock, taken off,
RemoveItem Stimpak 100 removed the 3 he had.

![added notices](notices-added.jpg)
![equipped and removed notices](notices-equipped-removed.jpg)

**Conditions.** `fnvconditionsall INFO "SunnyRef" "player"` (22,471 lists,
41,968 items): GetItemCount, GetEquipped and GetWeaponAnimType are no
longer in `fnvconditionstats`' unanswered list (GetWeaponAnimType had 10
unanswered calls in the same sweep before).

**Quest scripts now read real counts.** In the first 20 s of a game,
VMQCaesarFailScript, VMS03/43/44QuestScript and VNPCFollowersQuestSCRIPT call
GetItemCount (logged at Verbose). The follower script checks that each
companion holds its hidden weapon and adds one when the count is below 2; the
companions' records give 2, so nothing was added (no AddItem in either log
but the test's own).

**No NPC's starting picture changed.** The renderer is untouched and still
draws what it drew. Pixel comparison (a pixel differs when a channel differs
by more than 8/255):

- Joe Cobb (`--saloon-sit`), Trudy with Joe and the settler (`--saloon-trudy`),
  and the settler at the bar: 0 differing pixels, both frames.
- Doc Mitchell: the first after run differed (24,348 pixels round Doc): he
  stood on his chair instead of starting seated — the "starting seated"
  placement did not happen in that run (no "placed on seat slot" line in its
  log). Two more after runs are pixel-identical to the baseline. The sit
  placement races with `tai` on frame 3; nothing in it reads an inventory.
- Sunny Smiles: the camera, put in place with `tcl` and `SetPos`, ends at a
  slightly different height in every run, baseline included (three runs,
  three framings), so the whole frame differs; the crops show the same
  leather armour in each.
- The worn-armour comparison logged with every NPC inventory built
  (`compareWithRendering`): 0 NPCs whose model armour differs from what is
  drawn, in the Goodsprings and opening runs (19 inventories built, the player, two creatures and a container among them).

![saloon before/after](cast-saloon-before-after.jpg)
![Doc Mitchell before/after](cast-doc-before-after.jpg)
![settler before/after](cast-settler-before-after.jpg)
![Sunny in three runs: before, after, after](cast-sunny-three-runs.jpg)

## Measured performance

- Building an inventory: 20-60 us each (`fnvinv`'s running figure: 7
  built in 252 us in the Goodsprings run, 11 in 220 us in the opening),
  levelled lists included. Built once per reference, on first ask.
- No per-frame cost of its own: nothing runs unless a script, condition or
  console asks. A script's GetItemCount is a scan of the reference's stacks
  (a handful) and, for a form list, of the list.

## Known remaining deltas and follow-ups

- **Rendering is not driven by the model.** `ESM4NpcAnimation` still draws
  every armour piece the record's list resolves to with its own levelled
  rule, so EquipItem/UnequipItem change the model, conditions and scripts but
  not the picture. Every NPC built in these runs wears in the model what it
  is drawn in, but that is checked only for the NPCs built (the log line
  stays to find the first that differs). Wiring the renderer to the model is
  the next step and must repeat the before/after shots.
- **Weapon choice is simplified.** The original's InventoryChanges::GetBestWeapon
  scores weapons by skill, strength, luck, fatigue and DPS; the model takes a
  weapon that has ammunition over one without, then damage for its
  condition. Visible consequence: McMurphy draws his 9mm SMG, not his shovel,
  so VCG00 stage 100's `McMurphyREF.unequipitem dlc04shovel` finds it not
  worn (the original's choice for him was not checked).
- **What equipping displaces** (armour sharing a biped slot, the other
  weapon, other ammunition) is the usual Gamebryo rule; the reference's
  Actor::AddWornItem was not traced to confirm it.
- **The player puts on its record's outfit** (the Pip-Boy and glove) as NPCs
  do; that the original equips them at this point was not checked.
- **Not done:** using items through EquipItem (food, chems, books: logged and
  refused), placing dropped items in the world (`Drop` only removes),
  ownership and theft, item scripts (OnAdd/OnEquip), encounter zone levels
  (containers and script calls use the player's level), the weight and value
  of inventories, `RemoveAllTypedItems` (268 call sites, not in the spec),
  `GetWeaponHealthPerc` (the query is there, integration wires it), save and
  load.
- **No stores for NOTE, CHIP, CMNY, CCRD.** Such items count and move by
  FormId, but scripts cannot name chips and caravan items by editor id
  (CHIP: 75 AddItem calls), and their notices show the FormId. A NOTE store
  probably belongs with the messages target (AddNote).
- `RemoveAllItems` to a target named by a quest's reference variable (14 of
  42 calls) does not resolve the variable: the 'c' argument is a name. The
  items are then removed, and a warning says so.
- AddItem with a count of 0 or less adds nothing; the original passes a
  negative count on. Not seen in the game's scripts.

### Deliberate divergences from the original

- Armour desirability uses the item's condition as a fraction. The original
  passes the item's absolute health to a factor that expects a fraction
  (InventoryChanges::GetBestArmor → CombatFormulas::CalcArmorRating), so the
  condition never lowers a piece's worth; that is taken for a bug.
- A levelled list that contains itself, directly or not, stops at a depth of
  16; the original recurses until the stack runs out.
- Random numbers come from a generator seeded by the reference (and by a
  counter for script calls), not the game's global Mersenne Twister, so a run
  repeats. The distribution is the same.

## Facts taken from the reference

Behaviour, constants and layouts taken from `/Volumes/Storage/Developer/fnv_decomp`
(the code is our own):

- `TESLeveledList::CalculateCurrentFormList` (`src/fallout_shared/tesleveledlist.cpp`):
  level below 1 is 1; "all below" caps the level at the highest entry;
  "calculate for each item in count" makes n picks, nested lists resolved
  with the pick's count; otherwise one pick, or with "use all" one chance
  roll and every entry, scaled by the count; results merged into the output.
- `TESLeveledList::CalculateCurrentForm` (same file): the chance of nothing
  is rolled first; the lowest eligible level is the level minus the level
  difference, or no limit with a difference of 0; the run of eligible
  entries starts at each new level until one reaches the lowest level;
  entries of level 0 never start one; the pick is uniform over the run.
- `TESLeveledList::GetChanceNone`, `GetAllBelow` (flag 1), `UsesAllEntries`
  (flag 2, each in count), `GetUseAll` (flag 4) (same file): a chance global
  overrides LVLD.
- `TESLeveledList::AddLeveledObject` (`src/staging/blk_00480000_od.cpp`):
  entries kept sorted by level, equal levels in file order.
- `TESLevItem::LoadForm` (`src/fallout_shared/teslevitem.cpp`): LVLO is 12
  bytes, a COED belongs to the LVLO before it, LVLG is the chance global.
- `TESLevItem::GetMaxLevelDifference` and the initializer of
  `iLevItemLevelDifferenceMax` (`src/generated/global_object_initializers2.cpp`):
  default 0; FalloutNV.esm does not set it.
- `ContainerItemExtra::Load`, `Compare`, `IsDefault`, `AdjustHealthPercent`
  (`src/fallout_shared/containeritemextra.cpp`): COED is owner, global-or-rank,
  health; the default is no owner and full health; health is clamped to
  [0, 1]; the save code writes a global when the owner is an NPC_.
- `TESContainer::AddObject`, `AddContainerContents`, `ScaleEntryCounts`,
  `ApplyHealthPercentToContainer` (`src/fallout_shared/tescontainer.cpp`):
  stacks merge on equal object and extra data; a health applied to a
  container replaces every stack's.
- `TESContainer::AddContainerToReference` (same file): the "added" notice is
  one line for one stack, `"%i %s%s %s"` above one, `"%s %s"` for one, only
  for the item form types it lists (not notes).
- `Script::AddItemFunction` (`src/fallout_shared/tesscriptfunctions.cpp`,
  0x005b4be0): item, count, hide flag (hidden only when 1); a levelled list
  is resolved for the reference's calculated level and the count; a form
  list adds the count of each entry; a weapon of type below 10 comes at
  health 0.999 (`DAT_010231e0`, read from FalloutNV.exe).
- `TESObjectREFR::GetCalcLevel` (`src/fallout_shared/tesobjectrefr.cpp`):
  the encounter zone's level, else the player's.
- `InventoryChanges::InitLeveledItems` (`src/fallout_shared/inventorychanges.cpp`):
  each levelled CNTO resolved at the actor's level (a container's calculated
  level), the entry's own COED health applied over the result.
- `Script::RemoveItemFunction` (`inventorychanges.cpp`, 0x005b4e90): a
  levelled list stands for what it gave, a form list for each entry; an
  actor's count is clamped to what it has; the worn item goes first and is
  unequipped; the notice uses sRemoveItemfromInventory and only reaches the
  player when not hidden (any non-zero flag).
- `Script::RemoveAllItemsFunction` and `InventoryChanges::RemoveAllItems`
  (`tesscriptfunctions.cpp`, `inventorychanges.cpp`): arguments target,
  retain ownership, hidden; the player's quest items stay (taken off);
  unplayable biped items stay; moved items keep the owner with the flag;
  one notice per stack when the target is the player.
- `Script::EquipItemFunction` (`tesscriptfunctions.cpp`) and
  `Actor::QueueEquipObject`, `Actor::EquipObject` (`src/fallout/ai/actor.cpp`):
  an item already worn only gets its lock; nothing is equipped that the actor
  does not carry; armour, weapons and ammunition are worn, food, chems and
  books used; the player's notice is `"%s %s."` with sEquipItemOnPlayer.
- `Script::UnEquipItemFunction` (`src/fallout_shared/tesscriptfunctions_ctx_variant.cpp`):
  item, lock, hide; sUnequipItemOnPlayer.
- `Script::DropItemFunction` (`tesscriptfunctions.cpp`): item and count,
  removed with the drop flag.
- `TESNPC::InitDefaultWorn` (`src/fallout_shared/tesnpc.cpp`, there named
  `UpdateModel3D`): biped slots 0-19 in order, the best piece per slot; a
  slot the chosen upper-body piece fills is skipped; a piece chosen for
  another slot that fills the upper body is not put on; then the weapon.
- `InventoryChanges::GetBestArmor` (`inventorychanges.cpp`): desirability is
  damage threshold plus the condition-scaled rating, health above 0
  required, the first of equal pieces kept, starting from -FLT_MAX
  (`DAT_01015f5c`).
- `CombatFormulas::CalcArmorRating`, `GetArmorConditionFactor`,
  `GetWeaponHealthConditionMultiplier` (`src/fallout_shared/combatformulas.cpp`):
  armour factor 1 above 0.5 (`DAT_01011588`), falling linearly below;
  weapon factor 1 above 0.75, 0.67 less per unit below.
- `TESBipedModelForm::FillsBipedSlot` (`src/fallout_shared/tesbipedmodelform.cpp`):
  a slot is a bit of the part mask.
- `Script::GetItemCountConditionFunction`, `GetEquippedConditionFunction`,
  `GetWeaponAnimTypeConditionFunction` (`src/fallout_shared/tesconditionfunctions.cpp`):
  0 for something with no container; a form list sums (GetItemCount) or
  matches any (GetEquipped); GetWeaponAnimType maps the weapon type through
  a table (`DAT_0118a838`, read from FalloutNV.exe: 1,2,3,4,4,5,6,5,7,8,9,10,11,9)
  and answers 1 with no weapon.
- GMST defaults, read from FalloutNV.exe through the initializers the
  decompilation names (`src/generated/global_object_initializers.cpp`):
  sAddItemtoInventory "added", sRemoveItemfromInventory "removed", sPlural
  "(s)", sEquipItemOnPlayer "was equipped", sUnequipItemOnPlayer
  "was unequipped".

## After integration (2026-11-28)

Merged with dialogue, factions and messages; see
[the joint report](../fnv-gameplay-interaction/fnv-gameplay-interaction.md).

- The "added", "removed" and "was equipped" lines now go to the corner
  notification (`announce()` calls `MWScript::showFalloutNotification`).
- Inventories are reset in `FalloutScripts::clear()`, with the other
  runtimes, so loading a game resets them too. The `statemanagerimp.cpp`
  hook was dropped.
- `GetWeaponHealthPerc` (script function and condition 500) answers the
  equipped weapon's condition from `getEquippedWeaponHealth`, 100 for an
  actor holding no weapon and 0 for anything but an actor.
- A `MenuMode 1001` block can now give items: Doc Mitchell's chemistry set
  adds 5 Stimpaks (`screenshots/fnv-round2-menumode/`).
- Against the baseline from before round 2, the saloon settler is
  pixel-identical in the combined build and Sunny differs by no more than 8
  levels in any pixel.
