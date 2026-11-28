#ifndef OPENMW_COMPONENTS_FALLOUTAV_FORMULAS_H
#define OPENMW_COMPONENTS_FALLOUTAV_FORMULAS_H

#include <array>
#include <functional>
#include <optional>
#include <string_view>

#include "actorvalue.hpp"

namespace FalloutAV
{
    /// The game settings the actor value formulas read. Each starts at the value
    /// the game's executable gives it, and the master file's GMST record of the
    /// same name, where there is one, replaces it (load()).
    struct Settings
    {
        float mSkillPrimaryBonusMult = 2.f; // fAVDSkillPrimaryBonusMult
        float mSkillLuckBonusMult = 0.5f; // fAVDSkillLuckBonusMult
        float mTagSkillBonus = 10.f; // fAVDTagSkillBonus
        /// fAVDSkill<Name>Base, in skill order (Big Guns has one but nothing reads it).
        std::array<float, sSkillCount> mSkillBase{ 3.f, 0.f, 0.f, 3.f, 3.f, 4.f, 12.f, 3.f, 4.f, 7.f, 4.f, 4.f, 0.f,
            15.f };

        float mActionPointsMult = 2.f; // fAVDActionPointsMult
        float mActionPointsBase = 65.f; // fAVDActionPointsBase
        float mCarryWeightMult = 25.f; // fAVDCarryWeightMult
        float mCarryWeightBase = 150.f; // fAVDCarryWeightsBase (sic)
        float mCritLuckBase = 0.f; // fAVDCritLuckBase
        float mCritLuckMult = 1.f; // fAVDCritLuckMult
        /// fAVDHealRateEndurance6Bonus .. 10Bonus
        std::array<float, 5> mHealRateBonus{ 1.f, 1.f, 1.f, 2.f, 2.f };
        float mMeleeDamageStrengthOffset = -6.f; // fAVDMeleeDamageStrengthOffset
        float mMeleeDamageStrengthMult = 1.f; // fAVDMeleeDamageStrengthMult
        float mUnarmedDamageMult = 0.15f; // fAVDUnarmedDamageMult
        float mUnarmedDamageBase = 2.f; // fAVDUnarmedDamageBase
        float mPoisonResistEnduranceOffset = -1.f; // fAVDPoisonResistEnduranceOffset
        float mPoisonResistEnduranceMult = 5.f; // fAVDPoisonResistEnduranceMult
        float mRadResistEnduranceOffset = -1.f; // fAVDRadResistEnduranceOffset
        float mRadResistEnduranceMult = 2.f; // fAVDRadResistEnduranceMult
        float mDefaultBodyPartCondition = 100.f; // fAVDDefaultBodyPartCondition

        float mHealthEnduranceOffset = -1.f; // fAVDHealthEnduranceOffset
        float mHealthEnduranceMult = 5.f; // fAVDHealthEnduranceMult
        float mHealthLevelMult = 20.f; // fAVDHealthLevelMult
        float mNpcHealthEnduranceOffset = -1.f; // fAVDNPCHealthEnduranceOffset
        float mNpcHealthEnduranceMult = 5.f; // fAVDNPCHealthEnduranceMult
        float mNpcHealthLevelMult = 20.f; // fAVDNPCHealthLevelMult
        float mFatigueBase = 90.f; // fAVDFatigueBase
        float mFatigueEnduranceMult = 20.f; // fAVDFatigueEnduranceMult
        float mFatigueLevelMult = 10.f; // fAVDFatigueLevelMult
        float mNpcFatigueBase = 90.f; // fAVDNPCFatigueBase
        float mNpcFatigueEnduranceMult = 20.f; // fAVDNPCFatigueEnduranceMult
        float mNpcFatigueLevelMult = 10.f; // fAVDNPCFatigueLevelMult

        float mCreatureCalcCombat = 2.f; // fCreatureCalcCombat

        int mSkillPointsTagSkillMult = 1; // iSkillPointsTagSkillMult

        int mXPBase = 200; // iXPBase
        int mXPBumpBase = 100; // iXPBumpBase
        int mMaxCharacterLevel = 20; // iMaxCharacterLevel

        /// The value of a GMST by its editor id, if the game files define it.
        using Lookup = std::function<std::optional<float>(std::string_view)>;

        /// Replaces every default the game files override. \return how many did.
        int load(const Lookup& lookup);
    };

    // The formulas below are the game's, with its settings as parameters. An
    // attribute argument is the value as read for use (clampValue).

    /// The primary attribute a skill derives from, or -1 for Big Guns.
    int getSkillAttribute(int skill);

    /// A skill from its base, primary attribute and luck:
    /// base + floor(attribute * primary mult) + ceil(luck * luck mult).
    float skillFromSpecial(float skillBase, float attribute, float luck, const Settings& settings);

    float actionPoints(float agility, const Settings& settings);
    float carryWeight(float strength, const Settings& settings);
    float critChance(float luck, const Settings& settings);
    /// Healing rate bonus for an endurance of 6 to 10, otherwise zero.
    float healRate(int endurance, const Settings& settings);
    /// floor((strength + offset) * mult), and zero when that is not positive.
    float meleeDamage(float strength, const Settings& settings);
    float unarmedDamage(float unarmedSkill, const Settings& settings);
    float poisonResist(float endurance, const Settings& settings);
    float radResist(float endurance, const Settings& settings);

    /// The derived part of the player's health: (endurance + offset) * mult,
    /// plus the level multiplier for each level after the first.
    float playerHealth(float endurance, int level, const Settings& settings);
    /// The derived part of an NPC's health that is not auto-calculated.
    float npcHealth(float endurance, const Settings& settings);
    /// The derived part of an auto-calculated NPC's health, from its record's
    /// endurance and level. Nothing when the record gives no base health.
    float autoCalcNpcHealth(int recordEndurance, int level, int recordHealth, const Settings& settings);

    float playerFatigue(float endurance, int level, const Settings& settings);
    float npcFatigue(float endurance, const Settings& settings);
    float autoCalcNpcFatigue(int recordEndurance, int level, int recordFatigue, const Settings& settings);

    /// A creature's health as its record gives it: multiplied by its level when
    /// the level is a multiple of the player's.
    float creatureHealth(int recordHealth, bool pcLevelMult, int level);
    /// A creature's combat skill, which stands in for its combat skills: raised
    /// by its level when the level is a multiple of the player's.
    float creatureCombatSkill(int recordCombatSkill, bool pcLevelMult, int level, const Settings& settings);

    /// An actor's level as its record states it: the level itself, or, with the
    /// PC level multiplier flag, the player's level times the record's
    /// thousandths, held within the calc min/max where those are set.
    int recordLevel(int levelField, bool pcLevelMult, int playerLevel, int calcMin, int calcMax);

    /// Experience needed to reach \a level: zero for level 1 and below, then
    /// iXPBase, rising each level by a step that itself rises by iXPBumpBase.
    int requiredExperience(int level, const Settings& settings);

    /// Skill points granted for reaching \a level with \a intelligence (at most
    /// 10): 10 + floor(intelligence / 2), and one more on even levels for odd
    /// intelligence.
    int levelUpSkillPoints(int intelligence, int level);

    /// An auto-calculated NPC's SPECIAL and skills, worked out from its class at
    /// its level the way the game does when it (re)initialises the record.
    struct AutoCalcStats
    {
        std::array<int, sAttributeCount> mSpecial{};
        std::array<int, sSkillCount> mSkills{};
    };

    /// \param attributeWeights the class's ATTR, which become the SPECIAL (at most 10)
    /// \param tagSkills the class's tag skills as actor value codes (-1 for none)
    /// \param skills the record's own skill values, kept where nothing is computed
    ///        (Big Guns)
    /// \param forPlayer the player's record shares its tag points among four skills
    AutoCalcStats autoCalcStats(const std::array<int, sAttributeCount>& attributeWeights,
        const std::array<int, 4>& tagSkills, const std::array<int, sSkillCount>& skills, int level, bool forPlayer,
        const Settings& settings);
}

#endif
