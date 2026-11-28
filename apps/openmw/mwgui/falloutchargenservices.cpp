#include "falloutchargenservices.hpp"

#include <cmath>

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadperk.hpp>
#include <components/falloutav/actorvalue.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"
#include "../mwmechanics/falloutactorvalues.hpp"
#include "../mwmechanics/falloutperks.hpp"
#include "../mwworld/ptr.hpp"

namespace MWGui::FalloutChargenServices
{
    namespace
    {
        namespace AV = MWMechanics::FalloutActorValues;

        MWMechanics::FalloutPerks& perks()
        {
            return MWMechanics::FalloutPerks::get();
        }

        MWWorld::Ptr player()
        {
            return MWBase::Environment::get().getWorld()->getPlayerPtr();
        }

        std::vector<PerkInfo> toInfo(const std::vector<MWMechanics::FalloutPerks::PerkChoice>& choices)
        {
            std::vector<PerkInfo> list;
            list.reserve(choices.size());
            for (const MWMechanics::FalloutPerks::PerkChoice& choice : choices)
            {
                PerkInfo info;
                info.mId = choice.mPerk;
                info.mRank = choice.mRank;
                if (choice.mRecord != nullptr)
                {
                    info.mName = choice.mRecord->mFullName;
                    info.mLevel = choice.mRecord->mLevel;
                    info.mRanks = choice.mRecord->mRanks;
                }
                info.mAvailable = choice.mStatus.mAvailable;
                info.mWhyNot = choice.mStatus.mWhyNot;
                list.push_back(std::move(info));
            }
            return list;
        }
    }

    float getBase(int code)
    {
        return AV::getPlayerSheet().getBase(code);
    }

    float getPermanent(int code)
    {
        return AV::getPlayerSheet().getPermanent(code);
    }

    void setBase(int code, float value)
    {
        AV::getPlayerSheet().setBase(code, value);
    }

    std::vector<PerkInfo> listTraits()
    {
        return toInfo(perks().listTraits());
    }

    std::vector<PerkInfo> listLevelUpPerks()
    {
        return toInfo(perks().listLevelUpPerks());
    }

    void addPerk(const ESM::RefId& perk)
    {
        perks().addPerk(player(), perk);
    }

    void removePerk(const ESM::RefId& perk)
    {
        perks().removePerk(player(), perk);
    }

    int getPerkRank(const ESM::RefId& perk)
    {
        return perks().getRank(player(), perk);
    }

    void setTagSkill(int skill, bool tagged)
    {
        perks().setTagSkill(skill, tagged);
    }

    bool isTagSkill(int skill)
    {
        return perks().isTagSkill(skill);
    }

    int getTagSkillCount()
    {
        return perks().getTagSkillCount();
    }

    std::optional<PendingLevelUp> getPendingLevelUp()
    {
        const std::optional<MWMechanics::FalloutPerks::PendingLevelUp> pending = perks().getPendingLevelUp();
        if (!pending)
            return std::nullopt;
        PendingLevelUp levelUp;
        levelUp.mLevel = pending->mLevelUp.mLevel;
        levelUp.mSkillPoints = pending->mLevelUp.mSkillPoints;
        levelUp.mPerkDue = pending->mLevelUp.mPerkDue;
        return levelUp;
    }

    void completeLevelUp(const LevelUpChoices& choices)
    {
        // The menu hands over each skill's new permanent value; the perks
        // runtime takes the points spent. They are the same number: a skill
        // point raises a skill by iSkillPointsTagSkillMult when it is tagged,
        // which FalloutNV.esm does not set, so the executable's default of 1
        // holds for every skill.
        MWMechanics::FalloutPerks::LevelUpChoices spent;
        for (const auto& [skill, value] : choices.mSkills)
        {
            const int points = static_cast<int>(std::lround(static_cast<float>(value) - getPermanent(skill)));
            if (points > 0)
                spent.mSkillPoints.emplace_back(skill, points);
        }
        if (choices.mPerk)
            spent.mPerk = *choices.mPerk;
        std::string error;
        if (!perks().completeLevelUp(spent, error))
            Log(Debug::Warning) << "Fallout chargen: the level-up was not completed: " << error;
    }

    void reset()
    {
        // The state lives in the perks runtime, which FalloutScripts::clear
        // resets on a new game and on a load.
    }
}
