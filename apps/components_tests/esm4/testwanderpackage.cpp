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
