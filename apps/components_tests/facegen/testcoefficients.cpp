#include <components/facegen/coefficients.hpp>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <vector>

namespace FaceGen
{
    namespace
    {
        using testing::ElementsAre;
        using testing::IsEmpty;

        TEST(FaceGenCoefficientsTest, addsTheRaceFaceToTheNpcOffsets)
        {
            const std::vector<float> race{ -3.f, 2.5f, 0.f };
            const std::vector<float> npc{ 1.f, -0.5f, 4.f };
            EXPECT_THAT(combineCoefficients(race, npc), ElementsAre(-2.f, 2.f, 4.f));
        }

        TEST(FaceGenCoefficientsTest, anNpcWithoutCoefficientsWearsTheRaceFace)
        {
            const std::vector<float> race{ -3.f, 2.5f };
            EXPECT_THAT(combineCoefficients(race, {}), ElementsAre(-3.f, 2.5f));
        }

        TEST(FaceGenCoefficientsTest, aRaceWithoutCoefficientsLeavesTheNpcOffsets)
        {
            const std::vector<float> npc{ 1.f, -0.5f };
            EXPECT_THAT(combineCoefficients({}, npc), ElementsAre(1.f, -0.5f));
        }

        TEST(FaceGenCoefficientsTest, theShorterSideCountsAsZeroBeyondItsEnd)
        {
            const std::vector<float> race{ 1.f };
            const std::vector<float> npc{ 2.f, 3.f, 4.f };
            EXPECT_THAT(combineCoefficients(race, npc), ElementsAre(3.f, 3.f, 4.f));
            EXPECT_THAT(combineCoefficients(npc, race), ElementsAre(3.f, 3.f, 4.f));
        }

        TEST(FaceGenCoefficientsTest, nothingGivesNothing)
        {
            EXPECT_THAT(combineCoefficients({}, {}), IsEmpty());
        }

        TEST(FaceGenCoefficientsTest, theTextureBasisIsReadUpToItsThirtiethModeOnly)
        {
            // What a record holds: 50 values, the last 20 of them never read by
            // the game and often far out of range.
            std::vector<float> race(50, 1.f);
            std::vector<float> npc(50, 0.5f);
            npc[34] = -11.5f;
            const std::vector<float> combined = combineTextureCoefficients(race, npc);
            ASSERT_EQ(combined.size(), sTextureModeCount);
            EXPECT_FLOAT_EQ(combined.front(), 1.5f);
            EXPECT_FLOAT_EQ(combined.back(), 1.5f);
        }

        TEST(FaceGenCoefficientsTest, theShapeBasisKeepsEveryMode)
        {
            const std::vector<float> race(50, 1.f);
            const std::vector<float> npc(50, 0.5f);
            EXPECT_EQ(combineCoefficients(race, npc).size(), 50u);
        }

        TEST(FaceGenCoefficientsTest, aShortTextureRecordIsNotPadded)
        {
            const std::vector<float> race{ 1.f, 2.f };
            const std::vector<float> npc{ 3.f };
            EXPECT_THAT(combineTextureCoefficients(race, npc), ElementsAre(4.f, 2.f));
            EXPECT_THAT(combineTextureCoefficients({}, {}), IsEmpty());
        }
    }
}
