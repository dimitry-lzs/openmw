#ifndef MWGUI_FALLOUTCHARGENSERVICES_H
#define MWGUI_FALLOUTCHARGENSERVICES_H

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <components/esm/refid.hpp>

namespace MWGui
{
    /// Everything the FNV character creation and level-up menus need from the
    /// rest of the game, in one place: the integration contract with the perks
    /// target (workspace docs/plans/2026-11-28-round3-targets.md).
    ///
    /// SPECIAL and skills go through MWMechanics::FalloutActorValues; traits,
    /// perks, tag skills and the pending level-up through
    /// MWMechanics::FalloutPerks (re-pointed there at the round-3
    /// integration; the menus' first bodies were provisional).
    namespace FalloutChargenServices
    {
        /// The player's values, by actor value code (FalloutAV::Code).
        float getBase(int code);
        float getPermanent(int code);
        void setBase(int code, float value);

        /// A perk or trait the menus may offer, and whether the player may
        /// take it now.
        struct PerkInfo
        {
            ESM::RefId mId;
            std::string mName;
            /// The level it needs.
            int mLevel = 0;
            /// The player's rank now, and how many ranks it has.
            int mRank = 0;
            int mRanks = 1;
            bool mAvailable = false;
            /// Why it is not available, when it is not.
            std::string mWhyNot;
        };

        /// The traits ShowTraitMenu offers.
        std::vector<PerkInfo> listTraits();
        /// The perks the level-up menu offers now.
        std::vector<PerkInfo> listLevelUpPerks();
        /// One rank more of \a perk (a trait has one).
        void addPerk(const ESM::RefId& perk);
        void removePerk(const ESM::RefId& perk);
        int getPerkRank(const ESM::RefId& perk);

        void setTagSkill(int skill, bool tagged);
        bool isTagSkill(int skill);
        int getTagSkillCount();

        struct PendingLevelUp
        {
            /// The level the menu welcomes the player to.
            int mLevel = 0;
            int mSkillPoints = 0;
            bool mPerkDue = false;
        };
        /// nullopt while no level-up is waiting for its menu.
        std::optional<PendingLevelUp> getPendingLevelUp();

        struct LevelUpChoices
        {
            /// Each skill raised and the permanent value it is raised to.
            std::vector<std::pair<int, int>> mSkills;
            std::optional<ESM::RefId> mPerk;
        };
        void completeLevelUp(const LevelUpChoices& choices);

        /// A new game or a load. Nothing to do: the perks runtime is reset by
        /// FalloutScripts::clear.
        void reset();
    }
}

#endif
