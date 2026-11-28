#ifndef OPENMW_COMPONENTS_FALLOUTCHARGEN_LEVELUP_H
#define OPENMW_COMPONENTS_FALLOUTCHARGEN_LEVELUP_H

#include "tagskills.hpp"
#include "traits.hpp"

namespace FalloutChargen
{
    /// The level-up menu (1027). Page one spends the level's skill points: a
    /// point raises a skill by one, a tag skill by iSkillPointsTagSkillMult,
    /// while the skill is under 100; a point can be taken back only from a
    /// skill this menu raised. Continue needs every point spent. Page two,
    /// when a perk is due and one is offered, takes exactly one available
    /// perk. Continue on the last page closes the menu.
    class LevelUpMenu final : public Menu
    {
    public:
        /// \a perks is empty when no perk is due this level.
        LevelUpMenu(int level, std::vector<SkillEntry> skills, int skillPoints, int tagMultiplier,
            std::vector<PerkEntry> perks, Texts texts);

        int getMenuId() const override { return LevelUpMenuId; }
        View view() const override;
        bool select(std::size_t row) override;
        bool increase(std::size_t row) override;
        bool decrease(std::size_t row) override;
        bool reset() override;
        bool confirm() override;
        bool back() override;

        int getPage() const { return mPage; }
        int getLastPage() const { return mPerks.empty() ? 0 : 1; }
        int getSkillPoints() const { return mPoints; }
        int getSkillPointsUsed() const { return mUsed; }
        /// Each skill this menu raised and the value it leaves it at.
        std::vector<std::pair<int, int>> getSkillResults() const;
        /// The perk taken, by its key.
        std::optional<std::size_t> getPerk() const;

    private:
        struct Line
        {
            SkillEntry mSkill;
            int mAdded = 0;
        };

        int step(const Line& line) const { return line.mSkill.mTagged ? mTagMultiplier : 1; }
        int valueOf(const Line& line) const { return line.mSkill.mValue + line.mAdded; }

        int mLevel;
        std::vector<Line> mLines;
        int mPoints;
        int mUsed = 0;
        int mTagMultiplier;
        std::vector<PerkEntry> mPerks;
        std::optional<std::size_t> mPerk;
        int mPage = 0;
        Texts mTexts;
    };
}

#endif
