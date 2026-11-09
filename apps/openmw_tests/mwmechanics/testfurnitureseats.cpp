#include "apps/openmw/mwmechanics/furnitureseats.hpp"

#include <gtest/gtest.h>

namespace
{
    using namespace testing;
    using MWMechanics::ActorFootprint;
    using MWMechanics::findFootprintOnPath;
    using MWMechanics::findOverlappingFootprint;

    ActorFootprint footprint(float x, float y, float z = 0.f, float radius = 16.f)
    {
        return ActorFootprint{ osg::Vec3f(x, y, z), radius, MWWorld::Ptr() };
    }

    // The Prospector Saloon case: GoodspringsSettler04Ref stands at
    // (-346, -91), 3 units from the entry marker of chair 0x20157e5 slot 0.
    TEST(MWMechanicsFurnitureSeatsTest, entryMarkerUnderAnActorIsOccupied)
    {
        const std::vector<ActorFootprint> others{ footprint(-345.6f, -90.9f, 3457.f) };
        EXPECT_EQ(findOverlappingFootprint(osg::Vec3f(-342.995f, -92.4765f, 3455.88f), 16.f, others), 0u);
    }

    TEST(MWMechanicsFurnitureSeatsTest, noActorsMeansNoOverlap)
    {
        EXPECT_FALSE(findOverlappingFootprint(osg::Vec3f(), 16.f, {}).has_value());
        EXPECT_FALSE(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(100.f, 0.f, 0.f), 16.f, {}).has_value());
    }

    TEST(MWMechanicsFurnitureSeatsTest, overlapIsTheSumOfBothRadii)
    {
        const std::vector<ActorFootprint> others{ footprint(31.9f, 0.f) };
        EXPECT_EQ(findOverlappingFootprint(osg::Vec3f(), 16.f, others), 0u);
        const std::vector<ActorFootprint> clear{ footprint(32.1f, 0.f) };
        EXPECT_FALSE(findOverlappingFootprint(osg::Vec3f(), 16.f, clear).has_value());
    }

    TEST(MWMechanicsFurnitureSeatsTest, actorOnAnotherFloorDoesNotCount)
    {
        const std::vector<ActorFootprint> others{ footprint(0.f, 0.f, 200.f) };
        EXPECT_FALSE(findOverlappingFootprint(osg::Vec3f(), 16.f, others).has_value());
        EXPECT_FALSE(
            findFootprintOnPath(osg::Vec3f(-50.f, 0.f, 0.f), osg::Vec3f(50.f, 0.f, 0.f), 16.f, others).has_value());
    }

    TEST(MWMechanicsFurnitureSeatsTest, overlapReportsTheFirstOccupant)
    {
        const std::vector<ActorFootprint> others{ footprint(100.f, 0.f), footprint(10.f, 0.f), footprint(5.f, 0.f) };
        EXPECT_EQ(findOverlappingFootprint(osg::Vec3f(), 16.f, others), 1u);
    }

    // Trudy's walk-up from the log: stalled at (-344, -49), 43 units short of
    // the marker, with the settler standing on it.
    TEST(MWMechanicsFurnitureSeatsTest, actorStandingOnTheWayIsOnThePath)
    {
        const std::vector<ActorFootprint> others{ footprint(-345.6f, -90.9f, 3457.f) };
        EXPECT_EQ(findFootprintOnPath(osg::Vec3f(-344.167f, -49.0527f, 3457.f),
                      osg::Vec3f(-342.995f, -92.4765f, 3455.88f), 16.f, others),
            0u);
    }

    TEST(MWMechanicsFurnitureSeatsTest, actorBesideThePathIsNotOnIt)
    {
        const std::vector<ActorFootprint> others{ footprint(50.f, 40.f) };
        EXPECT_FALSE(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(100.f, 0.f, 0.f), 16.f, others).has_value());
        const std::vector<ActorFootprint> grazing{ footprint(50.f, 31.f) };
        EXPECT_EQ(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(100.f, 0.f, 0.f), 16.f, grazing), 0u);
    }

    TEST(MWMechanicsFurnitureSeatsTest, actorBeyondTheDestinationIsNotOnThePath)
    {
        const std::vector<ActorFootprint> others{ footprint(140.f, 0.f) };
        EXPECT_FALSE(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(100.f, 0.f, 0.f), 16.f, others).has_value());
    }

    TEST(MWMechanicsFurnitureSeatsTest, actorBehindTheWalkerIsNotOnThePath)
    {
        const std::vector<ActorFootprint> others{ footprint(-40.f, 0.f) };
        EXPECT_FALSE(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(100.f, 0.f, 0.f), 16.f, others).has_value());
    }

    TEST(MWMechanicsFurnitureSeatsTest, touchingActorBlocksOnlyAWalkIntoThem)
    {
        const std::vector<ActorFootprint> others{ footprint(20.f, 0.f) };
        EXPECT_EQ(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(100.f, 0.f, 0.f), 16.f, others), 0u);
        EXPECT_FALSE(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(-100.f, 0.f, 0.f), 16.f, others).has_value());
    }

    TEST(MWMechanicsFurnitureSeatsTest, pathReportsTheNearestActorAlongTheWay)
    {
        const std::vector<ActorFootprint> others{ footprint(80.f, 0.f), footprint(40.f, 5.f) };
        EXPECT_EQ(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(100.f, 0.f, 0.f), 16.f, others), 1u);
    }

    TEST(MWMechanicsFurnitureSeatsTest, zeroLengthPathIsAnOverlapCheck)
    {
        const std::vector<ActorFootprint> others{ footprint(40.f, 0.f), footprint(0.f, 20.f) };
        // Standing still, nobody is walked into; overlap at the spot itself is
        // findOverlappingFootprint's question.
        EXPECT_FALSE(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(), 16.f, others).has_value());
    }
}
