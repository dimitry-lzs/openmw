#ifndef GAME_MWMECHANICS_FALLOUTPERKS_H
#define GAME_MWMECHANICS_FALLOUTPERKS_H

#include <array>
#include <cstddef>
#include <deque>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <vector>

#include <components/esm/formid.hpp>
#include <components/esm/refid.hpp>
#include <components/falloutperk/perkset.hpp>
#include <components/falloutperk/progression.hpp>

namespace ESM4
{
    struct Perk;
}

namespace MWWorld
{
    class Ptr;
}

namespace MWMechanics
{
    /// Fallout: New Vegas perks, traits, tag skills and level-ups for the
    /// session.
    ///
    /// In the original only the player holds perks: an NPC's or a creature's
    /// AddPerk, RemovePerk and GetPerkRank are empty (Actor's virtuals in the
    /// executable return 0 and do nothing), and no NPC_ or CREA record lists
    /// any. The player has two lists: their own, and the companion list
    /// (AddPerk's second argument), whose entries the original applies to the
    /// player's teammates.
    ///
    /// One object, rebuilt lazily after reset() (a new game or a load;
    /// nothing is saved yet). Perks are named by the engine's id of their
    /// record.
    class FalloutPerks
    {
    public:
        /// The session's.
        static FalloutPerks& get();

        void reset();

        const ESM4::Perk* findPerk(const ESM::RefId& perk) const;
        const FalloutPerk::Settings& getSettings();

        // ---- ranks (HasPerk, AddPerk, RemovePerk)

        /// 0 for anyone but the player, and for a perk the player does not hold.
        int getRank(const MWWorld::Ptr& actor, const ESM::RefId& perk, bool companion = false);
        /// HasPerk: the rank is not 0.
        bool hasPerk(const MWWorld::Ptr& actor, const ESM::RefId& perk, bool companion = false);
        /// AddPerk: one rank more, if the perk has ranks left. \return the rank
        /// held afterwards (the script function's value); 0 and nothing done
        /// for anyone but the player.
        int addPerk(const MWWorld::Ptr& actor, const ESM::RefId& perk, bool companion = false);
        /// Set the rank outright (the menus): its entries change as a rank
        /// change does. False for anyone but the player or a missing perk.
        bool setRank(const MWWorld::Ptr& actor, const ESM::RefId& perk, int rank, bool companion = false);
        /// RemovePerk: every entry of the perk stops applying.
        void removePerk(const MWWorld::Ptr& actor, const ESM::RefId& perk, bool companion = false);

        /// The abilities perk entries have given the player, in the order
        /// given. Nothing casts them: the magic system does not exist yet.
        const std::vector<ESM::FormId>& getAbilities() const { return mAbilities; }

        // ---- the menus' lists

        struct PerkChoice
        {
            ESM::RefId mPerk;
            const ESM4::Perk* mRecord = nullptr;
            int mRank = 0;
            FalloutPerk::PerkStatus mStatus;
        };
        /// The perks the level-up menu lists (\a everything: every perk with a
        /// level above 0, listed or not), each with whether it can be taken
        /// now and why not, in the menu's order: by level, then name.
        std::vector<PerkChoice> listLevelUpPerks(bool everything = false);
        /// The traits the trait menu lists.
        std::vector<PerkChoice> listTraits(bool everything = false);
        /// iTraitMenuMaxNumTraits.
        int getMaxTraits();

        // ---- entry points

        /// BGSEntryPoint::HandleEntryPoint for a value entry point: \a value
        /// after every entry in effect for \a owner whose tab conditions hold,
        /// tab 0 run on \a owner and tab i on \a filters[i - 1]. \a value
        /// unchanged for anyone but the player (teammates read the companion
        /// list in the original; nothing here knows who is a teammate yet),
        /// for a filter that is missing, and for a non-value entry point.
        float applyEntryPoint(int entryPoint, const MWWorld::Ptr& owner, float value,
            std::span<const MWWorld::Ptr> filters = {}, std::vector<FalloutPerk::EntryTrace>* trace = nullptr);

        /// Actor::GetMaxCarryWeight: the current Carry Weight actor value
        /// through Get Max Carry Weight. Nothing in the engine reads it yet.
        float getMaxCarryWeight(const MWWorld::Ptr& actor);

        // ---- tag skills (the four tag slots of the player's class)

        bool isTagSkill(int code);
        /// SetPlayerTagSkill: \a code (a skill, or -1) into slot 0..3.
        bool setTagSkillSlot(int slot, int code);
        /// The menus: tag (first free slot) or untag a skill.
        bool setTagSkill(int code, bool tagged);
        int getTagSkillCount();
        std::array<int, FalloutPerk::TagSkills::sSlots> getTagSkills();

        // ---- levelling

        /// RewardXP's amount after Adjust Experience Points, rounded up and
        /// held at the last level's experience; 0 at the last level.
        int rewardedExperience(int amount, int currentExperience, int level);
        /// The player has just reached \a level: a level-up is pending.
        void onPlayerLevelUp(int level);

        struct PendingLevelUp
        {
            FalloutPerk::LevelUp mLevelUp;
            /// Level-ups waiting, this one included.
            std::size_t mQueued = 0;
        };
        /// The oldest level-up not yet completed, with its skill points worked
        /// out now (from the permanent Intelligence and Adjust Gained Skill
        /// Points, as LevelUpMenu::Create does when the menu opens).
        std::optional<PendingLevelUp> getPendingLevelUp();

        struct LevelUpChoices
        {
            /// Skill points spent, per skill.
            std::vector<std::pair<int, int>> mSkillPoints;
            /// The perk chosen, when one is due (empty: none).
            ESM::RefId mPerk;
        };
        /// Apply the choices to the oldest pending level-up and drop it.
        /// \return false (and \a error says why) when the choices do not fit.
        bool completeLevelUp(const LevelUpChoices& choices, std::string& error);

        /// What AddSPECIALPoints and AddTagSkills ask of the character menus,
        /// which belong to the menus' feature: kept here until a menu takes it.
        struct CharGenRequest
        {
            enum class Kind
            {
                Special,
                TagSkills,
            };
            Kind mKind = Kind::Special;
            int mPoints = 0;
            /// Points added to what the player has, rather than a new total.
            bool mAdd = true;
        };
        void requestCharGenMenu(const CharGenRequest& request);
        const std::deque<CharGenRequest>& getCharGenRequests() const { return mRequests; }
        std::optional<CharGenRequest> takeCharGenRequest();

        // ---- console and log

        std::string describe(const MWWorld::Ptr& actor);
        std::string describeChoices(bool traits);
        std::string describeEntryPoint(int entryPoint, const MWWorld::Ptr& owner, float value);
        std::string nameOf(const ESM4::Perk* perk) const;

        struct Stats
        {
            std::size_t mEvaluations = 0;
            double mMicroseconds = 0;
        };
        const Stats& getStats() const { return mStats; }

    private:
        void build();
        void readTagSkills();
        void pushTagSkills();
        FalloutPerk::PerkSet* setOf(const MWWorld::Ptr& actor, bool companion);
        void carryOut(const FalloutPerk::RankChange& change, bool companion);
        FalloutPerk::EligibilityInputs eligibilityInputs(int rank);
        std::vector<PerkChoice> listFor(FalloutPerk::PerkMenu menu, bool everything);

        bool mBuilt = false;
        const void* mStore = nullptr;
        FalloutPerk::Settings mSettings;
        FalloutPerk::PerkSet mPlayer;
        FalloutPerk::PerkSet mCompanion;
        FalloutPerk::TagSkills mTags;
        bool mTagsRead = false;
        std::vector<ESM::FormId> mAbilities;
        std::deque<int> mPendingLevels;
        std::deque<CharGenRequest> mRequests;
        std::mt19937 mRandom{ 5489u };
        Stats mStats;
    };
}

#endif
