#include "levelledpick.hpp"

#include <algorithm>
#include <limits>

#include "inventory.hpp"

namespace ESM4
{
    std::vector<std::size_t> eligibleLevelledEntries(std::span<const LVLO> entries, int level, bool allLevels)
    {
        int highest = std::numeric_limits<int>::min();
        for (const LVLO& entry : entries)
            if (entry.level <= level)
                highest = std::max<int>(highest, entry.level);

        std::vector<std::size_t> result;
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            const int entryLevel = entries[i].level;
            if (entryLevel <= level && (allLevels || entryLevel == highest))
                result.push_back(i);
        }
        return result;
    }

    std::uint32_t mixLevelledSeed(std::uint32_t seed, std::uint32_t salt)
    {
        // The finalizer of MurmurHash3: every input bit affects every output bit.
        std::uint32_t value = seed ^ (salt * 0x9E3779B9u);
        value ^= value >> 16;
        value *= 0x85EBCA6Bu;
        value ^= value >> 13;
        value *= 0xC2B2AE35u;
        value ^= value >> 16;
        return value;
    }

    std::optional<std::size_t> pickLevelledEntry(
        std::span<const LVLO> entries, int level, bool allLevels, int chanceNone, std::uint32_t seed)
    {
        const std::vector<std::size_t> eligible = eligibleLevelledEntries(entries, level, allLevels);
        if (eligible.empty())
            return std::nullopt;
        if (static_cast<int>(mixLevelledSeed(seed, 1) % 100) < chanceNone)
            return std::nullopt;
        return eligible[mixLevelledSeed(seed, 2) % eligible.size()];
    }
}
