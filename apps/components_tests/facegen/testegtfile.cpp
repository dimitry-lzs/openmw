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

        osg::ref_ptr<osg::Image> makeBase(int size, std::uint8_t r, std::uint8_t g, std::uint8_t b)
        {
            osg::ref_ptr<osg::Image> image = new osg::Image;
            image->allocateImage(size, size, 1, GL_RGBA, GL_UNSIGNED_BYTE);
            for (int i = 0; i < size * size; ++i)
            {
                unsigned char* pixel = image->data() + i * 4;
                pixel[0] = r;
                pixel[1] = g;
                pixel[2] = b;
                pixel[3] = 255;
            }
            return image;
        }

        TEST(FaceGenEgtFileTest, appliesPlanarChannelDeltas)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            EXPECT_EQ(file.getRowCount(), 2u);
            EXPECT_EQ(file.getColumnCount(), 2u);
            const float sym[1] = { 2.f };
            // deltas: R +20, G -20, B +40 on every texel
            osg::ref_ptr<osg::Image> result = file.apply(*makeBase(2, 100, 100, 250), sym);
            ASSERT_NE(result, nullptr);
            ASSERT_EQ(result->s(), 2);
            const unsigned char* pixel = result->data();
            EXPECT_EQ(pixel[0], 120); // 100 + 20
            EXPECT_EQ(pixel[1], 80); // 100 - 20
            EXPECT_EQ(pixel[2], 255); // 250 + 40 clamped
            EXPECT_EQ(pixel[3], 255); // alpha preserved
        }

        TEST(FaceGenEgtFileTest, clampsBelowZero)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            const float sym[1] = { 3.f }; // G delta = -30
            osg::ref_ptr<osg::Image> result = file.apply(*makeBase(2, 0, 5, 0), sym);
            ASSERT_NE(result, nullptr);
            EXPECT_EQ(result->data()[1], 0); // 5 - 30 clamped
        }

        TEST(FaceGenEgtFileTest, bakesAtBaseResolution)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            const float sym[1] = { 1.f };
            osg::ref_ptr<osg::Image> result = file.apply(*makeBase(4, 100, 100, 100), sym);
            ASSERT_NE(result, nullptr);
            EXPECT_EQ(result->s(), 4);
            EXPECT_EQ(result->t(), 4);
            // Uniform delta field: every baked texel gets the same shift regardless of interpolation.
            for (int i = 0; i < 16; ++i)
                EXPECT_EQ(result->data()[i * 4], 110);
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

        TEST(FaceGenEgtFileTest, zeroCoefficientsReproduceBase)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            const float sym[1] = { 0.f };
            osg::ref_ptr<osg::Image> result = file.apply(*makeBase(2, 12, 34, 56), sym);
            ASSERT_NE(result, nullptr);
            const unsigned char* pixel = result->data();
            EXPECT_EQ(pixel[0], 12);
            EXPECT_EQ(pixel[1], 34);
            EXPECT_EQ(pixel[2], 56);
        }

        TEST(FaceGenEgtFileTest, emptyCoefficientsReproduceBase)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            osg::ref_ptr<osg::Image> result = file.apply(*makeBase(2, 7, 8, 9), {});
            ASSERT_NE(result, nullptr);
            EXPECT_EQ(result->data()[0], 7);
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
            const float sym[1] = { 1.f };
            osg::ref_ptr<osg::Image> result = file.apply(*makeBase(2, 100, 100, 100), sym);
            ASSERT_NE(result, nullptr);
            EXPECT_EQ(result->data()[0], 110); // sym-only: 100 + 10
        }

        TEST(FaceGenEgtFileTest, decodesDxt1BaseImages)
        {
            // One hand-encoded DXT1 block: c0 = pure red (0xf800), c1 = pure blue
            // (0x001f), c0 > c1 so the palette is [red, blue, 2/3red+1/3blue,
            // 1/3red+2/3blue]. Row 0 uses indices 0,1,2,3 then the rest index 0.
            osg::ref_ptr<osg::Image> base = new osg::Image;
            unsigned char* block = new unsigned char[8]{ 0x00, 0xf8, 0x1f, 0x00, 0b11100100, 0, 0, 0 };
            base->setImage(4, 4, 1, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, GL_UNSIGNED_BYTE,
                block, osg::Image::USE_NEW_DELETE);

            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            const float zero[1] = { 0.f }; // no tint: output must reproduce the decoded base
            osg::ref_ptr<osg::Image> result = file.apply(*base, zero);
            ASSERT_NE(result, nullptr);
            const unsigned char* p = result->data();
            EXPECT_EQ(p[0], 255); // texel 0: red
            EXPECT_EQ(p[2], 0);
            EXPECT_EQ(p[4], 0); // texel 1: blue
            EXPECT_EQ(p[6], 255);
            EXPECT_EQ(p[8], 170); // texel 2: 2/3 red
            EXPECT_EQ(p[10], 85);
            EXPECT_EQ(p[12], 85); // texel 3: 1/3 red
            EXPECT_EQ(p[14], 170);
            EXPECT_EQ(p[3], 255); // opaque alpha throughout
        }

        TEST(FaceGenEgtFileTest, baseSmallerThanBasisWorks)
        {
            std::istringstream stream(makeEgt(1.f));
            const EgtFile file(stream);
            const float sym[1] = { 1.f };
            osg::ref_ptr<osg::Image> result = file.apply(*makeBase(1, 100, 100, 100), sym);
            ASSERT_NE(result, nullptr);
            EXPECT_EQ(result->s(), 1);
            EXPECT_EQ(result->data()[0], 110);
        }
    }
}
