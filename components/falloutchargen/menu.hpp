#ifndef OPENMW_COMPONENTS_FALLOUTCHARGEN_MENU_H
#define OPENMW_COMPONENTS_FALLOUTCHARGEN_MENU_H

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace FalloutChargen
{
    /// The original's menu ids (the menu classes' ids in FalloutNV.exe), the
    /// numbers `begin MenuMode <id>` blocks name.
    enum MenuId : int
    {
        LevelUpMenuId = 1027,
        RaceSexMenuId = 1036,
        /// SPECIAL points (SetSPECIALPoints, AddSPECIALPoints) and tag skills
        /// (SetTagSkills, AddTagSkills) share one menu class.
        CharGenMenuId = 1048,
        /// The name entry on the PC (GetPlayerName).
        TextEditMenuId = 1051,
        /// The Vit-o-matic Vigor Tester (ShowLoveTesterMenuParams).
        LoveTesterMenuId = 1074,
        TraitMenuId = 1084,
    };

    /// The texts the menus show: the game settings the original formats, with
    /// the executable's defaults; the game files may override each.
    struct Texts
    {
        std::string mDone = "Done"; // sDone
        std::string mReset = "Reset"; // sReset
        std::string mContinue = "Continue"; // sContinue
        std::string mBack = "Back"; // sBack
        std::string mPluralSuffix = "s"; // sPluralPlain
        std::string mEnterName = "Enter character name."; // sEnterName
        std::string mAttributesTitle = "ATTRIBUTES: %d/%d Points Assigned"; // sAttributesTitle
        std::string mAttributesCount = "Distribute %d Point"; // sAttributesCount
        std::string mSkillsTitle = "SKILLS:  %d/%d Selected"; // sSkillsTitle
        std::string mSkillsCount = "Tag %d Skill"; // sSkillsCount
        std::string mTraitTitle = "CHOOSE UP TO %d TRAITS"; // sTraitMenuTitleText
        std::string mTraitTitleSingular = "CHOOSE %d TRAIT"; // sTraitMenuTitleTextSingular
        std::string mLevelUpTitle = "WELCOME TO LEVEL %d"; // sLevelUpTitleText
        std::string mLevelUpSkillCounter = "ASSIGN 1 SKILL POINT"; // sLevelUpSkillCounter
        std::string mLevelUpSkillCounterPlural = "ASSIGN %d SKILL POINTS"; // sLevelUpSkillCounterPl
        std::string mLevelUpPerkCounter = "CHOOSE 1 PERK"; // sLevelUpPerkCounter
        std::string mLevelUpPerkCounterPlural = "CHOOSE %d PERKS"; // sLevelUpPerkCounterPl
    };

    /// printf of one or two whole numbers into a game setting's text. A text
    /// with a conversion that is not %d (or more of them) is returned as is.
    std::string formatCount(std::string_view format, int first, std::optional<int> second = std::nullopt);

    /// What a button of a menu does.
    enum class ButtonAction
    {
        Confirm,
        Reset,
        Back,
        Cancel,
    };

    struct Button
    {
        std::string mLabel;
        ButtonAction mAction = ButtonAction::Confirm;
        bool mEnabled = true;
    };

    /// One line of a menu: a race, a sex, a SPECIAL, a skill, a trait or a perk.
    struct Row
    {
        std::string mLabel;
        std::string mValue;
        /// Picked (a tag, a trait, a perk, the race and sex chosen).
        bool mSelected = false;
        /// Clicking the line picks or unpicks it.
        bool mSelectable = false;
        /// The value has - and + buttons (a SPECIAL, a skill at level-up).
        bool mAdjustable = false;
        bool mCanDecrease = false;
        bool mCanIncrease = false;
        /// Shown, but its requirements are not met (a perk or trait).
        bool mUnavailable = false;
    };

    /// Everything a window needs to draw a menu, and what the console prints.
    struct View
    {
        int mMenuId = 0;
        std::string mTitle;
        /// Points left, or empty when none are.
        std::string mCounter;
        /// The text being typed, for a menu that takes text.
        std::optional<std::string> mText;
        std::vector<Row> mRows;
        std::vector<Button> mButtons;
    };

    enum class Outcome
    {
        Open,
        Done,
        Cancelled,
    };

    /// A menu's rules, apart from any widget: the window and the console both
    /// drive it through these calls. Each returns false when the original
    /// would refuse the action (a full budget, a value at its limit, a perk
    /// whose requirements are not met).
    class Menu
    {
    public:
        virtual ~Menu() = default;

        virtual int getMenuId() const = 0;
        virtual View view() const = 0;

        virtual bool select(std::size_t /*row*/) { return false; }
        virtual bool increase(std::size_t /*row*/) { return false; }
        virtual bool decrease(std::size_t /*row*/) { return false; }
        virtual bool setText(std::string_view /*text*/) { return false; }
        virtual bool reset() { return false; }
        /// The main button: Done, Continue or OK.
        virtual bool confirm() = 0;
        virtual bool back() { return false; }
        /// None of the original's chargen menus can be cancelled except the
        /// name entry.
        virtual bool cancel() { return false; }

        bool press(ButtonAction action);

        Outcome getOutcome() const { return mOutcome; }

    protected:
        Outcome mOutcome = Outcome::Open;
    };

    /// A case-insensitive match of \a name against the rows' labels, or a row
    /// number. nullopt when nothing matches.
    std::optional<std::size_t> findRow(const View& view, std::string_view name);

    /// The whole view as text, for the console and the log.
    std::string describe(const View& view);
}

#endif
