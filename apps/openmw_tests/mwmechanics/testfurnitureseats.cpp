#include "apps/openmw/mwmechanics/furnitureseats.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <vector>

namespace
{
    using namespace testing;
    using MWMechanics::ActorFootprint;
    using MWMechanics::actorFrameToWorld;
    using MWMechanics::chooseWayOff;
    using MWMechanics::findFootprintOnPath;
    using MWMechanics::findOverlappingFootprint;
    using MWMechanics::followEnterTrack;
    using MWMechanics::SeatClaims;
    using MWMechanics::smoothStoppingDistance;
    using MWMechanics::SpeedSampler;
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

    // Clearance of a spot costs physics casts, so it is asked for through a
    // callback; these stand in for the room.
    struct Room
    {
        std::vector<osg::Vec3f> mClearSpots;
        int mAsked = 0;

        bool operator()(const WayOff& spot)
        {
            ++mAsked;
            return std::find(mClearSpots.begin(), mClearSpots.end(), spot.mPosition) != mClearSpots.end();
        }
    };

    TEST(MWMechanicsFurnitureSeatsTest, noWayOffAmongNoSpots)
    {
        std::vector<WayOff> candidates;
        Room room;
        EXPECT_FALSE(chooseWayOff(candidates, std::ref(room)).has_value());
        EXPECT_EQ(room.mAsked, 0);
    }

    // An actor that stands up where the navmesh does not reach steps to
    // ground nearby; a spot it can reach without passing through the
    // furniture beats a nearer one it cannot.
    TEST(MWMechanicsFurnitureSeatsTest, wayOffPrefersAClearStepOverANearerOne)
    {
        std::vector<WayOff> candidates{
            { osg::Vec3f(50.f, 0.f, 0.f), 50.f },
            { osg::Vec3f(0.f, 80.f, 0.f), 80.f },
            { osg::Vec3f(0.f, 90.f, 0.f), 90.f },
        };
        Room room{ { osg::Vec3f(0.f, 80.f, 0.f), osg::Vec3f(0.f, 90.f, 0.f) } };
        const std::optional<std::size_t> chosen = chooseWayOff(candidates, std::ref(room));
        ASSERT_TRUE(chosen.has_value());
        EXPECT_EQ(*chosen, 1u);
        EXPECT_FALSE(candidates[0].mClear);
        EXPECT_TRUE(candidates[1].mClear);
    }

    TEST(MWMechanicsFurnitureSeatsTest, wayOffTakesTheNearestWhenNoneIsClear)
    {
        std::vector<WayOff> candidates{
            { osg::Vec3f(70.f, 0.f, 0.f), 70.f },
            { osg::Vec3f(0.f, 60.f, 0.f), 60.f },
        };
        Room room;
        const std::optional<std::size_t> chosen = chooseWayOff(candidates, std::ref(room));
        ASSERT_TRUE(chosen.has_value());
        EXPECT_EQ(*chosen, 1u);
        EXPECT_FALSE(candidates[1].mClear);
    }

    TEST(MWMechanicsFurnitureSeatsTest, wayOffTakesTheNearestOfTheClearOnes)
    {
        std::vector<WayOff> candidates{
            { osg::Vec3f(90.f, 0.f, 0.f), 90.f },
            { osg::Vec3f(0.f, 55.f, 0.f), 55.f },
            { osg::Vec3f(0.f, 40.f, 0.f), 40.f },
        };
        Room room{ { osg::Vec3f(90.f, 0.f, 0.f), osg::Vec3f(0.f, 55.f, 0.f) } };
        const std::optional<std::size_t> chosen = chooseWayOff(candidates, std::ref(room));
        ASSERT_TRUE(chosen.has_value());
        EXPECT_EQ(*chosen, 1u);
    }

    // The rays are spent nearest spot first and stop at the first clear one:
    // an actor with nowhere clear to go asks about every spot, one with
    // clear floor beside it about one.
    TEST(MWMechanicsFurnitureSeatsTest, wayOffAsksNoFurtherThanTheFirstClearSpot)
    {
        std::vector<WayOff> candidates{
            { osg::Vec3f(90.f, 0.f, 0.f), 90.f },
            { osg::Vec3f(0.f, 30.f, 0.f), 30.f },
            { osg::Vec3f(0.f, 60.f, 0.f), 60.f },
            { osg::Vec3f(0.f, 45.f, 0.f), 45.f },
        };
        Room room{ { osg::Vec3f(0.f, 45.f, 0.f), osg::Vec3f(90.f, 0.f, 0.f) } };
        const std::optional<std::size_t> chosen = chooseWayOff(candidates, std::ref(room));
        ASSERT_TRUE(chosen.has_value());
        EXPECT_EQ(*chosen, 3u);
        EXPECT_EQ(room.mAsked, 2);
    }

    TEST(MWMechanicsFurnitureSeatsTest, wayOffAmongEquallyDistantSpotsTakesTheFirstListed)
    {
        std::vector<WayOff> candidates{
            { osg::Vec3f(50.f, 0.f, 0.f), 50.f },
            { osg::Vec3f(0.f, 50.f, 0.f), 50.f },
        };
        Room room{ { osg::Vec3f(50.f, 0.f, 0.f), osg::Vec3f(0.f, 50.f, 0.f) } };
        const std::optional<std::size_t> chosen = chooseWayOff(candidates, std::ref(room));
        ASSERT_TRUE(chosen.has_value());
        EXPECT_EQ(*chosen, 0u);
    }

    // A frame's travel over its own duration reads as up to twice the real
    // speed (frame times and physics steps do not line up), so a speed is
    // taken over a stretch of frames.
    TEST(MWMechanicsFurnitureSeatsTest, speedSamplerHoldsItsStartingSpeedUntilASampleIsComplete)
    {
        SpeedSampler sampler(0.05f);
        sampler.reset(80.f);
        sampler.add(2.f, 0.01f);
        sampler.add(0.f, 0.01f);
        EXPECT_FLOAT_EQ(sampler.speed(), 80.f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, speedSamplerAveragesOverItsWindow)
    {
        SpeedSampler sampler(0.05f);
        // Uneven frames: 0 units, then two frames' worth at once.
        sampler.add(0.f, 0.011f);
        sampler.add(1.9f, 0.0055f);
        sampler.add(0.f, 0.011f);
        sampler.add(1.9f, 0.0055f);
        sampler.add(0.9f, 0.011f);
        sampler.add(0.f, 0.006f);
        EXPECT_NEAR(sampler.speed(), 4.7f / 0.05f, 1e-3f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, speedSamplerStartsANewSampleAfterEachWindow)
    {
        SpeedSampler sampler(0.05f);
        sampler.add(5.f, 0.05f);
        EXPECT_FLOAT_EQ(sampler.speed(), 100.f);
        sampler.add(1.f, 0.05f);
        EXPECT_FLOAT_EQ(sampler.speed(), 20.f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, speedSamplerNeverReadsBelowZero)
    {
        // Pushed back from the target: not arriving, but not at a negative speed either.
        SpeedSampler sampler(0.05f);
        sampler.reset(50.f);
        sampler.add(-3.f, 0.06f);
        EXPECT_EQ(sampler.speed(), 0.f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, speedSamplerSurvivesFramesOfNoDuration)
    {
        SpeedSampler sampler(0.f);
        sampler.reset(40.f);
        sampler.add(1.f, 0.f);
        EXPECT_FLOAT_EQ(sampler.speed(), 40.f);
        sampler.add(1.f, 0.02f);
        EXPECT_FLOAT_EQ(sampler.speed(), 100.f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, speedSamplerResetForgetsAHalfTakenSample)
    {
        SpeedSampler sampler(0.05f);
        sampler.add(4.f, 0.04f);
        sampler.reset();
        sampler.add(1.f, 0.04f);
        EXPECT_EQ(sampler.speed(), 0.f);
    }

    // Smooth movement changes an actor's speed by three times its top speed
    // per second, so a walker told to stop travels another sixth of a second
    // of ground at its walking speed.
    TEST(MWMechanicsFurnitureSeatsTest, stoppingDistanceOfAWalkerAtFullSpeed)
    {
        EXPECT_NEAR(smoothStoppingDistance(85.3f, 5.f, 85.3f, 3.f), 85.3f / 6.f, 1e-3f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, stoppingDistanceAtRestIsNothing)
    {
        EXPECT_EQ(smoothStoppingDistance(0.f, 0.f, 85.3f, 3.f), 0.f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, stoppingDistanceCountsTheSpeedBuiltUpBeforeItIsMeasured)
    {
        // Told to walk for a tenth of a second and not yet measured: 0.3 of top speed.
        const float speed = 0.3f * 85.3f;
        EXPECT_NEAR(smoothStoppingDistance(0.f, 0.1f, 85.3f, 3.f), speed * speed / (6.f * 85.3f), 1e-3f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, stoppingDistanceNeverAssumesMoreThanTopSpeed)
    {
        // One frame's travel over its duration read 176 for an 85 units/s walker.
        EXPECT_NEAR(smoothStoppingDistance(176.f, 0.f, 85.3f, 3.f), 85.3f / 6.f, 1e-3f);
        EXPECT_NEAR(smoothStoppingDistance(0.f, 60.f, 85.3f, 3.f), 85.3f / 6.f, 1e-3f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, stoppingDistanceOfAnActorThatCannotMoveIsNothing)
    {
        EXPECT_EQ(smoothStoppingDistance(50.f, 1.f, 0.f, 3.f), 0.f);
        EXPECT_EQ(smoothStoppingDistance(50.f, 1.f, -1.f, 3.f), 0.f);
        EXPECT_EQ(smoothStoppingDistance(50.f, 1.f, 85.3f, 0.f), 0.f);
        EXPECT_EQ(smoothStoppingDistance(-50.f, -1.f, 85.3f, 3.f), 0.f);
    }

    TEST(MWMechanicsFurnitureSeatsTest, zeroLengthPathIsAnOverlapCheck)
    {
        const std::vector<ActorFootprint> others{ footprint(40.f, 0.f), footprint(0.f, 20.f) };
        // Standing still, nobody is walked into; overlap at the spot itself is
        // findOverlappingFootprint's question.
        EXPECT_FALSE(findFootprintOnPath(osg::Vec3f(), osg::Vec3f(), 16.f, others).has_value());
    }

    ESM::RefNum ref(unsigned index)
    {
        ESM::RefNum result;
        result.mIndex = index;
        result.mContentFile = 0;
        return result;
    }

    const SeatClaims::Seat sStool{ ref(100), 0 };
    const SeatClaims::Seat sOtherSlot{ ref(100), 1 };

    TEST(FurnitureSeatClaimsTest, aClaimedSeatHasItsHolderAndTheNextSlotHasNone)
    {
        SeatClaims claims;
        claims.claim(sStool, ref(1));

        EXPECT_EQ(claims.holder(sStool), ref(1));
        EXPECT_FALSE(claims.holder(sOtherSlot).has_value());
        EXPECT_TRUE(claims.holdsAny(ref(1)));
        EXPECT_FALSE(claims.holdsAny(ref(2)));
    }

    TEST(FurnitureSeatClaimsTest, theHolderReleasesItsSeat)
    {
        SeatClaims claims;
        claims.claim(sStool, ref(1));
        claims.release(sStool, ref(1));

        EXPECT_FALSE(claims.holder(sStool).has_value());
    }

    TEST(FurnitureSeatClaimsTest, releasingASeatSomeoneElseHoldsLeavesItTheirs)
    {
        // An actor that lost its seat while it was away cleans up after itself all the same.
        SeatClaims claims;
        claims.claim(sStool, ref(2));
        claims.release(sStool, ref(1));

        EXPECT_EQ(claims.holder(sStool), ref(2));
    }

    TEST(FurnitureSeatClaimsTest, releasingAnUnclaimedSeatDoesNothing)
    {
        SeatClaims claims;
        claims.release(sStool, ref(1));

        EXPECT_FALSE(claims.holder(sStool).has_value());
    }

    TEST(FurnitureSeatClaimsTest, aHolderKeepsTheSeatItHas)
    {
        SeatClaims claims;
        claims.claim(sStool, ref(1));
        int asked = 0;

        EXPECT_TRUE(claims.keep(sStool, ref(1), [&](ESM::RefNum) { return ++asked, true; }));
        EXPECT_EQ(asked, 0);
    }

    TEST(FurnitureSeatClaimsTest, aReturningHolderTakesItsSeatAgainWhenItIsFree)
    {
        SeatClaims claims;

        EXPECT_TRUE(claims.keep(sStool, ref(1), [](ESM::RefNum) { return true; }));
        EXPECT_EQ(claims.holder(sStool), ref(1));
    }

    TEST(FurnitureSeatClaimsTest, aReturningHolderDoesNotTakeASeatSomeoneElseCanHold)
    {
        SeatClaims claims;
        claims.claim(sStool, ref(2));

        EXPECT_FALSE(claims.keep(sStool, ref(1), [](ESM::RefNum other) { return other == ref(2); }));
        EXPECT_EQ(claims.holder(sStool), ref(2));
    }

    TEST(FurnitureSeatClaimsTest, aReturningHolderTakesTheSeatFromOneThatCannotHoldIt)
    {
        SeatClaims claims;
        claims.claim(sStool, ref(2));

        EXPECT_TRUE(claims.keep(sStool, ref(1), [](ESM::RefNum) { return false; }));
        EXPECT_EQ(claims.holder(sStool), ref(1));
    }

    TEST(FurnitureSeatClaimsTest, droppingAClaimIgnoresItsHolder)
    {
        SeatClaims claims;
        claims.claim(sStool, ref(2));
        claims.drop(sStool);

        EXPECT_FALSE(claims.holder(sStool).has_value());
    }
}
