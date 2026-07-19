#include <components/facegen/egmfile.hpp>

#include <osg/Array>
#include <osg/ref_ptr>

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

        // Builds a minimal EGM: vertexCount verts, one sym mode and one asym mode
        // with the given scales, deltas counting up from 1 (sym) / 10 (asym).
        std::string makeEgm(std::uint32_t vertexCount, float symScale, float asymScale)
        {
            std::string data = "FREGM002";
            append<std::uint32_t>(data, vertexCount);
            append<std::uint32_t>(data, 1); // sym modes
            append<std::uint32_t>(data, 1); // asym modes
            append<std::uint32_t>(data, 2001060901); // basis version
            data.append(40, '\0');
            append(data, symScale);
            for (std::uint32_t i = 0; i < vertexCount * 3; ++i)
                append<std::int16_t>(data, static_cast<std::int16_t>(i + 1));
            append(data, asymScale);
            for (std::uint32_t i = 0; i < vertexCount * 3; ++i)
                append<std::int16_t>(data, static_cast<std::int16_t>(10 * (i + 1)));
            return data;
        }

        TEST(FaceGenEgmFileTest, parsesHeaderAndAppliesWeightedDeltas)
        {
            std::istringstream stream(makeEgm(2, 0.5f, 2.f));
            const EgmFile file(stream);
            EXPECT_EQ(file.getVertexCount(), 2u);

            osg::ref_ptr<osg::Vec3Array> verts = new osg::Vec3Array(2);
            (*verts)[0] = osg::Vec3f(100.f, 100.f, 100.f);
            const float sym[1] = { 2.f };
            const float asym[1] = { 0.5f };
            file.applyDeltas(*verts, sym, asym);
            // sym: 2 * 0.5 * (1,2,3) = (1,2,3); asym: 0.5 * 2 * (10,20,30) = (10,20,30)
            EXPECT_EQ((*verts)[0], osg::Vec3f(111.f, 122.f, 133.f));
            // vertex 1: sym (4,5,6) + asym (40,50,60)
            EXPECT_EQ((*verts)[1], osg::Vec3f(44.f, 55.f, 66.f));
        }

        TEST(FaceGenEgmFileTest, appliesOnlyToArrayPrefix)
        {
            std::istringstream stream(makeEgm(2, 1.f, 1.f));
            const EgmFile file(stream);
            osg::ref_ptr<osg::Vec3Array> verts
                = new osg::Vec3Array(1); // fewer verts than the basis: extra deltas ignored
            (*verts)[0] = osg::Vec3f();
            const float sym[1] = { 1.f };
            file.applyDeltas(*verts, sym, {});
            EXPECT_EQ((*verts)[0], osg::Vec3f(1.f, 2.f, 3.f));
        }

        TEST(FaceGenEgmFileTest, zeroCoefficientsChangeNothing)
        {
            std::istringstream stream(makeEgm(1, 1.f, 1.f));
            const EgmFile file(stream);
            osg::ref_ptr<osg::Vec3Array> verts = new osg::Vec3Array(1);
            (*verts)[0] = osg::Vec3f(7.f, 8.f, 9.f);
            const float zero[1] = { 0.f };
            file.applyDeltas(*verts, zero, zero);
            EXPECT_EQ((*verts)[0], osg::Vec3f(7.f, 8.f, 9.f));
        }

        TEST(FaceGenEgmFileTest, toleratesMoreCoefficientsThanModes)
        {
            std::istringstream stream(makeEgm(1, 1.f, 1.f));
            const EgmFile file(stream);
            osg::ref_ptr<osg::Vec3Array> verts = new osg::Vec3Array(1);
            (*verts)[0] = osg::Vec3f();
            const float sym[3] = { 1.f, 5.f, 5.f }; // only the first pairs with a mode
            file.applyDeltas(*verts, sym, {});
            EXPECT_EQ((*verts)[0], osg::Vec3f(1.f, 2.f, 3.f));
        }

        TEST(FaceGenEgmFileTest, throwsOnBadMagic)
        {
            std::istringstream stream("NOTANEGM" + makeEgm(1, 1.f, 1.f).substr(8));
            EXPECT_THROW(EgmFile{ stream }, std::runtime_error);
        }

        TEST(FaceGenEgmFileTest, throwsOnTruncatedFile)
        {
            const std::string data = makeEgm(2, 1.f, 1.f);
            std::istringstream stream(data.substr(0, data.size() - 4));
            EXPECT_THROW(EgmFile{ stream }, std::runtime_error);
        }

        TEST(FaceGenEgmFileTest, throwsOnTruncatedHeader)
        {
            std::istringstream stream(makeEgm(1, 1.f, 1.f).substr(0, 20));
            EXPECT_THROW(EgmFile{ stream }, std::runtime_error);
        }

        TEST(FaceGenEgmFileTest, throwsOnImplausibleCounts)
        {
            // A corrupt header must not turn into a multi-gigabyte allocation.
            std::string data = makeEgm(1, 1.f, 1.f);
            const std::uint32_t hugeVerts = 0x7fffffff;
            data.replace(8, 4, reinterpret_cast<const char*>(&hugeVerts), 4);
            std::istringstream stream(data);
            EXPECT_THROW(EgmFile{ stream }, std::runtime_error);
        }

        TEST(FaceGenEgmFileTest, emptyCoefficientsChangeNothing)
        {
            std::istringstream stream(makeEgm(1, 1.f, 1.f));
            const EgmFile file(stream);
            osg::ref_ptr<osg::Vec3Array> verts = new osg::Vec3Array(1);
            (*verts)[0] = osg::Vec3f(1.f, 2.f, 3.f);
            file.applyDeltas(*verts, {}, {});
            EXPECT_EQ((*verts)[0], osg::Vec3f(1.f, 2.f, 3.f));
        }

        TEST(FaceGenEgmFileTest, appliesToEmptyArrayWithoutCrashing)
        {
            std::istringstream stream(makeEgm(2, 1.f, 1.f));
            const EgmFile file(stream);
            osg::ref_ptr<osg::Vec3Array> verts = new osg::Vec3Array;
            const float sym[1] = { 1.f };
            file.applyDeltas(*verts, sym, sym);
            EXPECT_TRUE(verts->empty());
        }

        TEST(FaceGenEgmFileTest, leavesVerticesBeyondBasisUntouched)
        {
            std::istringstream stream(makeEgm(1, 1.f, 1.f));
            const EgmFile file(stream);
            osg::ref_ptr<osg::Vec3Array> verts = new osg::Vec3Array(2); // more verts than the basis
            (*verts)[0] = osg::Vec3f();
            (*verts)[1] = osg::Vec3f(5.f, 5.f, 5.f);
            const float sym[1] = { 1.f };
            file.applyDeltas(*verts, sym, {});
            EXPECT_EQ((*verts)[0], osg::Vec3f(1.f, 2.f, 3.f));
            EXPECT_EQ((*verts)[1], osg::Vec3f(5.f, 5.f, 5.f));
        }

        TEST(FaceGenEgmFileTest, negativeCoefficientsSubtract)
        {
            std::istringstream stream(makeEgm(1, 1.f, 1.f));
            const EgmFile file(stream);
            osg::ref_ptr<osg::Vec3Array> verts = new osg::Vec3Array(1);
            (*verts)[0] = osg::Vec3f(10.f, 20.f, 30.f);
            const float sym[1] = { -1.f };
            file.applyDeltas(*verts, sym, {});
            EXPECT_EQ((*verts)[0], osg::Vec3f(9.f, 18.f, 27.f));
        }
    }
}
