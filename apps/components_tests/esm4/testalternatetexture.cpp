#include <components/esm4/alternatetexture.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace ESM4
{
    namespace
    {
        template <class T>
        void append(std::string& data, T value)
        {
            data.append(reinterpret_cast<const char*>(&value), sizeof(T));
        }

        void appendEntry(std::string& data, std::string_view shape, std::uint32_t textureSet, std::int32_t index)
        {
            append<std::uint32_t>(data, static_cast<std::uint32_t>(shape.size()));
            data.append(shape);
            append(data, textureSet);
            append(data, index);
        }

        // HDPT 0x000bcbf0 BeardGoateeCircle in FalloutNV.esm, as stored.
        std::string makeGoateeCircle()
        {
            std::string data;
            append<std::uint32_t>(data, 1);
            appendEntry(data, "BeardGoatee:0", 0x0009f927, 0);
            return data;
        }

        TEST(Esm4AlternateTextureTest, decodesTheShapeNameTheTextureSetAndTheIndex)
        {
            const std::string data = makeGoateeCircle();
            const std::vector<AlternateTexture> result = decodeAlternateTextures(data);
            ASSERT_EQ(result.size(), 1u);
            EXPECT_EQ(result[0].mShapeName, "BeardGoatee:0");
            EXPECT_EQ(result[0].mTextureSet, 0x0009f927u);
            EXPECT_EQ(result[0].mIndex, 0);
        }

        TEST(Esm4AlternateTextureTest, decodesSeveralEntries)
        {
            std::string data;
            append<std::uint32_t>(data, 2);
            appendEntry(data, "Hat", 0x11, 3);
            appendEntry(data, "", 0x22, -1);
            const std::vector<AlternateTexture> result = decodeAlternateTextures(data);
            ASSERT_EQ(result.size(), 2u);
            EXPECT_EQ(result[0].mShapeName, "Hat");
            EXPECT_EQ(result[0].mIndex, 3);
            EXPECT_EQ(result[1].mShapeName, "");
            EXPECT_EQ(result[1].mTextureSet, 0x22u);
            EXPECT_EQ(result[1].mIndex, -1);
        }

        TEST(Esm4AlternateTextureTest, anEmptyListIsEmpty)
        {
            std::string data;
            append<std::uint32_t>(data, 0);
            EXPECT_TRUE(decodeAlternateTextures(data).empty());
            EXPECT_TRUE(decodeAlternateTextures({}).empty());
        }

        TEST(Esm4AlternateTextureTest, truncatedDataGivesNothingRatherThanHalfAList)
        {
            const std::string data = makeGoateeCircle();
            for (std::size_t size = 0; size < data.size(); ++size)
                EXPECT_TRUE(decodeAlternateTextures(std::string_view(data).substr(0, size)).empty()) << size;
        }

        TEST(Esm4AlternateTextureTest, trailingBytesMeanItIsNotThisFormat)
        {
            std::string data = makeGoateeCircle();
            data.push_back('\0');
            EXPECT_TRUE(decodeAlternateTextures(data).empty());
        }

        TEST(Esm4AlternateTextureTest, aLoneFormIdIsNotAList)
        {
            // FO4 stores a material swap form id under the same subrecord name.
            std::string data;
            append<std::uint32_t>(data, 0x00012345);
            EXPECT_TRUE(decodeAlternateTextures(data).empty());
        }

        TEST(Esm4AlternateTextureTest, anImplausibleCountOrLengthIsRejectedBeforeAllocating)
        {
            std::string data;
            append<std::uint32_t>(data, 0xffffffff);
            data.append(24, '\0');
            EXPECT_TRUE(decodeAlternateTextures(data).empty());

            std::string longName;
            append<std::uint32_t>(longName, 1);
            append<std::uint32_t>(longName, 0xfffffff0);
            longName.append(16, 'a');
            EXPECT_TRUE(decodeAlternateTextures(longName).empty());
        }
    }
}
