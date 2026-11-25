#include <components/nif/extra.hpp>
#include <components/nif/node.hpp>
#include <components/nif/property.hpp>

#include <gtest/gtest.h>

#include "node.hpp"

namespace Nif
{
    namespace
    {
        struct RootFixture
        {
            NiStringExtraData mString;
            NiNode mNode;

            RootFixture(const std::string& name, const std::string& value)
            {
                Testing::init(mNode);
                mString.mRecordType = RC_NiStringExtraData;
                mString.mName = name;
                mString.mData = value;
                mNode.mExtraList.push_back(ExtraPtr(&mString));
            }
        };

        TEST(NifNodeTest, parentBoneNameIsTheValueOfThePrnString)
        {
            RootFixture fixture("Prn", "Bip01 Head");
            EXPECT_EQ(getParentBoneName(fixture.mNode), "Bip01 Head");
        }

        // The three values FalloutNV's mesh archive holds for a base map (2,225, 21 and 1 times). On each of the
        // 3,783 shapes that carry such a map beside a shader property, bits 12-13 are that property's clamp mode.
        TEST(NifTexturingPropertyTest, textureFlagsHoldTheClampModeInBits12And13)
        {
            NiTexturingProperty::Texture texture{};
            texture.setFlags(0x3200);
            EXPECT_EQ(texture.mClamp, 3u);
            EXPECT_TRUE(texture.wrapS());
            EXPECT_TRUE(texture.wrapT());
            texture.setFlags(0x0200);
            EXPECT_EQ(texture.mClamp, 0u);
            EXPECT_FALSE(texture.wrapS());
            EXPECT_FALSE(texture.wrapT());
            texture.setFlags(0x2200);
            EXPECT_EQ(texture.mClamp, 2u);
            EXPECT_TRUE(texture.wrapS());
            EXPECT_FALSE(texture.wrapT());
        }

        TEST(NifTexturingPropertyTest, textureFlagsHoldTheFilterModeInBits8To11)
        {
            NiTexturingProperty::Texture texture{};
            texture.setFlags(0x3200);
            EXPECT_EQ(texture.mFilter, 2u);
        }

        TEST(NifNodeTest, parentBoneNameIsEmptyWithoutAPrnString)
        {
            RootFixture other("UPB", "Bip01 Head");
            EXPECT_EQ(getParentBoneName(other.mNode), "");
            NiNode bare;
            Testing::init(bare);
            EXPECT_EQ(getParentBoneName(bare), "");
        }
    }
}
