#include <components/esm4/inventory.hpp>
#include <components/esm4/levelledpick.hpp>

#include <gtest/gtest.h>

#include <set>
#include <vector>

namespace ESM4
{
    namespace
    {
        LVLO entry(std::int16_t level, std::uint32_t item)
        {
            LVLO result{};
            result.level = level;
            result.item = item;
            result.count = 1;
            return result;
        }

        TEST(Esm4LevelledPickTest, emptyListHasNoEligibleEntries)
        {
            EXPECT_TRUE(eligibleLevelledEntries({}, 5, false).empty());
            EXPECT_TRUE(eligibleLevelledEntries({}, 5, true).empty());
        }

        TEST(Esm4LevelledPickTest, entriesAboveTheLevelAreNeverEligible)
        {
            const std::vector<LVLO> entries{ entry(6, 1), entry(10, 2) };

            EXPECT_TRUE(eligibleLevelledEntries(entries, 5, false).empty());
            EXPECT_TRUE(eligibleLevelledEntries(entries, 5, true).empty());
        }

        TEST(Esm4LevelledPickTest, onlyTheHighestLevelAtOrBelowIsEligibleByDefault)
        {
            const std::vector<LVLO> entries{ entry(1, 1), entry(4, 2), entry(4, 3), entry(8, 4), entry(2, 5) };

            EXPECT_EQ(eligibleLevelledEntries(entries, 5, false), (std::vector<std::size_t>{ 1, 2 }));
        }

        TEST(Esm4LevelledPickTest, everyEntryAtOrBelowIsEligibleWithAllLevels)
        {
            const std::vector<LVLO> entries{ entry(1, 1), entry(4, 2), entry(4, 3), entry(8, 4), entry(2, 5) };

            EXPECT_EQ(eligibleLevelledEntries(entries, 5, true), (std::vector<std::size_t>{ 0, 1, 2, 4 }));
        }

        TEST(Esm4LevelledPickTest, anEntryAtExactlyTheLevelIsEligible)
        {
            const std::vector<LVLO> entries{ entry(5, 1) };

            EXPECT_EQ(eligibleLevelledEntries(entries, 5, false), (std::vector<std::size_t>{ 0 }));
        }

        TEST(Esm4LevelledPickTest, pickFromAnEmptyListIsNothing)
        {
            EXPECT_FALSE(pickLevelledEntry({}, 5, true, 0, 1234).has_value());
        }

        TEST(Esm4LevelledPickTest, pickIsNothingWhenEveryEntryIsAboveTheLevel)
        {
            const std::vector<LVLO> entries{ entry(9, 1) };

            for (std::uint32_t seed = 0; seed < 50; ++seed)
                EXPECT_FALSE(pickLevelledEntry(entries, 5, true, 0, seed).has_value());
        }

        TEST(Esm4LevelledPickTest, aCertainChanceOfNothingAlwaysWins)
        {
            const std::vector<LVLO> entries{ entry(1, 1), entry(1, 2) };

            for (std::uint32_t seed = 0; seed < 200; ++seed)
                EXPECT_FALSE(pickLevelledEntry(entries, 5, true, 100, seed).has_value());
        }

        TEST(Esm4LevelledPickTest, noChanceOfNothingAlwaysPicksAnEligibleEntry)
        {
            const std::vector<LVLO> entries{ entry(1, 1), entry(9, 2), entry(1, 3) };

            for (std::uint32_t seed = 0; seed < 200; ++seed)
            {
                const auto picked = pickLevelledEntry(entries, 5, true, 0, seed);
                ASSERT_TRUE(picked.has_value());
                EXPECT_NE(*picked, 1u);
            }
        }

        TEST(Esm4LevelledPickTest, aNegativeChanceOfNothingCountsAsNone)
        {
            const std::vector<LVLO> entries{ entry(1, 1) };

            for (std::uint32_t seed = 0; seed < 50; ++seed)
                EXPECT_TRUE(pickLevelledEntry(entries, 5, true, -20, seed).has_value());
        }

        TEST(Esm4LevelledPickTest, theSameSeedGivesTheSamePick)
        {
            const std::vector<LVLO> entries{ entry(1, 1), entry(1, 2), entry(1, 3), entry(1, 4) };

            for (std::uint32_t seed : { 0u, 1u, 0x1058Eu, 0xFFFFFFFFu })
                EXPECT_EQ(pickLevelledEntry(entries, 5, true, 30, seed), pickLevelledEntry(entries, 5, true, 30, seed));
        }

        TEST(Esm4LevelledPickTest, neighbouringSeedsReachEveryEligibleEntry)
        {
            // Reference ids in one cell are consecutive numbers: they must not all get the same creature.
            const std::vector<LVLO> entries{ entry(1, 1), entry(1, 2), entry(1, 3), entry(1, 4), entry(1, 5) };

            std::set<std::size_t> seen;
            for (std::uint32_t seed = 0x00105880; seed < 0x00105880 + 64; ++seed)
                if (const auto picked = pickLevelledEntry(entries, 5, true, 0, seed))
                    seen.insert(*picked);

            EXPECT_EQ(seen.size(), entries.size());
        }

        TEST(Esm4LevelledPickTest, theChanceOfNothingIsRoughlyHonoured)
        {
            const std::vector<LVLO> entries{ entry(1, 1) };

            int nothing = 0;
            for (std::uint32_t seed = 0; seed < 2000; ++seed)
                if (!pickLevelledEntry(entries, 5, true, 25, seed).has_value())
                    ++nothing;

            EXPECT_GT(nothing, 400);
            EXPECT_LT(nothing, 600);
        }

        TEST(Esm4LevelledPickTest, mixingASeedWithDifferentSaltsGivesDifferentValues)
        {
            // A nested list must not repeat its parent's roll.
            EXPECT_NE(mixLevelledSeed(42, 1), mixLevelledSeed(42, 2));
            EXPECT_EQ(mixLevelledSeed(42, 1), mixLevelledSeed(42, 1));
        }
    }
}
