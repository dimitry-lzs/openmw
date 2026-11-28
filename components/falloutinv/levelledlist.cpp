#include "levelledlist.hpp"

#include <algorithm>

#include <components/esm4/loadlvli.hpp>

namespace FalloutInv
{
    namespace
    {
        // A nested list deeper than this is a cycle in the data; the game would recurse until it
        // ran out of stack.
        constexpr int sMaxDepth = 16;

        void resolve(const LevelledSource& source, const LevelledList& list, int level, int count, Random& random,
            std::vector<ResolvedItem>& out, int depth);

        /// An entry the pick came up with: an item goes into @p selected, a nested list is resolved
        /// into it.
        void take(const LevelledSource& source, const LevelledList& list, const LevelledEntry& entry, int level,
            Random& random, std::vector<ResolvedItem>& selected, int depth)
        {
            if (entry.mCount <= 0)
                return;
            if (const LevelledList* nested = source.findList(entry.mItem))
                resolve(source, *nested, level, entry.mCount, random, selected, depth + 1);
            else if (source.isItem(entry.mItem))
                addResolved(selected, ResolvedItem{ entry.mItem, entry.mCount, entry.mData, list.mId });
        }

        void resolve(const LevelledSource& source, const LevelledList& list, int level, int count, Random& random,
            std::vector<ResolvedItem>& out, int depth)
        {
            if (depth > sMaxDepth || count <= 0)
                return;
            level = std::max(level, 1);

            // With "all below" the level is capped at the list's highest entry, so a level
            // difference still finds the top of the list for an owner above it.
            int pickLevel = level;
            if (list.mAllBelow)
            {
                int highest = 0;
                for (const LevelledEntry& entry : list.mEntries)
                    highest = std::max(highest, entry.mLevel);
                pickLevel = std::min(pickLevel, highest);
            }

            std::vector<ResolvedItem> selected;
            if (list.mEachInCount)
            {
                for (int i = 0; i < count; ++i)
                    if (const auto index = pickLevelledEntry(source, list, pickLevel, random))
                        take(source, list, list.mEntries[*index], level, random, selected, depth);
            }
            else
            {
                if (list.mUseAll)
                {
                    const int chance = getChanceNone(source, list);
                    if (static_cast<int>(random.below(100)) >= chance)
                        for (const LevelledEntry& entry : list.mEntries)
                            take(source, list, entry, level, random, selected, depth);
                }
                else if (const auto index = pickLevelledEntry(source, list, pickLevel, random))
                    take(source, list, list.mEntries[*index], level, random, selected, depth);
                for (ResolvedItem& item : selected)
                    item.mCount *= count;
            }
            for (const ResolvedItem& item : selected)
                addResolved(out, item);
        }
    }

    Random::Random(std::uint32_t seed)
        : mState(static_cast<std::uint64_t>(seed) * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull)
    {
    }

    std::uint32_t Random::next()
    {
        // splitmix64
        std::uint64_t z = (mState += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return static_cast<std::uint32_t>((z ^ (z >> 31)) >> 32);
    }

    std::uint32_t Random::below(std::uint32_t bound)
    {
        return bound == 0 ? 0 : next() % bound;
    }

    std::uint32_t mixSeed(std::uint32_t seed, std::uint32_t salt)
    {
        std::uint32_t value = seed ^ (salt * 0x9E3779B9u + 0x7F4A7C15u);
        value ^= value >> 16;
        value *= 0x85EBCA6Bu;
        value ^= value >> 13;
        value *= 0xC2B2AE35u;
        value ^= value >> 16;
        return value;
    }

    LevelledList makeLevelledList(const ESM4::LevelledItem& record)
    {
        LevelledList list;
        list.mId = record.mId;
        list.mChanceNone = static_cast<std::uint8_t>(record.mChanceNone);
        list.mChanceNoneGlobal = record.mChanceNoneGlobal;
        const std::uint8_t flags = record.mHasLvlItemFlags ? record.mLvlItemFlags : 0;
        list.mAllBelow = flags & 0x01;
        list.mEachInCount = flags & 0x02;
        list.mUseAll = flags & 0x04;
        for (std::size_t i = 0; i < record.mLvlObject.size(); ++i)
        {
            const ESM4::LVLO& object = record.mLvlObject[i];
            LevelledEntry entry;
            entry.mLevel = static_cast<std::uint16_t>(object.level);
            entry.mItem = ESM::FormId::fromUint32(object.item);
            entry.mCount = static_cast<std::uint16_t>(object.count);
            if (i < record.mLvlObjectData.size())
                entry.mData = record.mLvlObjectData[i];
            list.mEntries.push_back(entry);
        }
        std::stable_sort(list.mEntries.begin(), list.mEntries.end(),
            [](const LevelledEntry& a, const LevelledEntry& b) { return a.mLevel < b.mLevel; });
        return list;
    }

    int getChanceNone(const LevelledSource& source, const LevelledList& list)
    {
        if (!list.mChanceNoneGlobal.isZeroOrUnset())
            if (const std::optional<float> value = source.getGlobal(list.mChanceNoneGlobal))
                return std::clamp(static_cast<int>(*value), 0, 100);
        return std::clamp(list.mChanceNone, 0, 100);
    }

    std::optional<std::size_t> pickLevelledEntry(
        const LevelledSource& source, const LevelledList& list, int level, Random& random)
    {
        const int chance = getChanceNone(source, list);
        if (chance > 0 && static_cast<int>(random.below(100)) < chance)
            return std::nullopt;

        // The lowest level an entry may have. Without "all below" only the highest level at or
        // below the owner's counts, which is the same as asking for one at the owner's level and
        // settling for the highest below it.
        int lowest = level;
        if (list.mAllBelow)
        {
            const int difference = source.getLevelDifference();
            lowest = difference != 0 ? level - difference : -1;
        }

        // Entries are sorted by level. A run starts at each new level until one at or above the
        // lowest level is reached; from there every entry up to the owner's level belongs to it.
        // Entries of level 0 never start a run.
        std::optional<std::size_t> first;
        std::size_t choices = 0;
        int runLevel = 0;
        bool settled = false;
        for (std::size_t i = 0; i < list.mEntries.size(); ++i)
        {
            const int entryLevel = list.mEntries[i].mLevel;
            if (entryLevel > level)
                break;
            if (entryLevel > runLevel && !settled)
            {
                settled = entryLevel >= lowest;
                first = i;
                choices = 1;
                runLevel = entryLevel;
            }
            else
                ++choices;
        }
        if (!first)
            return std::nullopt;
        return *first + random.below(static_cast<std::uint32_t>(choices));
    }

    void resolveLevelledList(const LevelledSource& source, const LevelledList& list, int level, int count,
        Random& random, std::vector<ResolvedItem>& out)
    {
        resolve(source, list, level, count, random, out, 0);
    }

    void addResolved(std::vector<ResolvedItem>& items, const ResolvedItem& item)
    {
        if (item.mCount == 0 || item.mItem.isZeroOrUnset())
            return;
        for (ResolvedItem& existing : items)
            if (existing.mItem == item.mItem && existing.mList == item.mList
                && existing.mData.mOwner == item.mData.mOwner
                && existing.mData.mGlobalOrRank == item.mData.mGlobalOrRank
                && existing.mData.mCondition == item.mData.mCondition)
            {
                existing.mCount += item.mCount;
                return;
            }
        items.push_back(item);
    }

    void setCondition(std::vector<ResolvedItem>& items, float fraction)
    {
        const float clamped = std::clamp(fraction, 0.f, 1.f);
        for (ResolvedItem& item : items)
            item.mData.mCondition = clamped;
    }
}
