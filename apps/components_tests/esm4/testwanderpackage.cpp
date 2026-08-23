#include <components/esm4/loadpack.hpp>
#include <components/esm4/wanderpackage.hpp>

#include <gtest/gtest.h>

namespace ESM4
{
    namespace
    {
        AIPackage makePackage(std::int32_t type, std::int32_t radius)
        {
            AIPackage package;
            package.mData.type = type;
            package.mLocation.radius = radius;
            return package;
        }

        TEST(Esm4WanderPackageTest, shouldSelectFirstWanderOrSandboxWithPositiveRadius)
        {
            const AIPackage travel = makePackage(6, 500);
            const AIPackage sandbox = makePackage(AIPackage::Type_Sandbox, 768);
            const AIPackage wander = makePackage(AIPackage::Type_Wander, 128);

            const auto result = selectWanderPackage({ &travel, &sandbox, &wander });

            ASSERT_TRUE(result.has_value());
            EXPECT_EQ(result->mRadius, 768);
        }

        TEST(Esm4WanderPackageTest, shouldAcceptWanderType)
        {
            const AIPackage wander = makePackage(AIPackage::Type_Wander, 128);

            const auto result = selectWanderPackage({ &wander });

            ASSERT_TRUE(result.has_value());
            EXPECT_EQ(result->mRadius, 128);
        }

        TEST(Esm4WanderPackageTest, shouldCarrySandboxBehaviorFlags)
        {
            AIPackage sandbox = makePackage(AIPackage::Type_Sandbox, 512);
            sandbox.mTypeSpecificFlags = AIPackage::Sandbox_NoSleeping | AIPackage::Sandbox_NoWandering;

            const auto result = selectWanderPackage({ &sandbox });

            ASSERT_TRUE(result.has_value());
            EXPECT_EQ(result->mSandboxFlags, AIPackage::Sandbox_NoSleeping | AIPackage::Sandbox_NoWandering);
        }

        TEST(Esm4WanderPackageTest, shouldTreatInCellSandboxAsCellWide)
        {
            // FNV "In cell" sandboxes (PLDT type 1, e.g. the Prospector
            // Saloon patrons) carry radius 0 but cover the whole cell
            AIPackage sandbox = makePackage(AIPackage::Type_Sandbox, 0);
            sandbox.mLocation.type = 1;

            const auto result = selectWanderPackage({ &sandbox });

            ASSERT_TRUE(result.has_value());
            EXPECT_GT(result->mRadius, 0);
            EXPECT_TRUE(result->mIsSandbox);
        }

        TEST(Esm4WanderPackageTest, shouldStillSkipStationaryWanderAndNonCellSandbox)
        {
            AIPackage wander = makePackage(AIPackage::Type_Wander, 0);
            wander.mLocation.type = 1;
            AIPackage nearRef = makePackage(AIPackage::Type_Sandbox, 0);
            nearRef.mLocation.type = 0; // near reference: radius 0 means stationary

            EXPECT_FALSE(selectWanderPackage({ &wander, &nearRef }).has_value());
        }

        TEST(Esm4WanderPackageTest, shouldReportNoBehaviorRestrictionsForWanderType)
        {
            // wander packages have no sandbox behaviors; their type-specific
            // flags mean something else and must not leak through
            AIPackage wander = makePackage(AIPackage::Type_Wander, 128);
            wander.mTypeSpecificFlags = 0xffff;

            const auto result = selectWanderPackage({ &wander });

            ASSERT_TRUE(result.has_value());
            EXPECT_EQ(result->mSandboxFlags, 0);
        }

        TEST(Esm4WanderPackageTest, shouldSkipNonPositiveRadiusInFavorOfLaterPackage)
        {
            const AIPackage stationary = makePackage(AIPackage::Type_Wander, 0);
            const AIPackage sandbox = makePackage(AIPackage::Type_Sandbox, 1024);

            const auto result = selectWanderPackage({ &stationary, &sandbox });

            ASSERT_TRUE(result.has_value());
            EXPECT_EQ(result->mRadius, 1024);
        }

        TEST(Esm4WanderPackageTest, shouldReturnNulloptWithoutWanderLikePackages)
        {
            const AIPackage travel = makePackage(6, 500);
            const AIPackage sleep = makePackage(4, 256);

            EXPECT_FALSE(selectWanderPackage({ &travel, &sleep }).has_value());
        }

        TEST(Esm4WanderPackageTest, shouldReturnNulloptForEmptyList)
        {
            EXPECT_FALSE(selectWanderPackage({}).has_value());
        }

        TEST(Esm4WanderPackageTest, shouldIgnoreNullEntries)
        {
            const AIPackage wander = makePackage(AIPackage::Type_Wander, 300);

            const auto result = selectWanderPackage({ nullptr, &wander });

            ASSERT_TRUE(result.has_value());
            EXPECT_EQ(result->mRadius, 300);
        }
    }
}
