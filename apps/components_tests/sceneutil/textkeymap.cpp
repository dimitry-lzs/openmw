#include <components/sceneutil/textkeymap.hpp>

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

namespace SceneUtil
{
    namespace
    {
        std::vector<std::pair<float, std::string>> toVector(const TextKeyMap& keys)
        {
            return { keys.begin(), keys.end() };
        }

        TEST(SceneUtilRenameTextKeyGroupsTest, shouldRenameMatchingGroupsAndKeepTimes)
        {
            TextKeyMap keys;
            keys.emplace(0.f, "forward: start");
            keys.emplace(0.4f, "soundgen: left");
            keys.emplace(1.2f, "forward: stop");

            const TextKeyMap result
                = renameTextKeyGroups(keys, std::map<std::string, std::string, std::less<>>{ { "forward", "walkforward" } });

            const std::vector<std::pair<float, std::string>> expected{
                { 0.f, "walkforward: start" },
                { 0.4f, "soundgen: left" },
                { 1.2f, "walkforward: stop" },
            };
            EXPECT_EQ(toVector(result), expected);
            EXPECT_TRUE(result.hasGroupStart("walkforward"));
            EXPECT_FALSE(result.hasGroupStart("forward"));
            EXPECT_TRUE(result.hasGroupStart("soundgen"));
        }

        TEST(SceneUtilRenameTextKeyGroupsTest, shouldCopyUnchangedForEmptyRenameMap)
        {
            TextKeyMap keys;
            keys.emplace(0.f, "idle: start");
            keys.emplace(1.f, "idle: stop");

            const TextKeyMap result = renameTextKeyGroups(keys, {});

            EXPECT_EQ(toVector(result), toVector(keys));
        }

        TEST(SceneUtilRenameTextKeyGroupsTest, shouldKeepKeysWithoutGroupSeparator)
        {
            TextKeyMap keys;
            keys.emplace(0.5f, "loose note");

            const TextKeyMap result
                = renameTextKeyGroups(keys, std::map<std::string, std::string, std::less<>>{ { "loose", "other" } });

            const std::vector<std::pair<float, std::string>> expected{ { 0.5f, "loose note" } };
            EXPECT_EQ(toVector(result), expected);
        }
    }
}
