# FNV actor values and character progression

Roadmap area: **Gameplay systems** (0%). Spec: workspace
`docs/specs/2026-11-28-fnv-actor-values.md`; coordination:
`docs/plans/2026-11-28-parallel-targets.md`.

The claim: every FNV NPC, creature and the player now carries the game's 77
actor values, worked out from its records with the game's formulas and game
settings, and the script calls that read and change them run. Doc Mitchell's
own `GSDocMitchellScript` reads `Variable01` with `GetAV` and, eight seconds of
game time later, sets it with `SetAV`; Victor's, a bighorner's, Sunny Smiles's,
Doc's and the player's values are printed by the engine and match the
arithmetic below.

> **After integration (2026-11-28).** This branch was merged with quests and
> conditions; see [the integration report](../fnv-gameplay-foundations/fnv-gameplay-foundations.md).
> - The condition functions `GetActorValue`, `GetBaseActorValue`,
>   `GetPermanentActorValue`, `GetLevel` and `GetHealthPercentage` are answered
>   from here. `GetActorValue` on a disabled actor answers from its record.
> - Two script functions were added in this area's opcode range for a quest
>   script that runs from the first frame:
>   - `GetHealthPercentage`, through the new `getHealthFraction`, current over
>     base health;
>   - `GetWeaponHealthPerc`, which answers 100 for an actor holding no weapon,
>     as the original does; no FNV weapon is equipped in this engine yet.

## What was missing

- `ESM4::Npc` skipped the FO3/FNV `DATA` (base health, SPECIAL) and `DNAM`
  (skill values and offsets) and the 20-byte `AIDT`; `ESM4::Creature` skipped
  its 17-byte `DATA`, `AIDT` and `CNAM`; `ESM4::Class` skipped `DATA` (tag
  skills) and `ATTR` (attribute weights). Neither `CLAS` nor `GMST` was in the
  ESM store.
- No actor value table, no formulas, no per-actor values, no level or
  experience. `getav` (281 call sites), `setav` (404), `rewardxp` (903) and the
  rest compiled to logged no-ops.

## How it was implemented

**Loaders** (`components/esm4/actorstats.{hpp,cpp}`, small hunks in
`loadnpc`, `loadcrea`, `loadclas`). Every stat subrecord is decoded
field-by-field: a short one fills what it holds and leaves the rest at the
default (zero, or -1 for a tag skill or "teaches"), a long one is cut. The
census (`tools/fnv-actor-values-census.py sizes`) shows every one of the 3,816
`NPC_` and 1,578 `CREA` in FalloutNV.esm carries all of them, in exactly the
sizes the layouts describe.

**The actor value table** (`components/falloutav/actorvalue.{hpp,cpp}`): the
game's codes 0-76 (the numbers CTDA parameters use), the names scripts write,
the section and the game's flag word for each, which decides clamping,
enumerations, which values derive, which accumulate, which scripts may not
touch. Name lookup ignores case. `getAvifFormId` gives the FormId of the AVIF
record (1000 + 100 x section + index): 61 of the 64 AVIF records in the master
file are `AV<name>` of the same code; the other three are Fallout 3 names the
executable replaced (`AVSmallGuns` is Guns, `AVThrowing` Survival,
`AVDetectLifeRange` Turbo) -- the corpus test checks all 64.

**Formulas** (`components/falloutav/formulas.{hpp,cpp}`), pure functions over a
`Settings` struct. Each setting starts at the executable's own default and the
master file's GMST of the same name replaces it (36 of the formulas' 54
settings are in FalloutNV.esm; the log says so at load).

| value | formula (New Vegas's settings) |
| --- | --- |
| skill | base(2) + floor(attribute x 2) + ceil(luck x 0.5), + 15 if tagged |
| action points | agility x 3 + 65 |
| carry weight | strength x 10 + 150 |
| crit chance | 0 + luck x 1 |
| heal rate | endurance 6/7/8: 5, 9/10: 10, else 0 |
| melee damage | floor((strength + 0) x 0.5), 0 unless positive |
| unarmed damage | 0.05 x Unarmed + 0.5 |
| poison / rad resist | (endurance - 1) x 5 / (endurance - 1) x 2 |
| body part conditions | 100 |
| player health | (endurance + 0) x 20 + (level - 1) x 5, + record health |
| NPC health | (endurance - 1) x 5 + record health |
| auto-calc NPC health | (record endurance - 1) x 5 + (level - 1) x 5 (0 if record health is 0), + record health |
| creature health | record health (x level when PC-level-multiplied) |
| creature combat skills | combat skill (+ level x 2 when PC-level-multiplied) |
| PC-level level | player level x mult/1000, within calc min/max |
| XP for level L | 200, then each step 150 more: 200, 550, 1050, 1700, ... |
| level-up skill points | 10 + floor(Int / 2), +1 on even levels for odd Int |

Auto-calculated NPCs get their SPECIAL from their class's `ATTR` and their
skills recomputed at their level: (level - 1) x the first-level skill points,
shared among the three tag skills, with what a tag cannot take past 100 handed
to the tag skills after it. The game does this for every auto-calc NPC when it
loads the record. Over the 863 auto-calc NPCs with their own stats, level and
class, the computed SPECIAL equals the stored `DATA` for 816, and for those the
computed skills equal the stored `DNAM` for at least 790 (corpus test) --
Survival aside: the stored Survival disagrees with the executable's Endurance
derivation in most records (stale editor data; the game overwrites it at load,
and so do we).

**Per-actor values** (`components/falloutav/sheet.{hpp,cpp}`,
`profile.{hpp,cpp}`). A `Profile` is what the records say (record value per
code, kind, level fields, tag skills); a `Sheet` holds a base override per
code (SetAV) and three modifier layers:

- base = the record's value, or the derived value, or derived + record
  (health, fatigue), following the game's rules: derived values (carry
  weight, crit, resistances, conditions, ...) for everyone; health for every
  NPC; skills and action points only for the player (an NPC's skills are its
  `DNAM`, its action points its record's, i.e. none); creatures keep their
  record's health and fatigue;
- permanent = base + permanent modifier (ModAV, ForceAV, experience);
- current = base + permanent + temporary + damage (an enumeration: base only);
- read for use, an attribute is held at 1..10 and a skill at 0..100.

Script calls: **SetAV** sets the base (an enumeration within its range);
**ModAV** adds to the permanent modifier; **ForceAV** moves it so the current
value is the one given; **DamageAV** takes |v| into the damage modifier, which
never goes above zero (values that accumulate -- rads, hunger, thirst, sleep --
add v and never go below zero), and conditions stop at zero; **RestoreAV**
gives back damage and no more. Karma and XP refuse all of them, as in the game.

**Where the values live.** `ESM4NpcCustomData` and `ESM4CreatureCustomData`
gain a `FalloutAV::Sheet`, built with the rest of the custom data from the
template chain (stats from `Template_UseStats`, AI values from `_UseAIData`,
karma from `_UseBaseData`, class from `_UseTraits`). **The player** is the
engine's ESM3 player, not an FNV reference, so their sheet is kept by
`MWMechanics::FalloutActorValues` for the session: built from the game's own
player record, `NPC_` 00000007 of the first master (found by its FormId index,
whatever content-file index the load order gives it) and its class, with
kind *player* (everything derives). It is rebuilt on a new game or load
(`ScriptManager::clear`). The player's level lives on that sheet; NPCs and
creatures with the PC level multiplier read it through a pointer, so their
level follows the player's. `RewardXP` adds to the permanent XP layer and
levels the player for each threshold passed (up to `iMaxCharacterLevel`, 30).

**Script functions** (`apps/openmw/mwscript/falloutactorvalueextensions.cpp`,
opcodes 0x3000200-0x3000217): `GetActorValue`/`GetAV`, `GetBaseActorValue`/
`GetBaseAV`, `GetPermanentActorValue`/`GetPermAV`, `SetActorValue`/`SetAV`,
`ModActorValue`/`ModAV`, `ForceActorValue`/`ForceAV`, `DamageActorValue`/
`DamageAV`, `RestoreActorValue`/`RestoreAV`, `GetLevel`, `RewardXP`,
`RewardKarma`, `GetXPForNextLevel`, all with explicit-reference forms. The
actor value is a `c` argument, so it reaches the opcode as a lower-cased
string literal; an unknown name is logged once. A change that moves a value is
logged at Info (a script setting the same value every frame logs nothing).

**Console** (needs `--script-console`, opcodes 0x3000410-0x3000411):
`fnvav "<ref>"` prints every value with base, derived part, record value,
modifiers and current value; `fnvavcall "<ref>" "<setav|modav|forceav|damageav|restoreav|rewardxp>" "<av>" <value>`
makes one of the calls from the console.

## How it was tested

**Unit tests** (`apps/components_tests/falloutav/testactorvalues.cpp`, 27
tests; `esm4/testloadactorstats.cpp`, 7): the table, names and AVIF FormIds;
settings defaults and overrides; every formula against hand-worked values;
auto-calc reproducing Sunny Smiles's stored skills exactly and the overflow
rule on a constructed case; the sheet's base rules for player, NPC and
creature; damage/restore/mod/force on health; conditions stopping at zero;
rads accumulating; enumerations; unknown codes; a PC-level-multiplied creature
following the player's level. Loader tests: whole, short and empty `DATA`,
`DNAM`, `AIDT`, creature `DATA`, class `DATA`/`ATTR`, a truncated health
field.

**Corpus tests** (`falloutav/testactorvaluescorpus.cpp`, 5, with
`OPENFALLOUT_DATA_DIR`): every NPC/creature/class stat subrecord read; AVIF
names; the master file's settings; the auto-calc agreement above; Doc, Sunny,
the player and Victor's template from the real records.

Results: `components-tests` 1,830 run, 1,823 pass, the 7 known
`MiscToEulerAnglesZYXQuatTest` failures; `openmw-tests` 582 pass.

**In the engine, headless.**

1. `./play.sh --cell=GSDocMitchellHouse --script-console --headless
   --test-script=scenarios/tests/fnv-actor-values-goodsprings.txt`, log
   `screenshots/fnv-actor-values-goodsprings/game.log`:
   - The player (from `Player`, `FormId:0x2000007`): all SPECIAL 5; health 200
     = (5 + 0) x 20 + 100; every skill 15 (the record's `DNAM` -- Guns 25, Melee
     30 -- is ignored, as for the player in the game); AP 80; carry 200; crit
     5; melee damage 2; poison 20, rad 8; fatigue 390 = 90 + 5 x 20 + 200.
   - Doc Mitchell (not auto-calc, level 1): health 65 = (4 - 1) x 5 + 50; Energy
     Weapons 50 = 16 + offset 34; Medicine 33, Science 33 from `DNAM`; carry 190
     = 4 x 10 + 150; crit 4; AP 0; unarmed damage 1.1 = 0.05 x 12 + 0.5; karma 500.
   - Sunny Smiles (auto-calc, level 2, WastelandAdventurer): SPECIAL 6 5 4 4 4
     6 4 from the class; Guns, Melee Weapons, Sneak 35 = 2 + 2 x attribute 6 +
     2 + 4 points + 15 tag; health 90 = 70 + (4 - 1) x 5 + (2 - 1) x 5.
   - Doc's own script: `fnvavcall ... setav Variable01 1` at frame 60, then,
     8 s of game time later, the engine logs `Fallout script: SetAV Variable01
     3.000000 on FormId:0x2104c0f: 1.000000 -> 3.000000` -- that line comes
     from `GSDocMitchellScript`'s GameMode block (`if GetAV Variable01 == 1 ...
     timer 8 ... SetAv Variable01 3`), nothing else sets it.
   - Doc's health through the layers: damage 20 -> 45; restore 5 -> 50; mod 10
     -> 60 (permanent 75); force 30 -> 30 (permanent 45); restore 1000 -> 45
     (damage gone, the forced maximum stays). Left mobility damaged 150 -> 0,
     not -50. `setav Aggression 9` -> 3. `setav XP 500` on the player is
     refused.
   - `rewardxp 200` -> level 2 (health 205); `rewardxp 400` -> 600 XP, level 3
     (health 210 = 200 + 2 x 5), with "13 / 12 skill points and the perk are
     not handed out" logged.
2. `./play.sh --goodsprings-victor --script-console --headless
   --test-script=scenarios/tests/fnv-actor-values-victor.txt`, log
   `screenshots/fnv-actor-values-victor/game.log`:
   - Victor (stats from VSecuritronMk1TEMPLATE, level 7): health 120 (record);
     Guns, Energy Weapons, Explosives, Melee, Unarmed 80 (combat skill); other
     skills 0; carry 230 = 8 x 10 + 150; crit 5; heal rate 5 (endurance 6);
     poison 25, rad 10; unarmed damage 4.5 = 0.05 x 80 + 0.5. Damage 40 -> 80;
     `setav Guns 95` -> 95.
   - A bighorner (`GSBighorner01Ref`, level 1): health 60, combat skills 40,
     carry 230, heal rate 5.

![Victor at frame 130 of the run that printed his values](2026-11-28-fnv-actor-values-victor.png)

The shot is the scene the creature values were read in: Victor in front of his
shack. Actor values have no picture of their own; the claims rest on the log
lines quoted above.

## Measured performance

Building a sheet (profile from the records, auto-calc included) is timed with
`steady_clock` around each build and reported by `fnvav`: 13 NPC and creature
sheets in the Goodsprings exterior cost 4.3 us in all (0.33 us each); Doc's
house, 2 sheets, 1.08 us (Sunny's auto-calculated one 0.8 us). Values are
computed on read, so there is no per-frame cost unless a script reads them; a
read is a few array lookups and, for a derived value, one formula.
`Settings` and the player's sheet are built once per session (the 518 numeric
GMSTs scanned once).

## Facts taken from the reference (`/Volumes/Storage/Developer/fnv_decomp`)

- The codes, names, sections and flag words of the 77 actor values, and which
  derive and how: `ActorValue::RegisterActorValues` (`src/fallout_shared/actorvalue.cpp`), `include/ActorValue.h`.
- Clamping (0x10 skills 0..100, 0x8 attributes 0/1..10): `ActorValue::ClampValue`; enumerations clamped on set: `Actor::SetActorValue` (`fallout/ai/actor.cpp` 0x880700).
- AVIF FormId = 1000 + 100 x section + index: `ActorValueInfo::GetActorValueFormID`, `ActorValue::GetSection`, `ToArrayIndex`.
- The base value rules (override, creature record for 0x1000, derived for 0x800/0x80/player, + record for 0x40): `Actor::GetBaseActorFloatValue` (0x8803a0).
- Current = base + permanent + damage (+ temporary): `LowProcess::GetActorValue`, `PlayerCharacter::GetActorValue`; modifier clamp modes: `ClampSumByMode` and `ModifierList::AdjustModifier` (`fallout/ai/modifierlist.cpp`).
- DamageAV/RestoreAV/ForceAV/ModAV/SetAV semantics, the 0x4000 "cannot be modified" refusal and the 0x200 sign rule: `Cmd_DamageActorValue_Execute`, `Cmd_RestoreActorValue_Execute`, `Cmd_ForceActorValue_Execute`, `Cmd_ModActorValue_Execute`, `Cmd_SetActorValue_Execute` (`fallout_shared/tesscriptfunctions.cpp`); `Actor::RestoreActorValue` (0x88b740); damage stopping at zero: `Actor_CheckClampDamageModifier` (`actorvalue.cpp`).
- Disabled actors answer GetActorValue from the record: `Script_GetActorValueConditionFunction` (`tesconditionfunctions.cpp`).
- Skill derivation and tag bonus: `AIFormulas::CalculateSkillValue`, `AiFormulas_AVDeriveSkill` (`fallout_shared/aiformulas.cpp`); the skill -> attribute table and the skill-base settings: the tables `GetSkillAttributeAndBase` reads, read from the executable (`FalloutNV.exe` 0x119b1c4 / 0x119b1fc).
- Derived values: `AVDeriveActionPoints`, `AVDeriveCarryWeight`, `AVDeriveCriticalChance`, `AVDeriveHealingRate`, `AVDeriveFromPrimary` (melee damage), `AVDeriveResistance`, `AVDeriveUnarmedDamage`, `AVDeriveBodyPartCondition`, `CalculateDerivedHealth`, `CalculateDerivedFatigue` (`aiformulas.cpp`, `staging/blk_00640000_od.cpp`).
- Auto-calc health/fatigue: `TESNPC::GetFormHealthLeveled`, `GetFormFatigueLeveled` (`tesnpc.cpp`); auto-calc SPECIAL and skills: `TESNPC::InitValues` (0x603be0), run from `TESNPC::InitItem` for every auto-calc NPC.
- NPC record values (SPECIAL, health, fatigue, speed, karma, AI values; skills + offsets unless auto-calc): `TESActorBase::GetActorValue` (`bgsdestructibleobjectform.cpp` 0x5f0fb0), `TESNPC::GetActorValue` (`tesraceform.cpp`); creature combat skill and health with the level multiplier: `TESCreature::GetCombatSkill`, `TESCreature::GetFormHealth` (`tesmodellist.cpp`, `tescreature.cpp`).
- Level with the PC multiplier: `TESActorBaseData::GetLevel` (`fallout/ai/actor.cpp` 0x47ded0).
- XP thresholds: `GamePlayFormulas::GetRequiredExperiencePoints`; level-up skill points: `ComputeIntelligenceResult` / `GetLevelUpSkillPoints` (`gameplayformulas.cpp`); XP held in the permanent layer and the level cap: `CharacterProgression::ForceLevel`, `CheckCanLevelUp`, `AV_XP_HandleChange` (`falloutcharacterprogression.cpp`).
- Class `DATA`/`ATTR` layout: `TESClass::Load` (`tesclass.cpp`); NPC `DNAM` 28 bytes: `TESNPC::Load` (`tesnpc.cpp`).
- Setting names behind the anonymised `originalRuntimeFloatSetting*` and their executable defaults: the static initialisers in `FalloutNV.exe`, matched by address (`mov ecx, <setting>` after `push <name>`), cross-checked against `src/generated/*_initializers.cpp`.

## Deliberate divergences

- **SetAV on an NPC's skill.** As decompiled, `Actor::GetBaseActorFloatValue`
  returns the record's skill even when a base override exists, so `SetAV Sneak
  60` on an NPC would do nothing; scripts plainly expect it to work. Here the
  override is the base.
- **SetAV on the player's skill** stores the difference from the derived value,
  so the base comes out at the value asked for and still follows the
  attributes afterwards. The decompilation adds the stored value to the derived
  one (`derived + override`), which would make `player.setav guns 50` read 65;
  whether a player override in slot 292 does something else could not be
  read. Unverified against the game.
- `creatureCombatSkill` keeps the sum whole where the game adds in a byte and
  wraps past 255.

## Known remaining deltas and follow-ups

- **No level-up menu**: reaching a threshold levels the player at once; the
  skill points and perk are computed and logged but not handed out.
- **Damage resistance, damage threshold, inventory weight** derive to 0 (no
  armour or inventory weight model yet). Perks, magic effects (the temporary
  layer has no writer yet), difficulty scaling of health damage, essential
  actors, and death at zero health are not wired: `CreatureStats` still holds
  the placeholder 50/50 vitals, so DamageAV Health does not kill.
- **Save games**: nothing is saved; values start again from the records on load.
- **Auto-calc NPCs with the PC level multiplier** are computed at the player's
  level when their custom data is built, not again when the player levels
  (the game re-runs it on level-up for those, `UpdateAutoCalcNPCs`).
- `GetActorValue` returns the unclamped current value; `GetBaseAV` the floor of
  the base. Not checked against the game for buffed SPECIAL above 10.
- Fatigue of auto-calc NPCs follows `GetFormFatigueLeveled(true)` as
  decompiled, which counts the record's fatigue twice (Sunny 200); kept as read,
  unverified.
- Big Guns: no derivation (the game registers none); a player's Big Guns is
  the record's `DNAM` value.
- The levelled gecko references round Goodsprings (`VERGSGecko*REF`, `ACRE`)
  cannot be found by `FalloutScripts::findReference` when their cell is not
  loaded (it only looks up `REFR`/`ACHR`), so they were not printed.
- Not verified: values of creatures with a PC level multiplier in the engine
  (unit-tested only); `GetPermanentAV`/`GetBaseAV`/`GetLevel` from a game
  script in the engine (exercised in unit tests and through the same sheet
  calls, but no headless run reaches a script that uses them); `RewardXP`
  from a game script (the call is the same as the console's).
