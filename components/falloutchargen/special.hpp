#ifndef OPENMW_COMPONENTS_FALLOUTCHARGEN_SPECIAL_H
#define OPENMW_COMPONENTS_FALLOUTCHARGEN_SPECIAL_H

#include <array>

#include "menu.hpp"

namespace FalloutChargen
{
    constexpr std::size_t sSpecialCount = 7;
    constexpr int sSpecialMin = 1;
    constexpr int sSpecialMax = 10;
    /// ShowLoveTesterMenuParams without its argument.
    constexpr int sDefaultTesterBudget = 35;

    using SpecialValues = std::array<int, sSpecialCount>;
    using SpecialNames = std::array<std::string, sSpecialCount>;

    /// The Vit-o-matic Vigor Tester (1074), ShowLoveTesterMenuParams <budget>.
    /// The budget is the total the seven values must add up to: a value
    /// rises while the total is under it (to 10 at most), falls to 1 at
    /// least, and the tester can only be left with the total exactly on it.
    class VigorTester final : public Menu
    {
    public:
        VigorTester(SpecialValues values, int budget, SpecialNames names, Texts texts);

        int getMenuId() const override { return LoveTesterMenuId; }
        View view() const override;
        bool increase(std::size_t row) override;
        bool decrease(std::size_t row) override;
        bool confirm() override;

        int getTotal() const;
        int getPointsLeft() const { return mBudget - getTotal(); }
        const SpecialValues& getValues() const { return mValues; }

    private:
        SpecialValues mValues;
        int mBudget;
        SpecialNames mNames;
        Texts mTexts;
    };

    /// The character generation menu's attribute mode (1048):
    /// SetSPECIALPoints <points> (a whole redistribution: every value above 1
    /// counts as assigned, and the points are the total less the seven ones)
    /// or AddSPECIALPoints <points> (only points on top of the values there,
    /// which cannot be taken below where they started). Done needs every
    /// point assigned.
    class AttributeMenu final : public Menu
    {
    public:
        AttributeMenu(SpecialValues values, int points, bool onlyAdd, SpecialNames names, Texts texts);

        int getMenuId() const override { return CharGenMenuId; }
        View view() const override;
        bool increase(std::size_t row) override;
        bool decrease(std::size_t row) override;
        bool reset() override;
        bool confirm() override;

        int getPointsUsed() const { return mUsed; }
        int getPoints() const { return mPoints; }
        /// The values the menu leaves (each value it started from, plus the
        /// points put on it).
        SpecialValues getResult() const;

    private:
        int valueOf(std::size_t row) const { return mValues[row] + mAdded[row]; }

        SpecialValues mValues;
        SpecialValues mAdded{};
        int mPoints;
        int mUsed = 0;
        int mInitialUsed = 0;
        bool mOnlyAdd;
        SpecialNames mNames;
        Texts mTexts;
    };
}

#endif
