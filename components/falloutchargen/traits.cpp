#include "traits.hpp"

#include <algorithm>
#include <tuple>
#include <utility>

namespace FalloutChargen
{
    std::string perkLabel(const PerkEntry& perk)
    {
        if (perk.mRanks > 1 && perk.mRank > 0)
            return perk.mName + " (" + std::to_string(perk.mRank + 1) + ")";
        return perk.mName;
    }

    void sortPerks(std::vector<PerkEntry>& perks)
    {
        std::stable_sort(perks.begin(), perks.end(), [](const PerkEntry& a, const PerkEntry& b) {
            return std::make_tuple(!a.mAvailable, a.mLevel, perkLabel(a))
                < std::make_tuple(!b.mAvailable, b.mLevel, perkLabel(b));
        });
    }

    TraitMenu::TraitMenu(std::vector<PerkEntry> traits, int maxTraits, Texts texts)
        : mTraits(std::move(traits))
        , mMax(maxTraits)
        , mTexts(std::move(texts))
    {
        sortPerks(mTraits);
        mSelected.assign(mTraits.size(), false);
    }

    View TraitMenu::view() const
    {
        View view;
        view.mMenuId = getMenuId();
        view.mTitle = formatCount(mMax == 1 ? mTexts.mTraitTitleSingular : mTexts.mTraitTitle, mMax);
        const int picked = static_cast<int>(std::count(mSelected.begin(), mSelected.end(), true));
        view.mCounter = std::to_string(picked) + "/" + std::to_string(mMax);
        for (std::size_t i = 0; i < mTraits.size(); ++i)
            view.mRows.push_back({ .mLabel = perkLabel(mTraits[i]),
                .mSelected = mSelected[i],
                .mSelectable = true,
                .mUnavailable = !mTraits[i].mAvailable });
        view.mButtons.push_back({ mTexts.mReset, ButtonAction::Reset, true });
        view.mButtons.push_back({ mTexts.mDone, ButtonAction::Confirm, true });
        return view;
    }

    bool TraitMenu::select(std::size_t row)
    {
        if (mOutcome != Outcome::Open || row >= mTraits.size())
            return false;
        if (mSelected[row])
        {
            mSelected[row] = false;
            return true;
        }
        const int picked = static_cast<int>(std::count(mSelected.begin(), mSelected.end(), true));
        if (!mTraits[row].mAvailable || picked >= mMax)
            return false;
        mSelected[row] = true;
        return true;
    }

    bool TraitMenu::reset()
    {
        if (mOutcome != Outcome::Open)
            return false;
        mSelected.assign(mTraits.size(), false);
        return true;
    }

    bool TraitMenu::confirm()
    {
        if (mOutcome != Outcome::Open)
            return false;
        mOutcome = Outcome::Done;
        return true;
    }

    std::vector<std::size_t> TraitMenu::getChosen() const
    {
        std::vector<std::size_t> chosen;
        for (std::size_t i = 0; i < mTraits.size(); ++i)
            if (mSelected[i])
                chosen.push_back(mTraits[i].mKey);
        return chosen;
    }
}
