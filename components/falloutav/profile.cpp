#include "profile.hpp"

#include <components/esm4/loadclas.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loadnpc.hpp>

namespace FalloutAV
{
    namespace
    {
        template <class Record>
        void readAIData(Profile& profile, const Record* record)
        {
            if (record == nullptr || !record->mHasFo3AIData)
                return;
            const ESM4::Fo3Stats::AIData& ai = record->mFo3AIData;
            profile.mRecord[Aggression] = ai.mAggression;
            profile.mRecord[Confidence] = ai.mConfidence;
            profile.mRecord[Energy] = ai.mEnergy;
            profile.mRecord[Responsibility] = ai.mResponsibility;
            profile.mRecord[Mood] = ai.mMood;
            profile.mRecord[Assistance] = ai.mAssistance;
        }

        template <class Record>
        void readLevel(Profile& profile, const Record& record, std::uint32_t pcLevelMultFlag)
        {
            const ESM4::ACBS_FO3& acbs = record.mBaseConfig.fo3;
            profile.mLevelField = acbs.levelOrMult;
            profile.mPcLevelMult = (acbs.flags & pcLevelMultFlag) != 0;
            profile.mCalcMin = acbs.calcMinlevel;
            profile.mCalcMax = acbs.calcMaxlevel;
            profile.mRecord[Fatigue] = acbs.fatigue;
            profile.mRecord[SpeedMult] = acbs.speedMultiplier;
        }
    }

    Profile makeNpcProfile(const NpcRecords& records, bool isPlayer, int playerLevel, const Settings& settings)
    {
        Profile profile;
        profile.mKind = isPlayer ? ActorKind::Player : ActorKind::Npc;
        readAIData(profile, records.mAIData);
        if (records.mBaseData != nullptr)
            profile.mRecord[Karma] = records.mBaseData->mBaseConfig.fo3.karma;

        const ESM4::Npc* stats = records.mStats;
        if (stats == nullptr)
            return profile;
        readLevel(profile, *stats, ESM4::Npc::FO3_PCLevelMult);
        profile.mAutoCalc = (stats->mBaseConfig.fo3.flags & ESM4::Npc::FO3_AutoCalcStats) != 0;

        std::array<int, sAttributeCount> special{};
        for (int i = 0; i < sAttributeCount; ++i)
            special[i] = stats->mFo3Data.mSpecial[i];
        std::array<int, sSkillCount> skills{};
        for (int i = 0; i < sSkillCount; ++i)
        {
            skills[i] = stats->mFo3Skills.mValues[i];
            if (!profile.mAutoCalc)
                skills[i] += stats->mFo3Skills.mOffsets[i];
        }

        const ESM4::Class* actorClass = records.mClass;
        if (actorClass != nullptr && actorClass->mHasFo3Data)
        {
            for (std::int32_t tag : actorClass->mFo3Data.mTagSkills)
                if (isSkill(tag))
                    profile.mTagSkills[tag - sFirstSkill] = true;
        }

        // An auto-calculated record's SPECIAL and skills come from its class at
        // the level it stands at, not from what the editor stored for it.
        if (profile.mAutoCalc && actorClass != nullptr && actorClass->mHasFo3Data)
        {
            std::array<int, sAttributeCount> weights{};
            for (int i = 0; i < sAttributeCount; ++i)
                weights[i] = actorClass->mAttributeWeights[i];
            const int level = recordLevel(
                profile.mLevelField, profile.mPcLevelMult, playerLevel, profile.mCalcMin, profile.mCalcMax);
            const AutoCalcStats calculated
                = autoCalcStats(weights, actorClass->mFo3Data.mTagSkills, skills, level, isPlayer, settings);
            special = calculated.mSpecial;
            skills = calculated.mSkills;
        }

        for (int i = 0; i < sAttributeCount; ++i)
            profile.mRecord[sFirstAttribute + i] = static_cast<float>(special[i]);
        for (int i = 0; i < sSkillCount; ++i)
            profile.mRecord[sFirstSkill + i] = static_cast<float>(skills[i]);
        profile.mRecord[Health] = static_cast<float>(stats->mFo3Data.mBaseHealth);
        return profile;
    }

    Profile makeCreatureProfile(const CreatureRecords& records, int /*playerLevel*/)
    {
        Profile profile;
        profile.mKind = ActorKind::Creature;
        readAIData(profile, records.mAIData);
        if (records.mBaseData != nullptr)
            profile.mRecord[Karma] = records.mBaseData->mBaseConfig.fo3.karma;

        const ESM4::Creature* stats = records.mStats;
        if (stats == nullptr)
            return profile;
        readLevel(profile, *stats, ESM4::Creature::FO3_PCLevelMult);
        const ESM4::Fo3Stats::CreatureData& data = stats->mFo3Data;
        for (int i = 0; i < sAttributeCount; ++i)
            profile.mRecord[sFirstAttribute + i] = data.mSpecial[i];
        profile.mCreatureHealth = data.mHealth;
        profile.mCreatureCombatSkill = data.mCombatSkill;
        profile.mRecord[Health] = data.mHealth;
        profile.mRecord[UnarmedDamage] = data.mDamage;
        return profile;
    }
}
