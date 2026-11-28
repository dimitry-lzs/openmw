#include "special.hpp"

#include <numeric>
#include <utility>

namespace FalloutChargen
{
    VigorTester::VigorTester(SpecialValues values, int budget, SpecialNames names, Texts texts)
        : mValues(values)
        , mBudget(budget)
        , mNames(std::move(names))
        , mTexts(std::move(texts))
    {
    }

    int VigorTester::getTotal() const
    {
        return std::accumulate(mValues.begin(), mValues.end(), 0);
    }

    View VigorTester::view() const
    {
        View view;
        view.mMenuId = getMenuId();
        view.mTitle = "Vit-o-matic Vigor Tester";
        const int left = getPointsLeft();
        view.mCounter = std::to_string(left);
        for (std::size_t i = 0; i < sSpecialCount; ++i)
            view.mRows.push_back({ .mLabel = mNames[i],
                .mValue = std::to_string(mValues[i]),
                .mAdjustable = true,
                .mCanDecrease = mValues[i] > sSpecialMin,
                .mCanIncrease = mValues[i] < sSpecialMax && left > 0 });
        view.mButtons.push_back({ mTexts.mDone, ButtonAction::Confirm, left == 0 });
        return view;
    }

    bool VigorTester::increase(std::size_t row)
    {
        if (mOutcome != Outcome::Open || row >= sSpecialCount || getTotal() >= mBudget || mValues[row] >= sSpecialMax)
            return false;
        ++mValues[row];
        return true;
    }

    bool VigorTester::decrease(std::size_t row)
    {
        if (mOutcome != Outcome::Open || row >= sSpecialCount || mValues[row] <= sSpecialMin)
            return false;
        --mValues[row];
        return true;
    }

    bool VigorTester::confirm()
    {
        if (mOutcome != Outcome::Open || getTotal() != mBudget)
            return false;
        mOutcome = Outcome::Done;
        return true;
    }

    AttributeMenu::AttributeMenu(SpecialValues values, int points, bool onlyAdd, SpecialNames names, Texts texts)
        : mValues(values)
        , mPoints(points)
        , mOnlyAdd(onlyAdd)
        , mNames(std::move(names))
        , mTexts(std::move(texts))
    {
        if (!mOnlyAdd)
        {
            // A redistribution: one point of each value is free, the rest of
            // the values are points already assigned.
            mPoints -= static_cast<int>(sSpecialCount);
            for (const int value : mValues)
                mInitialUsed += value - 1;
        }
        mUsed = mInitialUsed;
    }

    View AttributeMenu::view() const
    {
        View view;
        view.mMenuId = getMenuId();
        view.mTitle = formatCount(mTexts.mAttributesTitle, mUsed, mPoints);
        const int left = mPoints - mUsed;
        if (left != 0)
            view.mCounter = formatCount(mTexts.mAttributesCount, left) + (left != 1 ? mTexts.mPluralSuffix : "");
        for (std::size_t i = 0; i < sSpecialCount; ++i)
            view.mRows.push_back({ .mLabel = mNames[i],
                .mValue = std::to_string(valueOf(i)),
                .mAdjustable = true,
                .mCanDecrease = valueOf(i) > sSpecialMin && (mAdded[i] > 0 || !mOnlyAdd),
                .mCanIncrease = valueOf(i) < sSpecialMax && mUsed < mPoints });
        view.mButtons.push_back({ mTexts.mReset, ButtonAction::Reset, true });
        view.mButtons.push_back({ mTexts.mDone, ButtonAction::Confirm, mUsed == mPoints });
        return view;
    }

    bool AttributeMenu::increase(std::size_t row)
    {
        if (mOutcome != Outcome::Open || row >= sSpecialCount || valueOf(row) >= sSpecialMax || mUsed >= mPoints)
            return false;
        ++mAdded[row];
        ++mUsed;
        return true;
    }

    bool AttributeMenu::decrease(std::size_t row)
    {
        if (mOutcome != Outcome::Open || row >= sSpecialCount || valueOf(row) <= sSpecialMin
            || (mOnlyAdd && mAdded[row] <= 0))
            return false;
        --mAdded[row];
        --mUsed;
        return true;
    }

    bool AttributeMenu::reset()
    {
        if (mOutcome != Outcome::Open)
            return false;
        mAdded = {};
        mUsed = mInitialUsed;
        return true;
    }

    bool AttributeMenu::confirm()
    {
        if (mOutcome != Outcome::Open || mUsed != mPoints)
            return false;
        mOutcome = Outcome::Done;
        return true;
    }

    SpecialValues AttributeMenu::getResult() const
    {
        SpecialValues result{};
        for (std::size_t i = 0; i < sSpecialCount; ++i)
            result[i] = valueOf(i);
        return result;
    }
}
