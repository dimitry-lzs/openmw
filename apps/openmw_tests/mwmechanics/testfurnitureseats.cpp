#include "apps/openmw/mwmechanics/furnitureseats.hpp"

#include <gtest/gtest.h>

namespace
{
    using namespace testing;
    using MWMechanics::ActorFootprint;
    using MWMechanics::actorFrameToWorld;
    using MWMechanics::chooseWayOff;
    using MWMechanics::findFootprintOnPath;
    using MWMechanics::findOverlappingFootprint;
    using MWMechanics::followEnterTrack;
    using MWMechanics::sweptSphereTravel;
    using MWMechanics::WayOff;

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

    void expectNear(const osg::Vec3f& actual, const osg::Vec3f& expected, float tolerance = 1e-3f)
    {
        EXPECT_NEAR(actual.x(), expected.x(), tolerance);
        EXPECT_NEAR(actual.y(), expected.y(), tolerance);
        EXPECT_NEAR(actual.z(), expected.z(), tolerance);
    }

    // Headings run clockwise from +Y, the way actor rotations do.
    TEST(MWMechanicsFurnitureSeatsTest, actorFrameIsWorldFrameAtHeadingZero)
    {
        expectNear(actorFrameToWorld(osg::Vec3f(3.f, 5.f, 7.f), 0.f), osg::Vec3f(3.f, 5.f, 7.f));
    }

    TEST(MWMechanicsFurnitureSeatsTest, actorFacingEastHasAheadOnXAndItsRightOnMinusY)
    {
        expectNear(actorFrameToWorld(osg::Vec3f(0.f, 10.f, 0.f), osg::PI_2f), osg::Vec3f(10.f, 0.f, 0.f));
        expectNear(actorFrameToWorld(osg::Vec3f(10.f, 0.f, 0.f), osg::PI_2f), osg::Vec3f(0.f, -10.f, 0.f));
    }

    TEST(MWMechanicsFurnitureSeatsTest, actorFrameKeepsHeightAndLength)
    {
        const osg::Vec3f world = actorFrameToWorld(osg::Vec3f(-18.95f, 47.2f, 4.f), 2.1f);
        EXPECT_NEAR(world.z(), 4.f, 1e-4f);
        EXPECT_NEAR(world.length(), osg::Vec3f(-18.95f, 47.2f, 4.f).length(), 1e-3f);
    }

    // An actor that started the enter animation exactly on the marker is on
    // the animation's own track from the first frame to the last.
    TEST(MWMechanicsFurnitureSeatsTest, enterTrackFromTheMarkerIsTheTrack)
    {
        const osg::Vec3f entry(100.f, 200.f, 30.f);
        const osg::Vec3f travel(-5.f, 20.f, 0.f);
        for (const float completion : { 0.f, 0.1f, 0.4f, 0.9f, 1.f })
            expectNear(followEnterTrack(entry, entry, travel, completion), entry + travel);
    }

    // One that started a little off it begins where it stands, is on the
    // track before the body lowers, and so ends on the seat itself.
    TEST(MWMechanicsFurnitureSeatsTest, enterTrackTakesUpAStartOffTheMarker)
    {
        const osg::Vec3f entry(100.f, 200.f, 30.f);
        const osg::Vec3f start(112.f, 191.f, 31.f);
        const osg::Vec3f whole(0.f, 55.f, 0.f);
        expectNear(followEnterTrack(start, entry, osg::Vec3f(), 0.f), start);
        expectNear(followEnterTrack(start, entry, whole * 0.4f, 0.4f), entry + whole * 0.4f);
        expectNear(followEnterTrack(start, entry, whole, 1.f), entry + whole);
    }

    TEST(MWMechanicsFurnitureSeatsTest, enterTrackClosesTheGapWithoutOvershooting)
    {
        const osg::Vec3f entry(0.f, 0.f, 0.f);
        const osg::Vec3f start(30.f, 0.f, 0.f);
        float previous = 30.f;
        for (int i = 1; i <= 20; ++i)
        {
            const float completion = static_cast<float>(i) / 20.f;
            const float off = followEnterTrack(start, entry, osg::Vec3f(), completion).x();
            EXPECT_LE(off, previous);
            EXPECT_GE(off, 0.f);
            previous = off;
        }
        EXPECT_EQ(previous, 0.f);
    }

    // Completion is the animation's; out-of-range values must not fling the
    // body past either end.
    TEST(MWMechanicsFurnitureSeatsTest, enterTrackClampsCompletion)
    {
        const osg::Vec3f entry(0.f, 0.f, 0.f);
        const osg::Vec3f start(30.f, 0.f, 0.f);
        expectNear(followEnterTrack(start, entry, osg::Vec3f(), -1.f), start);
        expectNear(followEnterTrack(start, entry, osg::Vec3f(), 5.f), entry);
    }

    // The walk up to a marker stops where the body would touch what stands
    // beyond it, which takes knowing how far the swept body got.
    TEST(MWMechanicsFurnitureSeatsTest, sweptSphereStopsARadiusShortOfAHeadOnContact)
    {
        const osg::Vec3f from(10.f, 0.f, 5.f);
        const osg::Vec3f ahead(0.f, 1.f, 0.f);
        EXPECT_NEAR(sweptSphereTravel(from, ahead, 20.f, osg::Vec3f(10.f, 50.f, 5.f)), 30.f, 1e-4f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, sweptSphereGetsFurtherPastAGlancingContact)
    {
        const osg::Vec3f from(0.f, 0.f, 0.f);
        const osg::Vec3f ahead(0.f, 1.f, 0.f);
        // touched 12 to the side and 50 on: the centre is 16 short of that (12-16-20 triangle)
        EXPECT_NEAR(sweptSphereTravel(from, ahead, 20.f, osg::Vec3f(12.f, 50.f, 0.f)), 34.f, 1e-4f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, sweptSphereAlreadyInTouchTravelsNothing)
    {
        const osg::Vec3f from(0.f, 0.f, 0.f);
        const osg::Vec3f ahead(0.f, 1.f, 0.f);
        EXPECT_EQ(sweptSphereTravel(from, ahead, 20.f, osg::Vec3f(0.f, 5.f, 0.f)), 0.f);
        EXPECT_EQ(sweptSphereTravel(from, ahead, 20.f, osg::Vec3f(0.f, -5.f, 0.f)), 0.f);
        // a contact reported further aside than the radius (rounding) is still a contact
        EXPECT_NEAR(sweptSphereTravel(from, ahead, 20.f, osg::Vec3f(20.01f, 30.f, 0.f)), 30.f, 1e-4f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, noWayOffAmongNoSpots)
    {
        EXPECT_FALSE(chooseWayOff({}).has_value());
    }

    // An actor that stands up where the navmesh does not reach steps to
    // ground nearby; a spot it can reach without passing through the
    // furniture beats a nearer one it cannot.
    TEST(MWMechanicsFurnitureSeatsTest, wayOffPrefersAClearStepOverANearerOne)
    {
        const std::vector<WayOff> candidates{
            { osg::Vec3f(50.f, 0.f, 0.f), 50.f, false },
            { osg::Vec3f(0.f, 80.f, 0.f), 80.f, true },
            { osg::Vec3f(0.f, 90.f, 0.f), 90.f, true },
        };
        const std::optional<std::size_t> chosen = chooseWayOff(candidates);
        ASSERT_TRUE(chosen.has_value());
        EXPECT_EQ(*chosen, 1u);
    }

    TEST(MWMechanicsFurnitureSeatsTest, wayOffTakesTheNearestWhenNoneIsClear)
    {
        const std::vector<WayOff> candidates{
            { osg::Vec3f(70.f, 0.f, 0.f), 70.f, false },
            { osg::Vec3f(0.f, 60.f, 0.f), 60.f, false },
        };
        const std::optional<std::size_t> chosen = chooseWayOff(candidates);
        ASSERT_TRUE(chosen.has_value());
        EXPECT_EQ(*chosen, 1u);
    }

    TEST(MWMechanicsFurnitureSeatsTest, wayOffTakesTheNearestOfTheClearOnes)
    {
        const std::vector<WayOff> candidates{
            { osg::Vec3f(90.f, 0.f, 0.f), 90.f, true },
            { osg::Vec3f(0.f, 55.f, 0.f), 55.f, true },
            { osg::Vec3f(0.f, 40.f, 0.f), 40.f, false },
        };
        const std::optional<std::size_t> chosen = chooseWayOff(candidates);
        ASSERT_TRUE(chosen.has_value());
        EXPECT_EQ(*chosen, 1u);
    }

    TEST(MWMechanicsFurnitureSeatsTest, zeroLengthPathIsAnOverlapCheck)
    {
        const std::vector<ActorFootprint> others{ footprint(40.f, 0.f), footprint(0.f, 20.f) };
        // Standing still, nobody is walked into; overlap at the spot itself is
        // findOverlappingFootprint's question.
        EXPECT_FALSE(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(), 16.f, others).has_value());
    }
}
