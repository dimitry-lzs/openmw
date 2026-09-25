#include <components/esm4/reference.hpp>

#include <gtest/gtest.h>

#include <osg/Quat>
#include <osg/Vec3f>

namespace ESM4
{
    namespace
    {
        // The volume outside the Prospector Saloon's front door, out of
        // FalloutNV.esm: REFR 0x172fc4, XPRM bounds (117.02, 79.78, 60.0),
        // type 1, at (-67751, 3518, 8455) with no rotation.
        constexpr float sBoundsX = 117.02351f;
        constexpr float sBoundsY = 79.77932f;
        constexpr float sBoundsZ = 60.f;

        Primitive box()
        {
            return Primitive{ osg::Vec3f(sBoundsX, sBoundsY, sBoundsZ), Primitive::Type_Box };
        }

        const osg::Vec3f sOrigin(-67751.414f, 3518.0205f, 8454.951f);
        const osg::Quat sNoRotation(0.f, 0.f, 0.f, 1.f);

        TEST(Esm4PrimitiveTest, shouldContainItsOwnOrigin)
        {
            EXPECT_TRUE(primitiveContains(box(), sOrigin, sNoRotation, sOrigin));
        }

        TEST(Esm4PrimitiveTest, shouldTreatTheBoundsAsHalfExtents)
        {
            // Every reference in the base game that carries XPRM carries XMBO
            // -- documented as bound half extents -- with bit-identical
            // floats, so the box reaches from -bounds to +bounds.
            const osg::Vec3f justInside = sOrigin + osg::Vec3f(sBoundsX - 1.f, 0.f, 0.f);
            const osg::Vec3f justOutside = sOrigin + osg::Vec3f(sBoundsX + 1.f, 0.f, 0.f);
            EXPECT_TRUE(primitiveContains(box(), sOrigin, sNoRotation, justInside));
            EXPECT_FALSE(primitiveContains(box(), sOrigin, sNoRotation, justOutside));
        }

        TEST(Esm4PrimitiveTest, shouldExcludeAPointPastEachFace)
        {
            for (int axis = 0; axis < 3; ++axis)
            {
                osg::Vec3f past;
                past[axis] = box().mBounds[axis] + 1.f;
                EXPECT_FALSE(primitiveContains(box(), sOrigin, sNoRotation, sOrigin + past)) << "axis " << axis;
                EXPECT_FALSE(primitiveContains(box(), sOrigin, sNoRotation, sOrigin - past)) << "axis " << axis;
            }
        }

        TEST(Esm4PrimitiveTest, shouldTurnTheBoxWithTheReference)
        {
            // A quarter turn about Z swaps which way the long side points:
            // 100 units along Y is outside an unrotated box whose Y half
            // extent is 79.8, and inside once the box has been turned.
            const osg::Quat quarterTurn(osg::PI_2f, osg::Vec3f(0.f, 0.f, 1.f));
            const osg::Vec3f alongY = sOrigin + osg::Vec3f(0.f, 100.f, 0.f);

            EXPECT_FALSE(primitiveContains(box(), sOrigin, sNoRotation, alongY));
            EXPECT_TRUE(primitiveContains(box(), sOrigin, quarterTurn, alongY));
        }

        TEST(Esm4PrimitiveTest, shouldReadASphereAsARadius)
        {
            const Primitive sphere{ osg::Vec3f(100.f, 100.f, 100.f), Primitive::Type_Sphere };
            EXPECT_TRUE(primitiveContains(sphere, sOrigin, sNoRotation, sOrigin + osg::Vec3f(99.f, 0.f, 0.f)));
            EXPECT_FALSE(primitiveContains(sphere, sOrigin, sNoRotation, sOrigin + osg::Vec3f(101.f, 0.f, 0.f)));
            // A sphere does not care which way the reference faces.
            const osg::Quat quarterTurn(osg::PI_2f, osg::Vec3f(0.f, 0.f, 1.f));
            EXPECT_TRUE(primitiveContains(sphere, sOrigin, quarterTurn, sOrigin + osg::Vec3f(0.f, 99.f, 0.f)));
        }

        TEST(Esm4PrimitiveTest, shouldContainNothingWhenTheTypeIsNotUnderstood)
        {
            // 3111 of the base game's 5677 primitives are type 3, and what
            // that type means is not yet known. It must not act as a box.
            const Primitive unknown{ osg::Vec3f(sBoundsX, sBoundsY, sBoundsZ), 3 };
            EXPECT_FALSE(primitiveContains(unknown, sOrigin, sNoRotation, sOrigin));
        }
    }
}
