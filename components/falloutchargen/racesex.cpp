#include "racesex.hpp"

#include <utility>

namespace FalloutChargen
{
    RaceSexMenu::RaceSexMenu(std::vector<RaceChoice> races, std::uint32_t currentRace, Sex sex, Texts texts)
        : mRaces(std::move(races))
        , mSex(sex)
        , mTexts(std::move(texts))
    {
        for (std::size_t i = 0; i < mRaces.size(); ++i)
            if (mRaces[i].mKey == currentRace)
                mRace = i;
    }

    View RaceSexMenu::view() const
    {
        View view;
        view.mMenuId = getMenuId();
        view.mTitle = "Race and sex";
        for (std::size_t i = 0; i < mRaces.size(); ++i)
            view.mRows.push_back({ .mLabel = mRaces[i].mName, .mSelected = i == mRace, .mSelectable = true });
        view.mRows.push_back({ .mLabel = "Male", .mSelected = mSex == Sex::Male, .mSelectable = true });
        view.mRows.push_back({ .mLabel = "Female", .mSelected = mSex == Sex::Female, .mSelectable = true });
        view.mButtons.push_back({ mTexts.mDone, ButtonAction::Confirm, true });
        return view;
    }

    bool RaceSexMenu::select(std::size_t row)
    {
        if (mOutcome != Outcome::Open)
            return false;
        if (row < mRaces.size())
            mRace = row;
        else if (row == mRaces.size())
            mSex = Sex::Male;
        else if (row == mRaces.size() + 1)
            mSex = Sex::Female;
        else
            return false;
        return true;
    }

    bool RaceSexMenu::confirm()
    {
        if (mOutcome != Outcome::Open)
            return false;
        mOutcome = Outcome::Done;
        return true;
    }

    std::optional<std::uint32_t> RaceSexMenu::getRace() const
    {
        if (mRaces.empty())
            return std::nullopt;
        return mRaces[mRace].mKey;
    }
}
