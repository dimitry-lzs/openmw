#include <components/nif/extra.hpp>
#include <components/nif/node.hpp>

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
