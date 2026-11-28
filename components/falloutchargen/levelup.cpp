#include "levelup.hpp"

#include <algorithm>
#include <utility>

namespace FalloutChargen
{
    namespace
    {
        constexpr int sSkillMax = 100;
    }

    LevelUpMenu::LevelUpMenu(int level, std::vector<SkillEntry> skills, int skillPoints, int tagMultiplier,
        std::vector<PerkEntry> perks, Texts texts)
        : mLevel(level)
        , mTagMultiplier(std::max(tagMultiplier, 1))
        , mPerks(std::move(perks))
        , mTexts(std::move(texts))
    {
        std::stable_sort(
            skills.begin(), skills.end(), [](const SkillEntry& a, const SkillEntry& b) { return a.mName < b.mName; });
        int total = 0;
        for (SkillEntry& skill : skills)
        {
            total += skill.mValue;
            mLines.push_back({ std::move(skill), 0 });
        }
        // No more points than the skills have room for.
        const int room = static_cast<int>(mLines.size()) * sSkillMax - total;
        mPoints = std::max(std::min(skillPoints, room), 0);
        sortPerks(mPerks);
    }

    View LevelUpMenu::view() const
    {
        View view;
        view.mMenuId = getMenuId();
        view.mTitle = formatCount(mTexts.mLevelUpTitle, mLevel);
        const int max = mPage == 0 ? mPoints : 1;
        const int used = mPage == 0 ? mUsed : (mPerk ? 1 : 0);
        const int left = max - used;
        if (left == 1)
            view.mCounter = mPage == 0 ? mTexts.mLevelUpSkillCounter : mTexts.mLevelUpPerkCounter;
        else if (left != 0)
            view.mCounter
                = formatCount(mPage == 0 ? mTexts.mLevelUpSkillCounterPlural : mTexts.mLevelUpPerkCounterPlural, left);
        if (mPage == 0)
        {
            for (const Line& line : mLines)
                view.mRows.push_back({ .mLabel = line.mSkill.mName,
                    .mValue = std::to_string(std::min(valueOf(line), sSkillMax)),
                    .mAdjustable = true,
                    .mCanDecrease = line.mAdded > 0,
                    .mCanIncrease = valueOf(line) < sSkillMax && mUsed < mPoints });
        }
        else
        {
            for (std::size_t i = 0; i < mPerks.size(); ++i)
                view.mRows.push_back({ .mLabel = perkLabel(mPerks[i]),
                    .mSelected = mPerk == i,
                    .mSelectable = true,
                    .mUnavailable = !mPerks[i].mAvailable });
        }
        view.mButtons.push_back({ mTexts.mReset, ButtonAction::Reset, true });
        if (mPage > 0)
            view.mButtons.push_back({ mTexts.mBack, ButtonAction::Back, true });
        view.mButtons.push_back({ mTexts.mContinue, ButtonAction::Confirm, used == max });
        return view;
    }

    bool LevelUpMenu::select(std::size_t row)
    {
        if (mOutcome != Outcome::Open || mPage != 1 || row >= mPerks.size())
            return false;
        if (mPerk == row)
        {
            mPerk.reset();
            return true;
        }
        if (!mPerks[row].mAvailable)
            return false;
        mPerk = row;
        return true;
    }

    bool LevelUpMenu::increase(std::size_t row)
    {
        if (mOutcome != Outcome::Open || mPage != 0 || row >= mLines.size())
            return false;
        Line& line = mLines[row];
        if (valueOf(line) >= sSkillMax || mUsed >= mPoints)
            return false;
        line.mAdded += step(line);
        ++mUsed;
        return true;
    }

    bool LevelUpMenu::decrease(std::size_t row)
    {
        if (mOutcome != Outcome::Open || mPage != 0 || row >= mLines.size())
            return false;
        Line& line = mLines[row];
        if (line.mAdded <= 0)
            return false;
        line.mAdded -= step(line);
        --mUsed;
        return true;
    }

    bool LevelUpMenu::reset()
    {
        if (mOutcome != Outcome::Open)
            return false;
        if (mPage == 0)
        {
            for (Line& line : mLines)
                line.mAdded = 0;
            mUsed = 0;
        }
        else
            mPerk.reset();
        return true;
    }

    bool LevelUpMenu::confirm()
    {
        if (mOutcome != Outcome::Open)
            return false;
        const bool complete = mPage == 0 ? mUsed == mPoints : mPerk.has_value();
        if (!complete)
            return false;
        if (mPage < getLastPage())
            ++mPage;
        else
            mOutcome = Outcome::Done;
        return true;
    }

    bool LevelUpMenu::back()
    {
        if (mOutcome != Outcome::Open || mPage == 0)
            return false;
        --mPage;
        return true;
    }

    std::vector<std::pair<int, int>> LevelUpMenu::getSkillResults() const
    {
        std::vector<std::pair<int, int>> results;
        for (const Line& line : mLines)
            if (line.mAdded > 0)
                results.emplace_back(line.mSkill.mCode, std::min(valueOf(line), sSkillMax));
        return results;
    }

    std::optional<std::size_t> LevelUpMenu::getPerk() const
    {
        if (!mPerk)
            return std::nullopt;
        return mPerks[*mPerk].mKey;
    }
}
