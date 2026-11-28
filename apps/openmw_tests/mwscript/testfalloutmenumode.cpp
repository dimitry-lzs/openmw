#include "apps/openmw/mwscript/falloutmenumode.hpp"

#include <gtest/gtest.h>

namespace
{
    using MWScript::FalloutMenuMode;

    TEST(FalloutMenuModeTest, gameModeWhileNoMenuIsOpen)
    {
        FalloutMenuMode mode;
        EXPECT_EQ(mode.update(std::nullopt), std::nullopt);
        EXPECT_EQ(mode.update(std::nullopt), std::nullopt);
    }

    TEST(FalloutMenuModeTest, menuModeWhileAMenuIsOpen)
    {
        FalloutMenuMode mode;
        EXPECT_EQ(mode.update(1001), 1001);
        EXPECT_EQ(mode.update(1001), 1001);
    }

    TEST(FalloutMenuModeTest, theFrameAMenuClosesOnStillSeesIt)
    {
        FalloutMenuMode mode;
        mode.update(1001);
        EXPECT_EQ(mode.update(std::nullopt), 1001);
        EXPECT_EQ(mode.update(std::nullopt), std::nullopt);
    }

    TEST(FalloutMenuModeTest, aMenuReplacingAnotherIsSeenAtOnce)
    {
        FalloutMenuMode mode;
        mode.update(1009);
        EXPECT_EQ(mode.update(1001), 1001);
    }

    TEST(FalloutMenuModeTest, blockWithoutNumberRunsUnderAnyMenu)
    {
        EXPECT_TRUE(FalloutMenuMode::blockRuns("", 1001));
        EXPECT_TRUE(FalloutMenuMode::blockRuns("", 0));
    }

    TEST(FalloutMenuModeTest, numberedBlockRunsOnlyUnderItsMenu)
    {
        EXPECT_TRUE(FalloutMenuMode::blockRuns("1001", 1001));
        EXPECT_FALSE(FalloutMenuMode::blockRuns("1001", 1009));
        EXPECT_FALSE(FalloutMenuMode::blockRuns("1036", 0));
    }

    TEST(FalloutMenuModeTest, malformedNumberNeverRuns)
    {
        EXPECT_FALSE(FalloutMenuMode::blockRuns("10x", 10));
        EXPECT_FALSE(FalloutMenuMode::blockRuns("player", 1001));
    }
}
