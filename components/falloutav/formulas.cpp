#include "formulas.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace FalloutAV
{
    namespace
    {
        // The attribute each skill derives from, in skill order.
        constexpr std::array<int, sSkillCount> sSkillAttribute{ Charisma, Endurance, Perception, Perception, Perception,
            Intelligence, Strength, Intelligence, Intelligence, Agility, Agility, Charisma, Endurance, Endurance };

        // fAVDSkill<Name>Base: the settings keep Fallout 3's names ("SmallGuns").
        constexpr std::array<std::string_view, sSkillCount> sSkillBaseSetting{ "fAVDSkillBarterBase",
            "fAVDSkillBigGunsBase", "fAVDSkillEnergyWeaponsBase", "fAVDSkillExplosivesBase", "fAVDSkillLockpickBase",
            "fAVDSkillMedicineBase", "fAVDSkillMeleeWeaponsBase", "fAVDSkillRepairBase", "fAVDSkillScienceBase",
            "fAVDSkillSmallGunsBase", "fAVDSkillSneakBase", "fAVDSkillSpeechBase", "fAVDSkillSurvivalBase",
            "fAVDSkillUnarmedBase" };
    }

    int Settings::load(const Lookup& lookup)
    {
        int found = 0;
        auto read = [&](std::string_view name, float& out) {
            if (const std::optional<float> value = lookup(name))
            {
                out = *value;
                ++found;
            }
        };
        auto readInt = [&](std::string_view name, int& out) {
            if (const std::optional<float> value = lookup(name))
            {
                out = static_cast<int>(*value);
                ++found;
            }
        };

        read("fAVDSkillPrimaryBonusMult", mSkillPrimaryBonusMult);
        read("fAVDSkillLuckBonusMult", mSkillLuckBonusMult);
        read("fAVDTagSkillBonus", mTagSkillBonus);
        for (int i = 0; i < sSkillCount; ++i)
            read(sSkillBaseSetting[i], mSkillBase[i]);

        read("fAVDActionPointsMult", mActionPointsMult);
        read("fAVDActionPointsBase", mActionPointsBase);
        read("fAVDCarryWeightMult", mCarryWeightMult);
        read("fAVDCarryWeightsBase", mCarryWeightBase);
        read("fAVDCritLuckBase", mCritLuckBase);
        read("fAVDCritLuckMult", mCritLuckMult);
        read("fAVDHealRateEndurance6Bonus", mHealRateBonus[0]);
        read("fAVDHealRateEndurance7Bonus", mHealRateBonus[1]);
        read("fAVDHealRateEndurance8Bonus", mHealRateBonus[2]);
        read("fAVDHealRateEndurance9Bonus", mHealRateBonus[3]);
        read("fAVDHealRateEndurance10Bonus", mHealRateBonus[4]);
        read("fAVDMeleeDamageStrengthOffset", mMeleeDamageStrengthOffset);
        read("fAVDMeleeDamageStrengthMult", mMeleeDamageStrengthMult);
        read("fAVDUnarmedDamageMult", mUnarmedDamageMult);
        read("fAVDUnarmedDamageBase", mUnarmedDamageBase);
        read("fAVDPoisonResistEnduranceOffset", mPoisonResistEnduranceOffset);
        read("fAVDPoisonResistEnduranceMult", mPoisonResistEnduranceMult);
        read("fAVDRadResistEnduranceOffset", mRadResistEnduranceOffset);
        read("fAVDRadResistEnduranceMult", mRadResistEnduranceMult);
        read("fAVDDefaultBodyPartCondition", mDefaultBodyPartCondition);

        read("fAVDHealthEnduranceOffset", mHealthEnduranceOffset);
        read("fAVDHealthEnduranceMult", mHealthEnduranceMult);
        read("fAVDHealthLevelMult", mHealthLevelMult);
        read("fAVDNPCHealthEnduranceOffset", mNpcHealthEnduranceOffset);
        read("fAVDNPCHealthEnduranceMult", mNpcHealthEnduranceMult);
        read("fAVDNPCHealthLevelMult", mNpcHealthLevelMult);
        read("fAVDFatigueBase", mFatigueBase);
        read("fAVDFatigueEnduranceMult", mFatigueEnduranceMult);
        read("fAVDFatigueLevelMult", mFatigueLevelMult);
        read("fAVDNPCFatigueBase", mNpcFatigueBase);
        read("fAVDNPCFatigueEnduranceMult", mNpcFatigueEnduranceMult);
        read("fAVDNPCFatigueLevelMult", mNpcFatigueLevelMult);

        read("fCreatureCalcCombat", mCreatureCalcCombat);

        readInt("iSkillPointsTagSkillMult", mSkillPointsTagSkillMult);
        readInt("iXPBase", mXPBase);
        readInt("iXPBumpBase", mXPBumpBase);
        readInt("iMaxCharacterLevel", mMaxCharacterLevel);
        return found;
    }

    int getSkillAttribute(int skill)
    {
        if (!isSkill(skill))
            return -1;
        return sSkillAttribute[skill - sFirstSkill];
    }

    float skillFromSpecial(float skillBase, float attribute, float luck, const Settings& settings)
    {
        return skillBase + std::floor(attribute * settings.mSkillPrimaryBonusMult)
            + std::ceil(luck * settings.mSkillLuckBonusMult);
    }

    float actionPoints(float agility, const Settings& settings)
    {
        return agility * settings.mActionPointsMult + settings.mActionPointsBase;
    }

    float carryWeight(float strength, const Settings& settings)
    {
        return strength * settings.mCarryWeightMult + settings.mCarryWeightBase;
    }

    float critChance(float luck, const Settings& settings)
    {
        return settings.mCritLuckBase + luck * settings.mCritLuckMult;
    }

    float healRate(int endurance, const Settings& settings)
    {
        if (endurance < 6 || endurance > 10)
            return 0.f;
        return settings.mHealRateBonus[endurance - 6];
    }

    float meleeDamage(float strength, const Settings& settings)
    {
        const float value
            = std::floor((strength + settings.mMeleeDamageStrengthOffset) * settings.mMeleeDamageStrengthMult);
        return value > 0.f ? value : 0.f;
    }

    float unarmedDamage(float unarmedSkill, const Settings& settings)
    {
        return settings.mUnarmedDamageMult * unarmedSkill + settings.mUnarmedDamageBase;
    }

    float poisonResist(float endurance, const Settings& settings)
    {
        return (endurance + settings.mPoisonResistEnduranceOffset) * settings.mPoisonResistEnduranceMult;
    }

    float radResist(float endurance, const Settings& settings)
    {
        return (endurance + settings.mRadResistEnduranceOffset) * settings.mRadResistEnduranceMult;
    }

    float playerHealth(float endurance, int level, const Settings& settings)
    {
        float value = (endurance + settings.mHealthEnduranceOffset) * settings.mHealthEnduranceMult;
        if (level > 0)
            value += static_cast<float>(level - 1) * settings.mHealthLevelMult;
        return value;
    }

    float npcHealth(float endurance, const Settings& settings)
    {
        return (endurance + settings.mNpcHealthEnduranceOffset) * settings.mNpcHealthEnduranceMult;
    }

    float autoCalcNpcHealth(int recordEndurance, int level, int recordHealth, const Settings& settings)
    {
        if (recordHealth == 0)
            return 0.f;
        const int effectiveLevel = std::max(level, 1);
        const int value = static_cast<int>((static_cast<float>(recordEndurance) + settings.mNpcHealthEnduranceOffset)
                * settings.mNpcHealthEnduranceMult
            + static_cast<float>(effectiveLevel - 1) * settings.mNpcHealthLevelMult);
        return static_cast<float>(std::max(value, 0));
    }

    float playerFatigue(float endurance, int level, const Settings& settings)
    {
        float value = settings.mFatigueBase + endurance * settings.mFatigueEnduranceMult;
        if (level > 0)
            value += static_cast<float>(level - 1) * settings.mFatigueLevelMult;
        return value;
    }

    float npcFatigue(float endurance, const Settings& settings)
    {
        return settings.mNpcFatigueBase + endurance * settings.mNpcFatigueEnduranceMult;
    }

    float autoCalcNpcFatigue(int recordEndurance, int level, int recordFatigue, const Settings& settings)
    {
        if (recordFatigue == 0)
            return 0.f;
        const int effectiveLevel = std::max(level, 1);
        const int value = static_cast<int>(static_cast<float>(recordFatigue)
            + static_cast<float>(recordEndurance) * settings.mNpcFatigueEnduranceMult
            + static_cast<float>(effectiveLevel) * settings.mNpcFatigueLevelMult);
        return static_cast<float>(std::max(value, 0));
    }

    float creatureHealth(int recordHealth, bool pcLevelMult, int level)
    {
        if (!pcLevelMult)
            return static_cast<float>(recordHealth);
        return static_cast<float>(std::max(level, 1) * recordHealth);
    }

    float creatureCombatSkill(int recordCombatSkill, bool pcLevelMult, int level, const Settings& settings)
    {
        if (!pcLevelMult)
            return static_cast<float>(recordCombatSkill);
        // The game adds in a byte, so a skill past 255 wraps; it is kept whole here.
        return static_cast<float>(recordCombatSkill
            + static_cast<int>(static_cast<float>(std::max(level, 1)) * settings.mCreatureCalcCombat));
    }

    int recordLevel(int levelField, bool pcLevelMult, int playerLevel, int calcMin, int calcMax)
    {
        if (!pcLevelMult)
            return levelField;
        int level = static_cast<int>(static_cast<double>(playerLevel) * (static_cast<double>(levelField) / 1000.0));
        if (calcMin > 0 && level < calcMin)
            level = calcMin;
        else if (calcMax > 0 && level > calcMax)
            level = calcMax;
        return level;
    }

    int requiredExperience(int level, const Settings& settings)
    {
        if (level <= 1)
            return 0;
        int total = settings.mXPBase;
        int step = settings.mXPBase;
        for (int i = 1; i < level - 1; ++i)
        {
            step += settings.mXPBumpBase;
            total += step;
        }
        return total;
    }

    int levelUpSkillPoints(int intelligence, int level)
    {
        intelligence = std::min(intelligence, 10);
        int points = static_cast<int>(std::floor(static_cast<double>(intelligence) * 0.5 + 10.0));
        if (level % 2 == 0 && intelligence % 2 == 1)
            ++points;
        return points;
    }

    AutoCalcStats autoCalcStats(const std::array<int, sAttributeCount>& attributeWeights,
        const std::array<int, 4>& tagSkills, const std::array<int, sSkillCount>& skills, int level, bool forPlayer,
        const Settings& settings)
    {
        AutoCalcStats result;
        for (int i = 0; i < sAttributeCount; ++i)
            result.mSpecial[i] = std::min(attributeWeights[i], 10);
        result.mSkills = skills;

        const auto isTagged
            = [&](int code) { return std::find(tagSkills.begin(), tagSkills.end(), code) != tagSkills.end(); };

        // Skill points of the levels after the first, at the rate of a first level
        // (an odd one: no bonus point), shared among the tag skills.
        const int luck = result.mSpecial[Luck - sFirstAttribute];
        const int perLevel = levelUpSkillPoints(result.mSpecial[Intelligence - sFirstAttribute], 1);
        const int points = (level - 1) * perLevel;
        int tagsLeft = forPlayer ? 4 : 3;
        const float pointsPerTag
            = std::floor(static_cast<float>(points) / static_cast<float>(tagsLeft)) * settings.mSkillPointsTagSkillMult;
        --tagsLeft;
        // What a tag skill could not take past 100 goes to the tag skills after it.
        float overflow = 0.f;

        for (int i = 0; i < sSkillCount; ++i)
        {
            const int code = sFirstSkill + i;
            if (code == BigGuns)
                continue;
            const int attribute = getSkillAttribute(code);
            float value = skillFromSpecial(settings.mSkillBase[i],
                static_cast<float>(result.mSpecial[attribute - sFirstAttribute]), static_cast<float>(luck), settings);
            if (isTagged(code))
            {
                value += pointsPerTag + overflow + settings.mTagSkillBonus;
                overflow = 0.f;
                if (value > 100.f)
                {
                    overflow = value - 100.f;
                    if (tagsLeft > 0)
                        overflow /= static_cast<float>(tagsLeft);
                }
                --tagsLeft;
            }
            result.mSkills[i] = static_cast<int>(std::min(value, 100.f));
        }
        return result;
    }
}
