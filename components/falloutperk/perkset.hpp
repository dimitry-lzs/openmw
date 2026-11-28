#ifndef OPENMW_COMPONENTS_FALLOUTPERK_PERKSET_H
#define OPENMW_COMPONENTS_FALLOUTPERK_PERKSET_H

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include <components/esm/formid.hpp>

#include "entrypoints.hpp"

namespace ESM4
{
    struct Perk;
    struct PerkEntry;
}

namespace FalloutPerk
{
    /// A perk entry in effect, with the perk it belongs to.
    struct ActiveEntry
    {
        const ESM4::Perk* mPerk = nullptr;
        const ESM4::PerkEntry* mEntry = nullptr;
    };

    /// What a change of rank did: the entries that stopped applying and those
    /// that started, in the perk's entry order. The caller carries out what
    /// they do outside the set (quest stages, abilities); entry point entries
    /// are already in or out of the set's lists.
    struct RankChange
    {
        bool mChanged = false;
        int mOldRank = 0;
        int mNewRank = 0;
        std::vector<ActiveEntry> mRemoved;
        std::vector<ActiveEntry> mApplied;
    };

    /// The perks one actor holds, with the rank of each, and per entry point
    /// the entry point entries in effect, in the order the game applies them.
    ///
    /// Only the entries of the rank held are in effect: an entry of rank r
    /// (counted from 0) applies while the perk is at rank r + 1. Raising a
    /// perk from rank 1 to 2 takes its rank-0 entries away and puts its rank-1
    /// entries in (PlayerCharacter::AddPerk and BGSPerk's rank update in the
    /// original).
    class PerkSet
    {
    public:
        struct Held
        {
            const ESM4::Perk* mPerk = nullptr;
            int mRank = 0;
        };

        /// 0 for a perk not held.
        int getRank(const ESM::FormId& perk) const;
        bool holds(const ESM::FormId& perk) const;

        /// Set \a perk to \a rank. A perk not yet held is added in front of
        /// the others (the game's list puts the newest first), even at rank 0.
        RankChange setRank(const ESM4::Perk& perk, int rank);
        /// Take the perk away: every entry of it stops applying, whatever its
        /// rank. Nothing for a perk not held.
        RankChange remove(const ESM4::Perk& perk);

        /// Newest first.
        const std::vector<Held>& getHeld() const { return mHeld; }
        /// The entry point entries in effect for \a entryPoint: priority
        /// highest first, then rank lowest first; of two equal, the one added
        /// later comes first. Empty outside 0..73.
        std::span<const ActiveEntry> getEntries(int entryPoint) const;

        void clear();

    private:
        void addEntry(const ActiveEntry& entry);
        void removeEntry(const ActiveEntry& entry);
        void changeEntries(const ESM4::Perk& perk, int oldRank, int newRank, RankChange& change);

        std::vector<Held> mHeld;
        std::array<std::vector<ActiveEntry>, sEntryPointCount> mEntries;
    };

    /// One entry's part in an entry point's evaluation, for the console.
    struct EntryTrace
    {
        ActiveEntry mEntry;
        /// Every tab's conditions held.
        bool mPassed = false;
        /// Its function changed the value (or would have, for a function that
        /// is not a value function: false).
        bool mApplied = false;
        float mBefore = 0.f;
        float mAfter = 0.f;
    };

    /// Run \a value through the entries in effect for a value entry point, in
    /// order (BGSEntryPoint::HandleEntryPoint): each entry whose tab
    /// conditions all hold (\a tabsHold) applies its function to the value
    /// as the previous one left it.
    float evaluateValueEntryPoint(int entryPoint, std::span<const ActiveEntry> entries, float value,
        const std::function<bool(const ESM4::PerkEntry&)>& tabsHold, const ValueInputs& inputs,
        std::vector<EntryTrace>* trace = nullptr);
}

#endif
