#ifndef OPENMW_COMPONENTS_FALLOUTINV_LEVELLEDLIST_H
#define OPENMW_COMPONENTS_FALLOUTINV_LEVELLEDLIST_H

#include <cstdint>
#include <optional>
#include <vector>

#include <components/esm/formid.hpp>
#include <components/esm4/inventory.hpp>

namespace ESM4
{
    struct LevelledItem;
}

namespace FalloutInv
{
    /// The random numbers a levelled pick draws. Deterministic for a seed, so whatever is seeded by
    /// a reference comes out the same on every run.
    class Random
    {
    public:
        explicit Random(std::uint32_t seed);

        std::uint32_t next();
        /// Uniform in [0, bound); 0 when @p bound is 0.
        std::uint32_t below(std::uint32_t bound);

    private:
        std::uint64_t mState;
    };

    /// Scrambles @p seed with @p salt (a reference id with a counter, say) so that consecutive
    /// numbers do not give related draws.
    std::uint32_t mixSeed(std::uint32_t seed, std::uint32_t salt);

    struct LevelledEntry
    {
        int mLevel = 1;
        ESM::FormId mItem;
        int mCount = 1;
        ESM4::ItemStackData mData;
    };

    /// A levelled item list as the game keeps it in memory: entries sorted by level, entries of one
    /// level in file order.
    struct LevelledList
    {
        ESM::FormId mId;
        std::vector<LevelledEntry> mEntries;
        int mChanceNone = 0;
        ESM::FormId mChanceNoneGlobal;
        /// LVLF 1: every entry at or below the level, not only those of the highest such level.
        bool mAllBelow = false;
        /// LVLF 2: a count of n is n separate picks, not one pick n times over.
        bool mEachInCount = false;
        /// LVLF 4: every entry, once the chance of nothing has been passed.
        bool mUseAll = false;
    };

    LevelledList makeLevelledList(const ESM4::LevelledItem& record);

    /// What a resolution needs to know about the world.
    class LevelledSource
    {
    public:
        virtual ~LevelledSource() = default;
        /// The list @p id names, or null when it is not a levelled item list.
        virtual const LevelledList* findList(ESM::FormId id) const = 0;
        virtual std::optional<float> getGlobal(ESM::FormId id) const = 0;
        /// Can @p id be carried? (Not a list, and a record the game knows.)
        virtual bool isItem(ESM::FormId id) const = 0;
        /// iLevItemLevelDifferenceMax: with "all below", how far under the level an entry may be.
        /// 0 (the game's value) is no limit.
        virtual int getLevelDifference() const { return 0; }
    };

    /// One stack a resolution produced.
    struct ResolvedItem
    {
        ESM::FormId mItem;
        int mCount = 0;
        ESM4::ItemStackData mData;
        /// The innermost list it was picked from.
        ESM::FormId mList;
    };

    /// The chance of nothing, in percent: the global's value when the list names one that exists.
    int getChanceNone(const LevelledSource& source, const LevelledList& list);

    /// One entry of @p list for @p level, not looking into nested lists: nothing when the chance of
    /// nothing comes up or no entry is eligible. Without "all below" the eligible entries are those of
    /// the highest level at or below @p level; with it, every entry at or below it (down to the level
    /// difference, when the source sets one). @return an index into list.mEntries.
    std::optional<std::size_t> pickLevelledEntry(
        const LevelledSource& source, const LevelledList& list, int level, Random& random);

    /// Resolves @p count of @p list for an owner of @p level into @p out, nested lists included,
    /// stacks of the same item and data merged.
    void resolveLevelledList(const LevelledSource& source, const LevelledList& list, int level, int count,
        Random& random, std::vector<ResolvedItem>& out);

    /// Adds a stack to @p items, merged into one of the same item, data and list.
    void addResolved(std::vector<ResolvedItem>& items, const ResolvedItem& item);

    /// The health of every stack set to @p fraction (clamped to [0, 1]).
    void setCondition(std::vector<ResolvedItem>& items, float fraction);
}

#endif
