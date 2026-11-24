#ifndef ESM4_LEVELLEDPICK_H
#define ESM4_LEVELLEDPICK_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace ESM4
{
    struct LVLO;

    /// The entries of a levelled list that an actor of the given level can come up with, as
    /// indices into the list: never one above the level; with @p allLevels every entry at or
    /// below it, otherwise only the entries of the highest such level.
    std::vector<std::size_t> eligibleLevelledEntries(std::span<const LVLO> entries, int level, bool allLevels);

    /// One eligible entry for the seed, or nothing when the list comes up empty: its chance of
    /// nothing (a percentage) wins, or no entry is eligible. The same seed always gives the same
    /// answer, so whatever is seeded by a reference keeps its pick across reloads.
    std::optional<std::size_t> pickLevelledEntry(
        std::span<const LVLO> entries, int level, bool allLevels, int chanceNone, std::uint32_t seed);

    /// Scrambles a seed with a salt. Reference ids in a cell are consecutive numbers and a nested
    /// list is resolved with its parent's seed; neither may lead to related picks.
    std::uint32_t mixLevelledSeed(std::uint32_t seed, std::uint32_t salt);
}

#endif
