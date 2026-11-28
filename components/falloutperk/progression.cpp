#include "progression.hpp"

#include <algorithm>
#include <cmath>

#include <components/esm4/loadperk.hpp>
#include <components/falloutav/actorvalue.hpp>
#include <components/falloutav/formulas.hpp>

namespace FalloutPerk
{
    namespace
    {
        constexpr std::uint16_t sGetIsSex = 70;
    }

    int Settings::load(const Lookup& lookup)
    {
        int found = 0;
        if (const std::optional<float> value = lookup("iLevelsPerPerk"))
        {
            mLevelsPerPerk = static_cast<int>(*value);
            ++found;
        }
        if (const std::optional<float> value = lookup("iTraitMenuMaxNumTraits"))
        {
            mMaxTraits = static_cast<int>(*value);
            ++found;
        }
        if (const std::optional<float> value = lookup("bHideUnavailablePerks"))
        {
            mHideUnavailablePerks = *value != 0.f;
            ++found;
        }
        return found;
    }

    PerkStatus getPerkStatus(
        const ESM4::Perk& perk, PerkMenu menu, const EligibilityInputs& inputs, const Settings& settings)
    {
        PerkStatus status;
        auto refuse = [&](std::string why) {
            status.mListed = false;
            status.mAvailable = false;
            status.mWhyNot = std::move(why);
            return status;
        };

        if (perk.mLevel == 0)
            return refuse("level 0: never offered");
        if (inputs.mRank >= perk.mRanks)
            return refuse("rank " + std::to_string(inputs.mRank) + " of " + std::to_string(perk.mRanks) + " held");
        if (menu == PerkMenu::LevelUp && perk.mTrait)
            return refuse("a trait");
        if (menu == PerkMenu::Trait && !perk.mTrait)
            return refuse("not a trait");

        // IsPerkAttainable: the last GetIsSex requirement, by the function's
        // own answer alone.
        bool attainable = true;
        for (const ESM4::Condition& condition : perk.mConditions)
            if (condition.mFunction == sGetIsSex)
                attainable = inputs.mSexMatches ? inputs.mSexMatches(condition) : true;
        if (!attainable)
            return refuse("for the other sex");
        // CheckPlayerConditions: playable, and every GetIsSex item in full.
        if (!perk.mPlayable)
            return refuse("not playable");
        for (const ESM4::Condition& condition : perk.mConditions)
            if (condition.mFunction == sGetIsSex && inputs.mItemHolds && !inputs.mItemHolds(condition))
                return refuse("for the other sex");

        std::string why;
        const bool requirements = inputs.mRequirementsHold ? inputs.mRequirementsHold(&why) : true;
        const bool level = perk.mLevel <= inputs.mPlayerLevel;
        status.mAvailable = requirements && level;
        status.mListed = status.mAvailable || !settings.mHideUnavailablePerks;
        if (!level)
            status.mWhyNot = "needs level " + std::to_string(perk.mLevel);
        if (!requirements)
        {
            if (!status.mWhyNot.empty())
                status.mWhyNot += "; ";
            status.mWhyNot += "requirements: " + (why.empty() ? std::string("false") : why);
        }
        if (!status.mListed)
            status.mWhyNot += " (hidden: bHideUnavailablePerks)";
        return status;
    }

    bool isPerkLevel(int level, const Settings& settings)
    {
        return settings.mLevelsPerPerk > 0 && level % settings.mLevelsPerPerk == 0;
    }

    LevelUp makeLevelUp(
        int level, int permanentIntelligence, const Settings& settings, const std::function<float(float)>& adjustPoints)
    {
        LevelUp result;
        result.mLevel = level;
        float points = static_cast<float>(FalloutAV::levelUpSkillPoints(permanentIntelligence, level));
        if (adjustPoints)
            points = adjustPoints(points);
        result.mSkillPoints = static_cast<int>(points);
        result.mPerkDue = isPerkLevel(level, settings);
        return result;
    }

    int rewardedExperience(int amount, int currentExperience, int level, int maxLevel, int maxLevelExperience,
        const std::function<float(float)>& adjust)
    {
        if (level >= maxLevel)
            return 0;
        float value = static_cast<float>(amount);
        if (adjust)
            value = adjust(value);
        int gained = static_cast<int>(std::ceil(value));
        const int total = currentExperience + gained;
        if (total > maxLevelExperience)
            gained -= total - maxLevelExperience;
        return gained;
    }

    TagSkills::TagSkills(const std::array<int, sSlots>& slots)
        : mSlots(slots)
    {
        for (int& code : mSlots)
            if (!FalloutAV::isSkill(code))
                code = -1;
    }

    bool TagSkills::isTagged(int code) const
    {
        return FalloutAV::isSkill(code) && std::find(mSlots.begin(), mSlots.end(), code) != mSlots.end();
    }

    bool TagSkills::setSlot(int slot, int code)
    {
        if (slot < 0 || slot >= sSlots)
            return false;
        if (!FalloutAV::isSkill(code) && code != -1)
            return false;
        mSlots[static_cast<std::size_t>(slot)] = code;
        return true;
    }

    bool TagSkills::setTagged(int code, bool tagged)
    {
        if (!FalloutAV::isSkill(code))
            return false;
        if (tagged)
        {
            if (isTagged(code))
                return true;
            const auto empty = std::find(mSlots.begin(), mSlots.end(), -1);
            if (empty == mSlots.end())
                return false;
            *empty = code;
            return true;
        }
        for (int& slot : mSlots)
            if (slot == code)
                slot = -1;
        return true;
    }

    int TagSkills::count() const
    {
        return static_cast<int>(std::count_if(mSlots.begin(), mSlots.end(), [](int code) { return code != -1; }));
    }
}
