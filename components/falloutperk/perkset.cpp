#include "perkset.hpp"

#include <algorithm>

#include <components/esm4/loadperk.hpp>

namespace FalloutPerk
{
    namespace
    {
        /// The order of a perk owner's entries for one entry point: priority
        /// highest first, then rank lowest first.
        int compareActive(const ESM4::PerkEntry& a, const ESM4::PerkEntry& b)
        {
            if (a.mPriority != b.mPriority)
                return a.mPriority > b.mPriority ? -1 : 1;
            if (a.mRank != b.mRank)
                return a.mRank < b.mRank ? -1 : 1;
            return 0;
        }
    }

    int PerkSet::getRank(const ESM::FormId& perk) const
    {
        for (const Held& held : mHeld)
            if (held.mPerk->mId == perk)
                return held.mRank;
        return 0;
    }

    bool PerkSet::holds(const ESM::FormId& perk) const
    {
        return std::any_of(mHeld.begin(), mHeld.end(), [&](const Held& held) { return held.mPerk->mId == perk; });
    }

    void PerkSet::addEntry(const ActiveEntry& entry)
    {
        const int entryPoint = entry.mEntry->mEntryPoint;
        if (entryPoint >= sEntryPointCount)
            return;
        std::vector<ActiveEntry>& list = mEntries[static_cast<std::size_t>(entryPoint)];
        // Already in: the game's list refuses a second copy too.
        if (std::any_of(list.begin(), list.end(), [&](const ActiveEntry& e) { return e.mEntry == entry.mEntry; }))
            return;
        const auto at = std::find_if(list.begin(), list.end(),
            [&](const ActiveEntry& other) { return compareActive(*entry.mEntry, *other.mEntry) <= 0; });
        list.insert(at, entry);
    }

    void PerkSet::removeEntry(const ActiveEntry& entry)
    {
        const int entryPoint = entry.mEntry->mEntryPoint;
        if (entryPoint >= sEntryPointCount)
            return;
        std::vector<ActiveEntry>& list = mEntries[static_cast<std::size_t>(entryPoint)];
        list.erase(
            std::remove_if(list.begin(), list.end(), [&](const ActiveEntry& e) { return e.mEntry == entry.mEntry; }),
            list.end());
    }

    void PerkSet::changeEntries(const ESM4::Perk& perk, int oldRank, int newRank, RankChange& change)
    {
        for (const ESM4::PerkEntry& entry : perk.mEntries)
        {
            const ActiveEntry active{ &perk, &entry };
            const int heldAt = entry.mRank + 1;
            if (heldAt == oldRank)
            {
                if (entry.mType == ESM4::PerkEntry::Type::EntryPoint)
                    removeEntry(active);
                change.mRemoved.push_back(active);
            }
            else if (heldAt == newRank)
            {
                if (entry.mType == ESM4::PerkEntry::Type::EntryPoint)
                    addEntry(active);
                change.mApplied.push_back(active);
            }
        }
    }

    RankChange PerkSet::setRank(const ESM4::Perk& perk, int rank)
    {
        RankChange change;
        change.mNewRank = rank;
        for (Held& held : mHeld)
        {
            if (held.mPerk->mId != perk.mId)
                continue;
            change.mOldRank = held.mRank;
            if (held.mRank == rank)
                return change;
            changeEntries(perk, held.mRank, rank, change);
            held.mRank = rank;
            change.mChanged = true;
            return change;
        }
        mHeld.insert(mHeld.begin(), Held{ &perk, rank });
        changeEntries(perk, 0, rank, change);
        change.mChanged = true;
        return change;
    }

    RankChange PerkSet::remove(const ESM4::Perk& perk)
    {
        RankChange change;
        const auto found
            = std::find_if(mHeld.begin(), mHeld.end(), [&](const Held& held) { return held.mPerk->mId == perk.mId; });
        if (found == mHeld.end())
            return change;
        change.mOldRank = found->mRank;
        change.mChanged = true;
        for (const ESM4::PerkEntry& entry : perk.mEntries)
        {
            const ActiveEntry active{ &perk, &entry };
            if (entry.mType == ESM4::PerkEntry::Type::EntryPoint)
                removeEntry(active);
            change.mRemoved.push_back(active);
        }
        mHeld.erase(found);
        return change;
    }

    std::span<const ActiveEntry> PerkSet::getEntries(int entryPoint) const
    {
        if (entryPoint < 0 || entryPoint >= sEntryPointCount)
            return {};
        return mEntries[static_cast<std::size_t>(entryPoint)];
    }

    void PerkSet::clear()
    {
        mHeld.clear();
        for (std::vector<ActiveEntry>& list : mEntries)
            list.clear();
    }

    float evaluateValueEntryPoint(int entryPoint, std::span<const ActiveEntry> entries, float value,
        const std::function<bool(const ESM4::PerkEntry&)>& tabsHold, const ValueInputs& inputs,
        std::vector<EntryTrace>* trace)
    {
        const EntryPointInfo* info = getEntryPoint(entryPoint);
        if (info == nullptr)
            return value;
        for (const ActiveEntry& active : entries)
        {
            EntryTrace step;
            step.mEntry = active;
            step.mBefore = value;
            step.mPassed = !tabsHold || tabsHold(*active.mEntry);
            if (step.mPassed)
                step.mApplied = applyValueFunction(*active.mEntry, info->mType, value, inputs);
            step.mAfter = value;
            if (trace != nullptr)
                trace->push_back(step);
        }
        return value;
    }
}
