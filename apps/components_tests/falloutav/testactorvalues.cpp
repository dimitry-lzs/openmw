// The actor value table, the formulas and the modifier layers, against values
// worked out by hand from the game's rules (docs/openfallout/reports/
// fnv-actor-values). Settings are New Vegas's: the executable's defaults where
// FalloutNV.esm has no GMST, the master file's value where it has one.
#include <components/falloutav/actorvalue.hpp>
#include <components/falloutav/formulas.hpp>
#include <components/falloutav/sheet.hpp>

#include <gtest/gtest.h>

#include <map>
#include <string>

namespace
{
    using namespace FalloutAV;

    /// The GMSTs FalloutNV.esm defines that the formulas read (tools/fnv-actor-values-census.py gmst fAVD).
    Settings newVegasSettings()
    {
        const std::map<std::string, float, std::less<>> gmst = {
            { "fAVDSkillBarterBase", 2 },
            { "fAVDSkillBigGunsBase", 2 },
            { "fAVDSkillEnergyWeaponsBase", 2 },
            { "fAVDSkillExplosivesBase", 2 },
            { "fAVDSkillLockpickBase", 2 },
            { "fAVDSkillMedicineBase", 2 },
            { "fAVDSkillMeleeWeaponsBase", 2 },
            { "fAVDSkillRepairBase", 2 },
            { "fAVDSkillScienceBase", 2 },
            { "fAVDSkillSmallGunsBase", 2 },
            { "fAVDSkillSneakBase", 2 },
            { "fAVDSkillSpeechBase", 2 },
            { "fAVDSkillSurvivalBase", 2 },
            { "fAVDSkillUnarmedBase", 2 },
            { "fAVDTagSkillBonus", 15 },
            { "fAVDCarryWeightMult", 10 },
            { "fAVDCarryWeightsBase", 150 },
            { "fAVDActionPointsMult", 3 },
            { "fAVDActionPointsBase", 65 },
            { "fAVDCritLuckBase", 0 },
            { "fAVDHealRateEndurance6Bonus", 5 },
            { "fAVDHealRateEndurance7Bonus", 5 },
            { "fAVDHealRateEndurance8Bonus", 5 },
            { "fAVDHealRateEndurance9Bonus", 10 },
            { "fAVDHealRateEndurance10Bonus", 10 },
            { "fAVDMeleeDamageStrengthMult", 0.5f },
            { "fAVDMeleeDamageStrengthOffset", 0 },
            { "fAVDUnarmedDamageMult", 0.05f },
            { "fAVDUnarmedDamageBase", 0.5f },
            { "fAVDHealthEnduranceOffset", 0 },
            { "fAVDHealthEnduranceMult", 20 },
            { "fAVDHealthLevelMult", 5 },
            { "fAVDNPCHealthLevelMult", 5 },
            { "fAVDNPCHealthEnduranceMult", 5 },
            { "iXPBumpBase", 150 },
            { "iMaxCharacterLevel", 30 },
        };
        Settings settings;
        settings.load([&](std::string_view name) -> std::optional<float> {
            const auto it = gmst.find(name);
            if (it == gmst.end())
                return std::nullopt;
            return it->second;
        });
        return settings;
    }

    const Settings sSettings = newVegasSettings();

    TEST(FalloutAVTableTest, codesAreTheGamesActorValueNumbers)
    {
        EXPECT_EQ(Strength, 5);
        EXPECT_EQ(Health, 16);
        EXPECT_EQ(XP, 24);
        EXPECT_EQ(Barter, 32);
        EXPECT_EQ(Guns, 41);
        EXPECT_EQ(Unarmed, 45);
        EXPECT_EQ(Assistance, 57);
        EXPECT_EQ(DamageThreshold, 76);
        EXPECT_EQ(getInfo(sCount), nullptr);
        EXPECT_EQ(getInfo(-1), nullptr);
    }

    TEST(FalloutAVTableTest, findsNamesWithoutRegardToCase)
    {
        EXPECT_EQ(findByName("strength"), Strength);
        EXPECT_EQ(findByName("GUNS"), Guns);
        EXPECT_EQ(findByName("Variable01"), Code(62));
        EXPECT_EQ(findByName("variable10"), Code(71));
        EXPECT_EQ(findByName("LeftMobilityCondition"), LeftMobilityCondition);
        // the game's own spelling
        EXPECT_EQ(findByName("SleepDeprevation"), SleepDeprivation);
        EXPECT_EQ(findByName("SleepDeprivation"), std::nullopt);
        // Fallout 3's name for Guns is not a script name in New Vegas
        EXPECT_EQ(findByName("SmallGuns"), std::nullopt);
        EXPECT_EQ(findByName(""), std::nullopt);
        EXPECT_EQ(getName(Health), "Health");
        EXPECT_EQ(getName(99), "");
    }

    TEST(FalloutAVTableTest, clampsAttributesAndSkillsOnly)
    {
        EXPECT_EQ(clampValue(Strength, 12.f), 10.f);
        EXPECT_EQ(clampValue(Strength, 0.f), 1.f);
        EXPECT_EQ(clampValue(Luck, -3.f), 1.f);
        EXPECT_EQ(clampValue(Guns, 120.f), 100.f);
        EXPECT_EQ(clampValue(Guns, -5.f), 0.f);
        EXPECT_EQ(clampValue(Health, 500.f), 500.f);
        EXPECT_EQ(clampValue(Health, -5.f), -5.f);
        // Big Guns carries no skill flag in New Vegas
        EXPECT_EQ(clampValue(BigGuns, 120.f), 120.f);
    }

    TEST(FalloutAVTableTest, avifFormIdsFollowTheSections)
    {
        EXPECT_EQ(getAvifFormId(Strength), 1000u);
        EXPECT_EQ(getAvifFormId(Luck), 1006u);
        EXPECT_EQ(getAvifFormId(ActionPoints), 1100u);
        EXPECT_EQ(getAvifFormId(Health), 1104u);
        EXPECT_EQ(getAvifFormId(BrainCondition), 1119u);
        EXPECT_EQ(getAvifFormId(Guns), 0x4b9u);
        EXPECT_EQ(getAvifFormId(Aggression), 1300u);
        EXPECT_EQ(getAvifFormId(InventoryWeight), 1500u);
        EXPECT_EQ(getAvifFormId(Assistance), 1511u);
        EXPECT_EQ(getAvifFormId(DamageThreshold), 0x5fau);
    }

    TEST(FalloutAVSettingsTest, keepsTheExecutablesDefaultsWhereTheFilesAreSilent)
    {
        Settings settings;
        EXPECT_EQ(settings.load([](std::string_view) { return std::nullopt; }), 0);
        EXPECT_EQ(settings.mSkillPrimaryBonusMult, 2.f);
        EXPECT_EQ(settings.mXPBase, 200);
        EXPECT_EQ(settings.mXPBumpBase, 100);

        EXPECT_EQ(sSettings.mXPBumpBase, 150);
        EXPECT_EQ(sSettings.mXPBase, 200);
        EXPECT_EQ(sSettings.mCarryWeightMult, 10.f);
        EXPECT_EQ(sSettings.mSkillLuckBonusMult, 0.5f);
        EXPECT_EQ(sSettings.mNpcHealthEnduranceOffset, -1.f);
        EXPECT_EQ(sSettings.mMaxCharacterLevel, 30);
    }

    TEST(FalloutAVFormulaTest, skillsFromSpecial)
    {
        // 2 + floor(5 * 2) + ceil(5 * 0.5): a fresh character's 15
        EXPECT_EQ(skillFromSpecial(2, 5, 5, sSettings), 15.f);
        EXPECT_EQ(skillFromSpecial(2, 10, 10, sSettings), 27.f);
        EXPECT_EQ(skillFromSpecial(2, 1, 1, sSettings), 5.f);
        EXPECT_EQ(getSkillAttribute(Barter), Charisma);
        EXPECT_EQ(getSkillAttribute(EnergyWeapons), Perception);
        EXPECT_EQ(getSkillAttribute(MeleeWeapons), Strength);
        EXPECT_EQ(getSkillAttribute(Science), Intelligence);
        EXPECT_EQ(getSkillAttribute(Guns), Agility);
        EXPECT_EQ(getSkillAttribute(Survival), Endurance);
        EXPECT_EQ(getSkillAttribute(Unarmed), Endurance);
        EXPECT_EQ(getSkillAttribute(Health), -1);
    }

    TEST(FalloutAVFormulaTest, derivedStatistics)
    {
        EXPECT_EQ(actionPoints(5, sSettings), 80.f);
        EXPECT_EQ(actionPoints(10, sSettings), 95.f);
        EXPECT_EQ(carryWeight(5, sSettings), 200.f);
        EXPECT_EQ(critChance(7, sSettings), 7.f);
        EXPECT_EQ(healRate(5, sSettings), 0.f);
        EXPECT_EQ(healRate(6, sSettings), 5.f);
        EXPECT_EQ(healRate(9, sSettings), 10.f);
        EXPECT_EQ(healRate(11, sSettings), 0.f);
        EXPECT_EQ(meleeDamage(5, sSettings), 2.f); // floor(2.5)
        EXPECT_EQ(meleeDamage(1, sSettings), 0.f);
        EXPECT_FLOAT_EQ(unarmedDamage(15, sSettings), 1.25f);
        EXPECT_EQ(poisonResist(5, sSettings), 20.f);
        EXPECT_EQ(radResist(5, sSettings), 8.f);
        EXPECT_EQ(radResist(1, sSettings), 0.f);

        // the executable's own, which New Vegas overrides
        const Settings defaults;
        EXPECT_EQ(meleeDamage(5, defaults), 0.f); // floor((5 - 6) * 1) is not positive
        EXPECT_EQ(meleeDamage(8, defaults), 2.f);
    }

    TEST(FalloutAVFormulaTest, health)
    {
        EXPECT_EQ(playerHealth(5, 1, sSettings), 100.f);
        EXPECT_EQ(playerHealth(5, 3, sSettings), 110.f);
        EXPECT_EQ(playerHealth(10, 30, sSettings), 345.f);
        EXPECT_EQ(npcHealth(4, sSettings), 15.f);
        EXPECT_EQ(npcHealth(1, sSettings), 0.f);
        // (4 - 1) * 5 + (2 - 1) * 5
        EXPECT_EQ(autoCalcNpcHealth(4, 2, 70, sSettings), 20.f);
        EXPECT_EQ(autoCalcNpcHealth(4, 0, 70, sSettings), 15.f);
        EXPECT_EQ(autoCalcNpcHealth(4, 2, 0, sSettings), 0.f);
        EXPECT_EQ(autoCalcNpcHealth(0, 1, 10, sSettings), 0.f); // -5 is held at zero
    }

    TEST(FalloutAVFormulaTest, fatigue)
    {
        EXPECT_EQ(playerFatigue(5, 1, sSettings), 190.f);
        EXPECT_EQ(playerFatigue(5, 2, sSettings), 200.f);
        EXPECT_EQ(npcFatigue(4, sSettings), 170.f);
        EXPECT_EQ(autoCalcNpcFatigue(4, 2, 50, sSettings), 150.f); // 50 + 80 + 20
        EXPECT_EQ(autoCalcNpcFatigue(4, 2, 0, sSettings), 0.f);
    }

    TEST(FalloutAVFormulaTest, creatures)
    {
        EXPECT_EQ(creatureHealth(120, false, 7), 120.f);
        EXPECT_EQ(creatureHealth(10, true, 3), 30.f);
        EXPECT_EQ(creatureHealth(10, true, 0), 10.f);
        EXPECT_EQ(creatureCombatSkill(80, false, 7, sSettings), 80.f);
        EXPECT_EQ(creatureCombatSkill(80, true, 3, sSettings), 86.f);
    }

    TEST(FalloutAVFormulaTest, levels)
    {
        EXPECT_EQ(recordLevel(7, false, 20, 0, 0), 7);
        EXPECT_EQ(recordLevel(1500, true, 4, 0, 0), 6);
        EXPECT_EQ(recordLevel(500, true, 3, 2, 0), 2);
        EXPECT_EQ(recordLevel(2000, true, 10, 0, 15), 15);
        EXPECT_EQ(recordLevel(1000, true, 10, 12, 15), 12);
        EXPECT_EQ(recordLevel(1000, true, 0, 0, 0), 0);
    }

    TEST(FalloutAVFormulaTest, experienceThresholds)
    {
        EXPECT_EQ(requiredExperience(0, sSettings), 0);
        EXPECT_EQ(requiredExperience(1, sSettings), 0);
        EXPECT_EQ(requiredExperience(2, sSettings), 200);
        EXPECT_EQ(requiredExperience(3, sSettings), 550);
        EXPECT_EQ(requiredExperience(4, sSettings), 1050);
        EXPECT_EQ(requiredExperience(5, sSettings), 1700);
        // the step rises by iXPBumpBase each level: 200, 350, 500, ... 4400 into level 30
        int total = 0;
        for (int level = 2; level <= 30; ++level)
            total += 200 + 150 * (level - 2);
        EXPECT_EQ(requiredExperience(30, sSettings), total);
        EXPECT_EQ(requiredExperience(3, Settings()), 500); // the executable's bump of 100
    }

    TEST(FalloutAVFormulaTest, levelUpSkillPoints)
    {
        EXPECT_EQ(levelUpSkillPoints(5, 3), 12);
        EXPECT_EQ(levelUpSkillPoints(5, 2), 13); // odd intelligence, even level
        EXPECT_EQ(levelUpSkillPoints(4, 2), 12);
        EXPECT_EQ(levelUpSkillPoints(10, 4), 15);
        EXPECT_EQ(levelUpSkillPoints(14, 4), 15); // no more than 10 counts
        EXPECT_EQ(levelUpSkillPoints(1, 2), 11);
    }

    TEST(FalloutAVFormulaTest, autoCalcReproducesSunnySmiles)
    {
        // GSSunnySmiles: WastelandAdventurer (ATTR 6 5 4 4 4 6 4, tags Melee Weapons,
        // Guns, Sneak), level 2. Her DNAM as the editor stored it.
        const AutoCalcStats stats = autoCalcStats({ 6, 5, 4, 4, 4, 6, 4 }, { MeleeWeapons, Guns, Sneak, -1 },
            { 12, 12, 14, 14, 14, 12, 35, 12, 12, 35, 35, 12, 12, 12 }, 2, false, sSettings);
        EXPECT_EQ(stats.mSpecial, (std::array<int, 7>{ 6, 5, 4, 4, 4, 6, 4 }));
        EXPECT_EQ(stats.mSkills, (std::array<int, 14>{ 12, 12, 14, 14, 14, 12, 35, 12, 12, 35, 35, 12, 12, 12 }));
    }

    TEST(FalloutAVFormulaTest, autoCalcPassesWhatATagSkillCannotTakeToTheNext)
    {
        // Agility and Intelligence 10, the rest 1; level 14: 13 levels of 15 points,
        // 65 to each of the three tags. Guns and Sneak start at 2 + 20 + 1 = 23,
        // Unarmed at 2 + 2 + 1 = 5.
        const AutoCalcStats stats
            = autoCalcStats({ 1, 1, 1, 1, 10, 10, 1 }, { Guns, Sneak, Unarmed, -1 }, {}, 14, false, sSettings);
        // Guns: 23 + 65 + 15 = 103: 3 over, shared between the two tags left
        EXPECT_EQ(stats.mSkills[Guns - sFirstSkill], 100);
        // Sneak: 23 + 65 + 1.5 + 15 = 104.5: 4.5 over, all to the last
        EXPECT_EQ(stats.mSkills[Sneak - sFirstSkill], 100);
        // Unarmed: 5 + 65 + 4.5 + 15 = 89.5
        EXPECT_EQ(stats.mSkills[Unarmed - sFirstSkill], 89);
        EXPECT_EQ(stats.mSkills[Barter - sFirstSkill], 5);
        // nothing computes Big Guns: the record's value stays
        EXPECT_EQ(stats.mSkills[BigGuns - sFirstSkill], 0);
        // the weights are SPECIAL, at most 10
        EXPECT_EQ(autoCalcStats({ 12, 1, 1, 1, 1, 1, 1 }, { -1, -1, -1, -1 }, {}, 1, false, sSettings).mSpecial[0], 10);
    }

    Profile playerProfile()
    {
        // NPC_ 0x00000007: all SPECIAL 5, base health 100, level 1, fatigue 200
        Profile profile;
        profile.mKind = ActorKind::Player;
        for (int i = 0; i < sAttributeCount; ++i)
            profile.mRecord[sFirstAttribute + i] = 5;
        profile.mRecord[Health] = 100;
        profile.mRecord[Fatigue] = 200;
        profile.mRecord[Guns] = 25; // what DNAM says, which the player ignores
        profile.mLevelField = 1;
        return profile;
    }

    Profile docMitchellProfile()
    {
        // DocMitchell 0x00104c0c: SPECIAL 4 6 4 6 7 5 4, base health 50, level 1,
        // DNAM values with Energy Weapons offset 34, not auto-calculated
        Profile profile;
        profile.mKind = ActorKind::Npc;
        const int special[] = { 4, 6, 4, 6, 7, 5, 4 };
        for (int i = 0; i < sAttributeCount; ++i)
            profile.mRecord[sFirstAttribute + i] = static_cast<float>(special[i]);
        const int skills[] = { 31, 12, 16 + 34, 16, 16, 33, 12, 18, 33, 14, 14, 16, 18, 12 };
        for (int i = 0; i < sSkillCount; ++i)
            profile.mRecord[sFirstSkill + i] = static_cast<float>(skills[i]);
        profile.mRecord[Health] = 50;
        profile.mRecord[Fatigue] = 50;
        profile.mRecord[Aggression] = 0;
        profile.mRecord[Confidence] = 2;
        profile.mLevelField = 1;
        return profile;
    }

    TEST(FalloutAVSheetTest, playerDerivesEverythingFromSpecial)
    {
        Sheet sheet(playerProfile(), sSettings);
        // 100 (base health) + (5 + 0) * 20
        EXPECT_EQ(sheet.getBase(Health), 200.f);
        EXPECT_EQ(sheet.getBase(Guns), 15.f);
        EXPECT_EQ(sheet.getBase(ActionPoints), 80.f);
        EXPECT_EQ(sheet.getBase(CarryWeight), 200.f);
        EXPECT_EQ(sheet.getBase(CritChance), 5.f);
        EXPECT_EQ(sheet.getBase(MeleeDamage), 2.f);
        EXPECT_EQ(sheet.getBase(PoisonResist), 20.f);
        EXPECT_EQ(sheet.getBase(PerceptionCondition), 100.f);
        // 0.05 * 15 + 0.5
        EXPECT_FLOAT_EQ(sheet.getBase(UnarmedDamage), 1.25f);
        // 200 + 90 + 5 * 20
        EXPECT_EQ(sheet.getBase(Fatigue), 390.f);
        // Big Guns derives nothing: the record's value
        EXPECT_EQ(sheet.getBase(BigGuns), 0.f);

        sheet.setLevel(3);
        EXPECT_EQ(sheet.getLevel(), 3);
        EXPECT_EQ(sheet.getBase(Health), 210.f);
    }

    TEST(FalloutAVSheetTest, attributesFeedTheDerivedValues)
    {
        Sheet sheet(playerProfile(), sSettings);
        sheet.setBase(Agility, 7);
        // 2 + 14 + 3
        EXPECT_EQ(sheet.getBase(Guns), 19.f);
        EXPECT_EQ(sheet.getBase(ActionPoints), 86.f);
        // A temporary strength bonus moves the derived values that read the
        // current strength, but health reads the permanent endurance.
        sheet.modifyTemporary(Strength, 2);
        EXPECT_EQ(sheet.getBase(CarryWeight), 220.f);
        sheet.modifyTemporary(Endurance, 3);
        EXPECT_EQ(sheet.getBase(Health), 200.f);
        sheet.modify(Endurance, 1);
        EXPECT_EQ(sheet.getBase(Health), 220.f);
        // Past 10 an attribute counts as 10
        sheet.setBase(Strength, 14);
        EXPECT_EQ(sheet.getCurrent(Strength), 16.f);
        EXPECT_EQ(sheet.getClamped(Strength), 10.f);
        EXPECT_EQ(sheet.getBase(CarryWeight), 250.f);
    }

    TEST(FalloutAVSheetTest, tagSkills)
    {
        Profile profile = playerProfile();
        profile.mTagSkills[Guns - sFirstSkill] = true;
        Sheet sheet(profile, sSettings);
        EXPECT_EQ(sheet.getBase(Guns), 30.f);
        EXPECT_EQ(sheet.getBase(Sneak), 15.f);
    }

    TEST(FalloutAVSheetTest, setOnAPlayerSkillKeepsFollowingTheAttribute)
    {
        Sheet sheet(playerProfile(), sSettings);
        sheet.setBase(Guns, 50);
        EXPECT_EQ(sheet.getBase(Guns), 50.f);
        EXPECT_EQ(sheet.getBaseOverride(Guns), 35.f);
        sheet.setBase(Agility, 7);
        EXPECT_EQ(sheet.getBase(Guns), 54.f);
    }

    TEST(FalloutAVSheetTest, npcReadsItsRecord)
    {
        Sheet sheet(docMitchellProfile(), sSettings);
        // (4 - 1) * 5 + 50
        EXPECT_EQ(sheet.getBase(Health), 65.f);
        EXPECT_EQ(sheet.getBase(Medicine), 33.f);
        EXPECT_EQ(sheet.getBase(EnergyWeapons), 50.f);
        EXPECT_EQ(sheet.getBase(CarryWeight), 190.f);
        EXPECT_EQ(sheet.getBase(CritChance), 4.f);
        EXPECT_EQ(sheet.getBase(MeleeDamage), 2.f);
        // action points are the player's: an NPC has what its record has, none
        EXPECT_EQ(sheet.getBase(ActionPoints), 0.f);
        // 90 + 4 * 20 + 50
        EXPECT_EQ(sheet.getBase(Fatigue), 220.f);
        EXPECT_EQ(sheet.getBase(Confidence), 2.f);

        sheet.setBase(Sneak, 60);
        EXPECT_EQ(sheet.getBase(Sneak), 60.f);
    }

    TEST(FalloutAVSheetTest, damageRestoreModifyAndForce)
    {
        Sheet sheet(docMitchellProfile(), sSettings);
        ASSERT_TRUE(sheet.damage(Health, 20));
        EXPECT_EQ(sheet.getCurrent(Health), 45.f);
        EXPECT_EQ(sheet.getPermanent(Health), 65.f);
        EXPECT_EQ(sheet.getModifier(Layer::Damage, Health), -20.f);
        // the sign of the amount does not matter
        sheet.damage(Health, -20);
        EXPECT_EQ(sheet.getCurrent(Health), 25.f);
        // health may go below zero
        sheet.damage(Health, 100);
        EXPECT_EQ(sheet.getCurrent(Health), -75.f);
        // restoring gives back damage and no more
        sheet.restore(Health, 30);
        EXPECT_EQ(sheet.getCurrent(Health), -45.f);
        sheet.restore(Health, 1000);
        EXPECT_EQ(sheet.getCurrent(Health), 65.f);
        EXPECT_EQ(sheet.getModifier(Layer::Damage, Health), 0.f);
        sheet.restore(Health, 10);
        EXPECT_EQ(sheet.getCurrent(Health), 65.f);

        ASSERT_TRUE(sheet.modify(Health, 10));
        EXPECT_EQ(sheet.getPermanent(Health), 75.f);
        EXPECT_EQ(sheet.getCurrent(Health), 75.f);
        EXPECT_EQ(sheet.getBase(Health), 65.f);

        sheet.damage(Health, 15);
        ASSERT_TRUE(sheet.force(Health, 30));
        EXPECT_EQ(sheet.getCurrent(Health), 30.f);
        // ForceAV moves the permanent modifier, so the maximum moves with it
        EXPECT_EQ(sheet.getPermanent(Health), 45.f);
        EXPECT_EQ(sheet.getModifier(Layer::Permanent, Health), -20.f);
    }

    TEST(FalloutAVSheetTest, bodyPartConditionsStopAtZero)
    {
        Sheet sheet(docMitchellProfile(), sSettings);
        EXPECT_EQ(sheet.getCurrent(LeftMobilityCondition), 100.f);
        sheet.damage(LeftMobilityCondition, 150);
        EXPECT_EQ(sheet.getCurrent(LeftMobilityCondition), 0.f);
        sheet.restore(LeftMobilityCondition, 40);
        EXPECT_EQ(sheet.getCurrent(LeftMobilityCondition), 40.f);
    }

    TEST(FalloutAVSheetTest, radiationAccumulates)
    {
        Sheet sheet(docMitchellProfile(), sSettings);
        sheet.damage(RadiationRads, 50);
        EXPECT_EQ(sheet.getCurrent(RadiationRads), 50.f);
        sheet.restore(RadiationRads, 20);
        EXPECT_EQ(sheet.getCurrent(RadiationRads), 30.f);
        sheet.restore(RadiationRads, 100);
        EXPECT_EQ(sheet.getCurrent(RadiationRads), 0.f);
        // a negative "damage" of an accumulating value takes away, and stops at zero
        sheet.damage(RadiationRads, 10);
        sheet.damage(RadiationRads, -25);
        EXPECT_EQ(sheet.getCurrent(RadiationRads), 0.f);
    }

    TEST(FalloutAVSheetTest, enumerationsAreSetOnlyAndWithinTheirRange)
    {
        Sheet sheet(docMitchellProfile(), sSettings);
        sheet.setBase(Aggression, 7);
        EXPECT_EQ(sheet.getCurrent(Aggression), 3.f);
        sheet.setBase(Confidence, -2);
        EXPECT_EQ(sheet.getCurrent(Confidence), 0.f);
        sheet.setBase(Assistance, 2);
        EXPECT_EQ(sheet.getCurrent(Assistance), 2.f);
        EXPECT_FALSE(sheet.modify(Aggression, 1));
        EXPECT_FALSE(sheet.force(Aggression, 1));
        EXPECT_FALSE(sheet.damage(Mood, 1));
        EXPECT_EQ(sheet.getCurrent(Aggression), 3.f);
        // Energy is not an enumeration
        sheet.setBase(Energy, 70);
        EXPECT_EQ(sheet.getCurrent(Energy), 70.f);
    }

    TEST(FalloutAVSheetTest, unknownCodesAreHarmless)
    {
        Sheet sheet(docMitchellProfile(), sSettings);
        EXPECT_EQ(sheet.getCurrent(-1), 0.f);
        EXPECT_EQ(sheet.getBase(sCount), 0.f);
        EXPECT_FALSE(sheet.modify(200, 1));
        sheet.setBase(200, 1);
        EXPECT_FALSE(sheet.getBaseOverride(200).has_value());
    }

    TEST(FalloutAVSheetTest, creaturesKeepTheirRecordsHealthAndCombatSkill)
    {
        // VSecuritronMk1TEMPLATE (Victor's stats): SPECIAL 8 6 6 3 8 5 5, health 120,
        // combat skill 80, level 7
        Profile profile;
        profile.mKind = ActorKind::Creature;
        const int special[] = { 8, 6, 6, 3, 8, 5, 5 };
        for (int i = 0; i < sAttributeCount; ++i)
            profile.mRecord[sFirstAttribute + i] = static_cast<float>(special[i]);
        profile.mRecord[Health] = 120;
        profile.mCreatureHealth = 120;
        profile.mCreatureCombatSkill = 80;
        profile.mLevelField = 7;
        Sheet sheet(profile, sSettings);
        EXPECT_EQ(sheet.getBase(Health), 120.f);
        EXPECT_EQ(sheet.getBase(Guns), 80.f);
        EXPECT_EQ(sheet.getBase(MeleeWeapons), 80.f);
        EXPECT_EQ(sheet.getBase(Barter), 0.f);
        EXPECT_EQ(sheet.getBase(CarryWeight), 230.f);
        EXPECT_EQ(sheet.getBase(CritChance), 5.f);
        EXPECT_EQ(sheet.getLevel(), 7);
    }

    TEST(FalloutAVSheetTest, levelsThatFollowThePlayer)
    {
        Profile profile;
        profile.mKind = ActorKind::Creature;
        profile.mCreatureHealth = 10;
        profile.mLevelField = 1500;
        profile.mPcLevelMult = true;
        Sheet sheet(profile, sSettings);
        int playerLevel = 4;
        sheet.setPlayerLevelSource(&playerLevel);
        EXPECT_EQ(sheet.getLevel(), 6);
        EXPECT_EQ(sheet.getBase(Health), 60.f);
        playerLevel = 10;
        EXPECT_EQ(sheet.getLevel(), 15);
        EXPECT_EQ(sheet.getBase(Health), 150.f);
    }
}
