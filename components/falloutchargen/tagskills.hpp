#ifndef OPENMW_COMPONENTS_FALLOUTCHARGEN_TAGSKILLS_H
#define OPENMW_COMPONENTS_FALLOUTCHARGEN_TAGSKILLS_H

#include "menu.hpp"

namespace FalloutChargen
{
    struct SkillEntry
    {
        int mCode = 0;
        std::string mName;
        /// The skill's permanent value now, a tag's bonus included.
        int mValue = 0;
        bool mTagged = false;
    };

    /// The character generation menu's skill mode (1048). SetTagSkills
    /// <count> [show tagged]: a fresh choice of \a count tags; with "show
    /// tagged" the skills tagged already start picked and count. AddTagSkills
    /// <count>: \a count more, the old tags kept and not counted. Done needs
    /// all \a count picked. A picked skill shows its value with the tag bonus.
    class TagSkillMenu final : public Menu
    {
    public:
        TagSkillMenu(
            std::vector<SkillEntry> skills, int tags, bool onlyAdd, bool showTagged, int tagBonus, Texts texts);

        int getMenuId() const override { return CharGenMenuId; }
        View view() const override;
        bool select(std::size_t row) override;
        bool reset() override;
        bool confirm() override;

        int getPicked() const { return mUsed; }
        /// The skills tagged when the menu closes.
        std::vector<int> getTags() const;

    private:
        struct Line
        {
            SkillEntry mSkill;
            /// The value without a tag bonus.
            int mBase = 0;
            bool mSelected = false;
        };

        std::vector<Line> mLines;
        int mTags;
        int mUsed = 0;
        bool mOnlyAdd;
        int mTagBonus;
        Texts mTexts;
    };
}

#endif
