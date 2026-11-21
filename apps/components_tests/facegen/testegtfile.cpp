#include <components/facegen/egtfile.hpp>

#include <osg/Image>

#include <gtest/gtest.h>

#include <cstdint>
#include <sstream>
#include <string>

namespace FaceGen
{
    namespace
    {
        template <class T>
        void append(std::string& data, T value)
        {
            data.append(reinterpret_cast<const char*>(&value), sizeof(T));
        }

        // 2x2 EGT with one sym mode: R plane all +10, G plane all -10, B plane all +20.
        std::string makeEgt(float scale)
        {
            std::string data = "FREGT003";
            append<std::uint32_t>(data, 2); // rows
            append<std::uint32_t>(data, 2); // cols
            append<std::uint32_t>(data, 1); // sym modes
            append<std::uint32_t>(data, 0); // asym modes
            append<std::uint32_t>(data, 81); // basis version
            data.append(36, '\0');
            append(data, scale);
            for (int i = 0; i < 4; ++i)
                append<std::int8_t>(data, 10);
            for (int i = 0; i < 4; ++i)
                append<std::int8_t>(data, -10);
            for (int i = 0; i < 4; ++i)
                append<std::int8_t>(data, 20);
            return data;
        }

        // 2 rows x 1 column, one sym mode whose red plane differs per row: +40 in
        // the first stored row, -40 in the second. Green and blue are zero.
        std::string makeTwoRowEgt()
        {
            std::string data = "FREGT003";
            append<std::uint32_t>(data, 2); // rows
            append<std::uint32_t>(data, 1); // cols
            append<std::uint32_t>(data, 1); // sym modes
            append<std::uint32_t>(data, 0); // asym modes
            append<std::uint32_t>(data, 81); // basis version
            data.append(36, '\0');
            append(data, 1.f);
            append<std::int8_t>(data, 40);
            append<std::int8_t>(data, -40);
            data.append(4, '\0');
            return data;
        }

        TEST(FaceGenEgtFileTest, encodesOffsetsAroundMidGreyAtHalfAmplitude)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            EXPECT_EQ(file.getRowCount(), 2u);
            EXPECT_EQ(file.getColumnCount(), 2u);
            const float sym[1] = { 2.f };
            // offsets: R +20, G -20, B +40 on every texel
            osg::ref_ptr<osg::Image> map = file.createFaceGenMap(sym);
            ASSERT_NE(map, nullptr);
            ASSERT_EQ(map->s(), 2);
            ASSERT_EQ(map->t(), 2);
            for (int i = 0; i < 4; ++i)
            {
                const unsigned char* pixel = map->data() + i * 4;
                EXPECT_EQ(pixel[0], 138); // 128 + 20 / 2
                EXPECT_EQ(pixel[1], 118); // 128 - 20 / 2
                EXPECT_EQ(pixel[2], 148); // 128 + 40 / 2
                EXPECT_EQ(pixel[3], 255);
            }
        }

        TEST(FaceGenEgtFileTest, scalesOffsetsByTheModeScale)
        {
            std::istringstream stream(makeEgt(0.5f));
            const EgtFile file(stream);
            const float sym[1] = { 4.f };
            // 4 * 0.5 * (+10, -10, +20) = (+20, -20, +40)
            osg::ref_ptr<osg::Image> map = file.createFaceGenMap(sym);
            ASSERT_NE(map, nullptr);
            EXPECT_EQ(map->data()[0], 138);
            EXPECT_EQ(map->data()[1], 118);
            EXPECT_EQ(map->data()[2], 148);
        }

        TEST(FaceGenEgtFileTest, clampsOffsetsBeyondTheEncodableRange)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            const float sym[1] = { 30.f }; // R +300, G -300, B +600
            osg::ref_ptr<osg::Image> map = file.createFaceGenMap(sym);
            ASSERT_NE(map, nullptr);
            EXPECT_EQ(map->data()[0], 255);
            EXPECT_EQ(map->data()[1], 0);
            EXPECT_EQ(map->data()[2], 255);
        }

        TEST(FaceGenEgtFileTest, storesTheBasisBottomRowFirst)
        {
            std::istringstream stream(makeTwoRowEgt());
            const EgtFile file(stream);
            const float sym[1] = { 1.f };
            osg::ref_ptr<osg::Image> map = file.createFaceGenMap(sym);
            ASSERT_NE(map, nullptr);
            ASSERT_EQ(map->s(), 1);
            ASSERT_EQ(map->t(), 2);
            // The basis grid is bottom-up and a DDS top-down: the first stored
            // row (+40) lands in the image's last row.
            EXPECT_EQ(map->data(0, 0)[0], 108); // 128 - 40 / 2
            EXPECT_EQ(map->data(0, 1)[0], 148); // 128 + 40 / 2
        }

        TEST(FaceGenEgtFileTest, throwsOnBadMagic)
        {
            std::istringstream stream("NOTANEGT" + makeEgt(1.f).substr(8));
            EXPECT_THROW(EgtFile{ stream }, std::runtime_error);
        }

        TEST(FaceGenEgtFileTest, throwsOnTruncatedFile)
        {
            const std::string data = makeEgt(1.f);
            std::istringstream stream(data.substr(0, data.size() - 2));
            EXPECT_THROW(EgtFile{ stream }, std::runtime_error);
        }

        TEST(FaceGenEgtFileTest, throwsOnImplausibleDimensions)
        {
            std::string data = makeEgt(1.f);
            const std::uint32_t hugeRows = 0x40000000;
            data.replace(8, 4, reinterpret_cast<const char*>(&hugeRows), 4);
            std::istringstream stream(data);
            EXPECT_THROW(EgtFile{ stream }, std::runtime_error);
        }

        TEST(FaceGenEgtFileTest, zeroCoefficientsGiveTheNeutralMap)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            const float sym[1] = { 0.f };
            osg::ref_ptr<osg::Image> map = file.createFaceGenMap(sym);
            ASSERT_NE(map, nullptr);
            const unsigned char* pixel = map->data();
            EXPECT_EQ(pixel[0], 128);
            EXPECT_EQ(pixel[1], 128);
            EXPECT_EQ(pixel[2], 128);
        }

        TEST(FaceGenEgtFileTest, emptyCoefficientsGiveTheNeutralMap)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            osg::ref_ptr<osg::Image> map = file.createFaceGenMap({});
            ASSERT_NE(map, nullptr);
            EXPECT_EQ(map->data()[0], 128);
        }

        TEST(FaceGenEgtFileTest, ignoresCoefficientsBeyondTheModeCount)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            const float sym[3] = { 2.f, 100.f, -100.f };
            osg::ref_ptr<osg::Image> map = file.createFaceGenMap(sym);
            ASSERT_NE(map, nullptr);
            EXPECT_EQ(map->data()[0], 138);
        }

        TEST(FaceGenEgtFileTest, skipsAsymmetricModes)
        {
            // A file with a trailing asym mode must parse and only apply sym modes.
            std::string data = makeEgt(1.f);
            const std::uint32_t one = 1;
            data.replace(20, 4, reinterpret_cast<const char*>(&one), 4); // asym count
            const float scale = 1.f;
            data.append(reinterpret_cast<const char*>(&scale), 4);
            data.append(12, '\x7f'); // large asym deltas that must NOT be applied
            std::istringstream stream(data);
            const EgtFile file(stream);
            const float sym[1] = { 2.f };
            osg::ref_ptr<osg::Image> map = file.createFaceGenMap(sym);
            ASSERT_NE(map, nullptr);
            EXPECT_EQ(map->data()[0], 138); // sym-only: 128 + 20 / 2
        }
    }
}
