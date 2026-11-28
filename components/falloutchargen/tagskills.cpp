#include "tagskills.hpp"

#include <algorithm>
#include <utility>

namespace FalloutChargen
{
    TagSkillMenu::TagSkillMenu(
        std::vector<SkillEntry> skills, int tags, bool onlyAdd, bool showTagged, int tagBonus, Texts texts)
        : mTags(tags)
        , mOnlyAdd(onlyAdd)
        , mTagBonus(tagBonus)
        , mTexts(std::move(texts))
    {
        // Listed by name, as the original sorts them.
        std::stable_sort(
            skills.begin(), skills.end(), [](const SkillEntry& a, const SkillEntry& b) { return a.mName < b.mName; });
        for (SkillEntry& skill : skills)
        {
            Line line;
            line.mBase = skill.mTagged ? skill.mValue - mTagBonus : skill.mValue;
            if (skill.mTagged && showTagged)
            {
                line.mSelected = true;
                if (!mOnlyAdd)
                    ++mUsed;
            }
            line.mSkill = std::move(skill);
            mLines.push_back(std::move(line));
        }
    }

    View TagSkillMenu::view() const
    {
        View view;
        view.mMenuId = getMenuId();
        view.mTitle = formatCount(mTexts.mSkillsTitle, mUsed, mTags);
        const int left = mTags - mUsed;
        if (left != 0)
            view.mCounter = formatCount(mTexts.mSkillsCount, left) + (left != 1 ? mTexts.mPluralSuffix : "");
        for (const Line& line : mLines)
        {
            const int shown = std::clamp(line.mBase + (line.mSelected ? mTagBonus : 0), 0, 100);
            view.mRows.push_back({ .mLabel = line.mSkill.mName,
                .mValue = std::to_string(shown),
                .mSelected = line.mSelected,
                .mSelectable = true });
        }
        view.mButtons.push_back({ mTexts.mReset, ButtonAction::Reset, true });
        view.mButtons.push_back({ mTexts.mDone, ButtonAction::Confirm, mUsed == mTags });
        return view;
    }

    bool TagSkillMenu::select(std::size_t row)
    {
        if (mOutcome != Outcome::Open || row >= mLines.size())
            return false;
        Line& line = mLines[row];
        if (!line.mSelected)
        {
            if (mUsed >= mTags)
                return false;
            line.mSelected = true;
            ++mUsed;
            return true;
        }
        // AddTagSkills cannot take away a tag the player already had.
        if (mOnlyAdd && line.mSkill.mTagged)
            return false;
        line.mSelected = false;
        --mUsed;
        return true;
    }

    bool TagSkillMenu::reset()
    {
        if (mOutcome != Outcome::Open)
            return false;
        mUsed = 0;
        for (Line& line : mLines)
            line.mSelected = mOnlyAdd && line.mSkill.mTagged;
        return true;
    }

    bool TagSkillMenu::confirm()
    {
        if (mOutcome != Outcome::Open || mUsed != mTags)
            return false;
        mOutcome = Outcome::Done;
        return true;
    }

    std::vector<int> TagSkillMenu::getTags() const
    {
        std::vector<int> tags;
        for (const Line& line : mLines)
            if (line.mSelected)
                tags.push_back(line.mSkill.mCode);
        return tags;
    }
}
