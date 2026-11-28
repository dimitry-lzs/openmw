#ifndef OPENMW_COMPONENTS_FALLOUTPERK_PROGRESSION_H
#define OPENMW_COMPONENTS_FALLOUTPERK_PROGRESSION_H

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace ESM4
{
    struct Condition;
    struct Perk;
}

namespace FalloutPerk
{
    /// The game settings the perk and level-up rules read. Each starts at the
    /// executable's default; the game files' GMST of the same name replaces it.
    struct Settings
    {
        int mLevelsPerPerk = 2; // iLevelsPerPerk
        int mMaxTraits = 3; // iTraitMenuMaxNumTraits (FalloutNV.esm: 2)
        bool mHideUnavailablePerks = false; // bHideUnavailablePerks

        using Lookup = std::function<std::optional<float>(std::string_view)>;
        /// \return how many the game files replaced.
        int load(const Lookup& lookup);
    };

    /// Which of the two menus a perk is listed in.
    enum class PerkMenu
    {
        LevelUp,
        Trait,
    };

    /// What the eligibility rules need from the world, about the player.
    struct EligibilityInputs
    {
        int mPlayerLevel = 1;
        /// The rank the player holds now.
        int mRank = 0;
        /// GetIsSex's own answer for the player and the item's sex parameter
        /// (1 when it matches), as BGSPerk::IsPerkAttainable asks it.
        std::function<bool(const ESM4::Condition&)> mSexMatches;
        /// One requirement item's full answer on the player.
        std::function<bool(const ESM4::Condition&)> mItemHolds;
        /// The whole requirement list on the player (BGSPerk::IsPerkAvailable).
        /// \a why receives the first item that failed, if it can say.
        std::function<bool(std::string* why)> mRequirementsHold;
    };

    struct PerkStatus
    {
        /// The menu shows it at all.
        bool mListed = false;
        /// It can be taken now (requirements and level), shown in full.
        bool mAvailable = false;
        /// Why it is not listed or not available; empty when it is both.
        std::string mWhyNot;
    };

    /// The level-up and trait menus' rule for one perk (LevelUpMenu::Create,
    /// TraitMenu::Create): listed when its level is above 0, ranks are left,
    /// its trait flag matches the menu, the GetIsSex requirements match the
    /// player and it is playable; available when the requirements hold and
    /// its level is not above the player's. With bHideUnavailablePerks an
    /// unavailable perk is not listed.
    PerkStatus getPerkStatus(
        const ESM4::Perk& perk, PerkMenu menu, const EligibilityInputs& inputs, const Settings& settings);

    /// Is a perk due at \a level (a multiple of iLevelsPerPerk)?
    bool isPerkLevel(int level, const Settings& settings);

    /// What the level-up menu offers when the player reaches \a mLevel.
    struct LevelUp
    {
        int mLevel = 0;
        int mSkillPoints = 0;
        bool mPerkDue = false;
    };

    /// \param permanentIntelligence the player's permanent Intelligence
    /// \param adjustPoints the Adjust Gained Skill Points entry point on the
    ///        player, applied to the points as a number
    LevelUp makeLevelUp(int level, int permanentIntelligence, const Settings& settings,
        const std::function<float(float)>& adjustPoints = {});

    /// RewardXP's amount after the Adjust Experience Points entry point
    /// (\a adjust), rounded up, held so the total does not pass the
    /// experience of the last level, and nothing at the last level.
    int rewardedExperience(int amount, int currentExperience, int level, int maxLevel, int maxLevelExperience,
        const std::function<float(float)>& adjust = {});

    /// The player's tag skills: four slots of actor value codes, -1 for an
    /// empty one (TESClass's tag skills on the player's class).
    class TagSkills
    {
    public:
        static constexpr int sSlots = 4;

        TagSkills() { mSlots.fill(-1); }
        explicit TagSkills(const std::array<int, sSlots>& slots);

        bool isTagged(int code) const;
        /// SetPlayerTagSkill: \a code (a skill, or -1 to clear) into slot
        /// \a slot. False for a slot out of range or a code that is not a
        /// skill.
        bool setSlot(int slot, int code);
        /// Tag or untag a skill: tagging takes the first empty slot (false
        /// when there is none), untagging clears its slot.
        bool setTagged(int code, bool tagged);
        int count() const;
        const std::array<int, sSlots>& getSlots() const { return mSlots; }

    private:
        std::array<int, sSlots> mSlots;
    };
}

#endif
