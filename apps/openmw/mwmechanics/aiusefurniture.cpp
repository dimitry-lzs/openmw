#include "aiusefurniture.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include <components/debug/debuglog.hpp>
#include <components/detournavigator/navigatorutils.hpp>
#include <components/misc/mathutil.hpp>
#include <components/misc/rng.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwworld/class.hpp"

#include "character.hpp"
#include "creaturestats.hpp"
#include "movement.hpp"
#include "steering.hpp"

namespace MWMechanics
{
    namespace
    {
        // give up (and release the seat) if the entry spot can't be reached
        constexpr float sApproachTimeout = 30.f;
        // Pace for the corrective step from wherever the walked leg stopped
        // onto the entry marker, roughly a walk so it reads as a last stride
        // rather than a glide.
        constexpr float sStepSpeed = 110.f;
        constexpr float sMinStepDuration = 0.2f;

        // Box searched for walkable ground when handing the actor back to the
        // wander AI. Wide, because the hole around a chair can be over a
        // hundred units across: the actor walks to what this finds, it is
        // never teleported there.
        const osg::Vec3f sGroundSearchExtents(256.f, 256.f, 256.f);
        // Box for "is the actor standing somewhere it can path from at all":
        // a stride's worth, so standing on a bed does not count as standing on
        // the floor beside it.
        const osg::Vec3f sStandingSearchExtents(32.f, 32.f, 32.f);

        // Last stretch to the entry marker, walked rather than pathed: the
        // navmesh corridor ends short of it. Gives up on the timeout and lets
        // the stage machine carry on rather than stalling the actor at a chair.
        constexpr float sWalkTolerance = 24.f;
        // Walking into furniture makes the physics actor step up onto it. Stop
        // the leg as soon as that happens: better to stand at the bed's edge
        // and let the sit-down cover the rest than to climb up and be dropped
        // back down through the chair.
        constexpr float sClimbTolerance = 16.f;
        constexpr float sWalkInTimeout = 3.f;
        // How long an actor may fail to gain ground before the leg is over.
        constexpr float sWalkStallTime = 0.4f;

        // smoothstep, so the correcting step eases in and out instead of
        // starting and stopping dead
        osg::Vec3f lerpEased(const osg::Vec3f& from, const osg::Vec3f& to, float t)
        {
            const float eased = t * t * (3.f - 2.f * t);
            return from + (to - from) * eased;
        }
    }

    AiUseFurniture::AiUseFurniture(const SeatTarget& seat)
        : mSeat(seat)
    {
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        mRemainingSitTime = 20.f + 70.f * Misc::Rng::rollProbability(prng);
    }

    bool AiUseFurniture::execute(
        const MWWorld::Ptr& actor, CharacterController& characterController, AiState& /*state*/, float duration)
    {
        const CreatureStats& stats = actor.getClass().getCreatureStats(actor);
        if (stats.isDead() || stats.getKnockedDown())
        {
            cleanUp(actor);
            return true;
        }

        MWBase::World& world = *MWBase::Environment::get().getWorld();
        MWBase::MechanicsManager& mechanics = *MWBase::Environment::get().getMechanicsManager();

        switch (mStage)
        {
            case Stage::Approach:
            {
                mApproachDuration += duration;
                // The FNV navmesh is often fragmented per room: when no path
                // could be built at all, bail out quickly so the actor
                // retries with a (likely nearer) seat instead of standing
                // still for the full timeout.
                if (mApproachDuration > 2.f && !mPathFinder.isPathConstructed() && !mIsShortcutting)
                {
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId()
                                        << " found no path to seat slot " << mSeat.mSlot << " of "
                                        << mSeat.mFurniture.getCellRef().getRefId() << ", actor (" << pos.x() << ", "
                                        << pos.y() << ", " << pos.z() << "), dist "
                                        << (mSeat.mApproachPosition - pos).length();
                    cleanUp(actor);
                    return true;
                }
                if (mApproachDuration > sApproachTimeout)
                {
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId()
                                        << " gave up reaching seat slot " << mSeat.mSlot << " of "
                                        << mSeat.mFurniture.getCellRef().getRefId() << ", entry ("
                                        << mSeat.mEntryPosition.x() << ", " << mSeat.mEntryPosition.y() << ", "
                                        << mSeat.mEntryPosition.z() << "), actor (" << pos.x() << ", " << pos.y()
                                        << ", " << pos.z() << "), dist " << (mSeat.mApproachPosition - pos).length();
                    cleanUp(actor);
                    return true;
                }
                // The path runs to walkable ground beside the seat, not to the
                // marker: the floor strip holding a marker is routinely eroded
                // out of the navmesh (furniture bounds plus the agent radius),
                // and the nearest polygon to it can be the top of the bed next
                // to it. Arrival is by distance only, and the last stretch to
                // the marker is walked. Holding out for an exact arrival was
                // tried and is actively harmful: the actor chases the marker
                // up onto the furniture and strands itself on a polygon it
                // cannot path off, which ends its sandbox for good.
                if (pathTo(actor, mSeat.mApproachPosition, duration,
                        characterController.getSupportedMovementDirections(), sEntryTolerance,
                        /*endTolerance*/ sEntryTolerance))
                {
                    // Where the path ran out: on the navmesh by construction,
                    // and reached on foot, so it is the one spot the actor is
                    // known to be able to stand and walk away from. The exit
                    // animation puts it back down here when the marker itself
                    // is not such a spot.
                    mPathEnd = actor.getRefData().getPosition().asVec3();
                    beginWalk();
                    mStage = Stage::WalkToEntry;
                }
                return false;
            }
            case Stage::WalkToEntry:
            {
                // The navmesh corridor to a chair regularly ends on top of the
                // furniture beside it -- Doc's bed abuts his chair, and its top
                // is walkable while the strip of floor holding the marker is
                // eroded away -- so "arrived" can mean standing 30 units up and
                // a stride short. Cover that last stretch on foot with
                // collision still on: the actor steps down off the furniture
                // under gravity instead of the sit-down gliding it down
                // through the chair.
                mWalkDuration += duration;
                if (walkTowards(actor, mSeat.mEntryPosition, duration) && mWalkDuration < sWalkInTimeout)
                    return false;
                actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
                mSettleTime = 0.f;
                mStage = Stage::Turn;
                return false;
            }
            case Stage::Turn:
            {
                actor.getClass().getMovementSettings(actor).mPosition[1] = 0;
                // Face the marker's approach heading -- toward the seat, the
                // way the actor arrived. The enter animation is authored from
                // here: it turns the body onto the seat itself (a front entry
                // spins a full 180 degrees), so turning to the seated heading
                // now would apply that turn twice and sit the actor facing the
                // backrest.
                if (!zTurn(actor, mSeat.mApproachHeading, osg::DegreesToRadians(3.f)))
                {
                    mSettleTime = 0.f;
                    return false;
                }
                // Let the character controller come to rest before queueing
                // the sit animations: with smooth movement the eased velocity
                // (and the turn-anim threshold) keeps the movement state
                // non-idle for a few more frames, and any movement state
                // clears the animation queue (character.cpp).
                mSettleTime += duration;
                if (mSettleTime < 0.6f)
                    return false;
                // Whatever the walked leg could not cover -- a chair standing
                // between the actor and its own marker, a marker overlapping
                // the bed beside it -- is closed here, with a short step onto
                // the marker itself. The enter animation is authored to start
                // exactly there; correcting from inside the sit instead drags
                // the actor down through the chair.
                mSlideStart = actor.getRefData().getPosition().asVec3();
                mEntrySpot = mSeat.mEntryPosition;
                mSeatSpot = mSeat.mSeatPosition;
                world.setActorCollisionMode(actor, false, false);
                mCollisionDisabled = true;
                mSlideProgress = 0.f;
                mStepDuration = std::max(sMinStepDuration, (mEntrySpot - mSlideStart).length() / sStepSpeed);
                mStage = Stage::StepToEntry;
                return false;
            }
            case Stage::StepToEntry:
            {
                mSlideProgress = std::min(1.f, mSlideProgress + duration / mStepDuration);
                world.moveObject(actor, lerpEased(mSlideStart, mEntrySpot, mSlideProgress), true);
                if (mSlideProgress < 1.f)
                    return false;
                // Queue the enter one-shot + seated loop back to back; either
                // may be missing (playAnimationGroup returns false) and the
                // stage machine degrades to whatever did start.
                if (!mechanics.playAnimationGroup(actor, enterGroup(), 0, 1))
                    Log(Debug::Warning) << "AiUseFurniture: missing animation " << enterGroup();
                if (!mechanics.playAnimationGroup(actor, loopGroup(), 0, std::numeric_limits<uint32_t>::max()))
                    Log(Debug::Warning) << "AiUseFurniture: missing animation " << loopGroup();
                Log(Debug::Info) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " sitting down at slot "
                                 << mSeat.mSlot << " of " << mSeat.mFurniture.getCellRef().getRefId() << ", seat ("
                                 << mSeatSpot.x() << ", " << mSeatSpot.y() << ", " << mSeatSpot.z() << ") for "
                                 << mRemainingSitTime << "s";
                mSlideProgress = 0.f;
                mStage = Stage::SitDown;
                return false;
            }
            case Stage::SitDown:
            {
                // Drive the entry->seat travel from the enter animation's own
                // progress. The animation is authored to cover exactly this
                // distance (its root travels 55.4 units; the marker sits 54.6
                // out from the seat), so following its clock keeps the body in
                // step with its own feet from the first frame to the last.
                //
                // The travel cannot simply be left to that root motion: with
                // collision off the physics actor still resolves against the
                // chair and the bed it passes over and gets stood on top of
                // them, climbing 55 units by the end and dropping back when the
                // animation finishes. Driving the position ourselves keeps it
                // on the marker's floor plane the whole way.
                const float completion = mechanics.getAnimationCompletion(actor, enterGroup());
                if (completion >= 0.f)
                {
                    mSlideProgress = std::max(mSlideProgress, completion);
                    world.moveObject(actor, lerpEased(mEntrySpot, mSeatSpot, mSlideProgress), true);
                    return false;
                }
                // Animation missing or finished: settle exactly on the seat.
                world.moveObject(actor, mSeatSpot, true);
                faceSeatedHeading(actor);
                // The sandbox AI reads this back once this package ends, to
                // rest the actor a while instead of hunting for the next seat
                // straight away.
                FurnitureSeats::instance().noteSatDown(actor);
                mStage = Stage::Seated;
                return false;
            }
            case Stage::Seated:
            {
                mRemainingSitTime -= duration;
                // The character controller drops an animation from its queue as
                // soon as it stops playing, and the seated loops do not always
                // re-arm themselves, which would leave the actor standing in
                // the idle pose on top of the chair for the rest of the sit.
                // Re-arm it ourselves; the seat is ours until we stand up.
                if (!mechanics.checkAnimationPlaying(actor, loopGroup()))
                    mechanics.playAnimationGroup(actor, loopGroup(), 0, std::numeric_limits<uint32_t>::max());
                if (!mSeatedLogged)
                {
                    mSeatedLogged = true;
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    Log(Debug::Verbose) << "AiUseFurniture: seated: loop playing="
                                        << mechanics.checkAnimationPlaying(actor, loopGroup()) << ", actor (" << pos.x()
                                        << ", " << pos.y() << ", " << pos.z() << ")";
                }
                if (mRemainingSitTime > 0.f)
                    return false;
                mechanics.clearAnimationQueue(actor, false);
                // Where the exit animation puts the actor down. Normally the
                // marker it entered from, but that marker is sometimes inside
                // the collision of the furniture beside it (Doc's chair stands
                // in the corner of his bed): restoring collision there pops the
                // actor up onto the bed, off the navmesh, unable to path
                // anywhere for the rest of the session. Stand up where the
                // approach path ended instead -- known-walkable, reached on
                // foot -- and let the exit animation carry the extra distance.
                mExitSpot = isOnNavMesh(actor, mEntrySpot) ? mEntrySpot : mPathEnd;
                // The exit animation resumes exactly where the enter animation
                // finished, which is the seated pose turned back by the entry's
                // turn. Step the actor's heading the other way first so the two
                // cancel and the body does not move on the frame it switches.
                faceApproachHeading(actor);
                if (!mechanics.playAnimationGroup(actor, exitGroup(), 0, 1))
                    Log(Debug::Warning) << "AiUseFurniture: missing animation " << exitGroup();
                mSlideProgress = 0.f;
                mStage = Stage::StandUp;
                return false;
            }
            case Stage::StandUp:
            {
                // Mirror of the sit-down: the exit animation retraces the same
                // path, so its own progress drives the travel back off the
                // seat.
                const float completion = mechanics.getAnimationCompletion(actor, exitGroup());
                if (completion >= 0.f)
                {
                    mSlideProgress = std::max(mSlideProgress, completion);
                    world.moveObject(actor, lerpEased(mSeatSpot, mExitSpot, mSlideProgress), true);
                    return false;
                }
                world.moveObject(actor, mExitSpot, true);
                // Every chair and stool exit ends on the same pose, a half
                // turn from the standing one, so the actor steps 180 degrees
                // whichever way it entered -- it stands up facing away from the
                // seat, ready to walk off. Adopt that before the wander AI
                // takes over, or its first idle frame snaps the body round.
                setActorHeading(actor, Misc::normalizeAngle(mSeat.mApproachHeading + osg::PIf));
                // Releases the seat and puts collision back.
                cleanUp(actor);
                Log(Debug::Info) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " stood up from "
                                 << mSeat.mFurniture.getCellRef().getRefId();
                // Safety net: the pocket a chair stands in can be ringed by
                // furniture, and an actor left off the navmesh is done for --
                // no wander legs, no further seats, for the rest of the
                // session. A visible step onto walkable ground beats that.
                const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
                if (!isOnNavMesh(actor, position))
                {
                    const osg::Vec3f ground = groundSpot(actor, position);
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId()
                                        << " stood up off the navmesh, moved " << (ground - position).length()
                                        << " units onto it";
                    world.moveObject(actor, ground, true);
                }
                return true;
            }
        }
        return true;
    }

    bool AiUseFurniture::walkTowards(const MWWorld::Ptr& actor, const osg::Vec3f& destination, float duration)
    {
        const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
        // Horizontal only: the destination and the actor are routinely a
        // furniture height apart, and that gap is for gravity to close.
        const float distance = osg::Vec2f(destination.x() - position.x(), destination.y() - position.y()).length();
        if (distance <= sWalkTolerance)
            return false;
        if (position.z() > destination.z() + sClimbTolerance)
            return false;
        // Walked legs have no navmesh to steer by, so they can run into the
        // very furniture they are heading for (a chair standing between the
        // actor and its own entry marker). Stop as soon as the actor stops
        // gaining ground rather than shoving at it until the timeout.
        if (distance < mWalkClosest - 1.f)
        {
            mWalkClosest = distance;
            mWalkStall = 0.f;
        }
        else
        {
            mWalkStall += duration;
            if (mWalkStall > sWalkStallTime)
                return false;
        }
        zTurn(actor, getZAngleToPoint(position, destination));
        actor.getClass().getMovementSettings(actor).mPosition[1] = 1.f;
        return true;
    }

    void AiUseFurniture::beginWalk()
    {
        mWalkDuration = 0.f;
        mWalkStall = 0.f;
        mWalkClosest = std::numeric_limits<float>::max();
    }

    bool AiUseFurniture::isOnNavMesh(const MWWorld::Ptr& actor, const osg::Vec3f& position) const
    {
        MWBase::World& world = *MWBase::Environment::get().getWorld();
        return DetourNavigator::findNearestNavMeshPosition(*world.getNavigator(),
            world.getPathfindingAgentBounds(actor), position, sStandingSearchExtents, getNavigatorFlags(actor))
            .has_value();
    }

    osg::Vec3f AiUseFurniture::groundSpot(const MWWorld::Ptr& actor, const osg::Vec3f& position) const
    {
        // The entry marker is regularly eroded out of the navmesh (furniture
        // bounds plus the agent radius), and an actor left standing off the
        // navmesh can build no path at all: it stands at the chair for good,
        // neither wandering off nor sitting down again. Hand it back to the
        // wander AI on the nearest walkable ground instead.
        MWBase::World& world = *MWBase::Environment::get().getWorld();
        const std::optional<osg::Vec3f> ground = DetourNavigator::findNearestNavMeshPosition(*world.getNavigator(),
            world.getPathfindingAgentBounds(actor), position, sGroundSearchExtents, getNavigatorFlags(actor));
        if (!ground.has_value())
        {
            Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId()
                                << " stood up off the navmesh and found no walkable ground nearby";
            return position;
        }
        return *ground;
    }

    void AiUseFurniture::faceApproachHeading(const MWWorld::Ptr& actor) const
    {
        setActorHeading(actor, mSeat.mApproachHeading);
    }

    void AiUseFurniture::faceSeatedHeading(const MWWorld::Ptr& actor) const
    {
        setActorHeading(actor, mSeat.mHeading);
    }

    void AiUseFurniture::setActorHeading(const MWWorld::Ptr& actor, float heading)
    {
        // Instant, not a zTurn: this runs at an animation handover where the
        // rendered body has already reached the new heading, so any gradual
        // turn would be visible as the body lagging or leading the actor.
        const ESM::Position& position = actor.getRefData().getPosition();
        MWBase::Environment::get().getWorld()->rotateObject(
            actor, osg::Vec3f(position.rot[0], position.rot[1], heading));
    }

    void AiUseFurniture::cleanUp(const MWWorld::Ptr& actor)
    {
        if (mCleanedUp)
            return;
        mCleanedUp = true;
        FurnitureSeats::instance().release(mSeat);
        if (mCollisionDisabled)
        {
            MWBase::Environment::get().getMechanicsManager()->clearAnimationQueue(actor, false);
            MWBase::Environment::get().getWorld()->setActorCollisionMode(actor, true, true);
            mCollisionDisabled = false;
        }
    }

    std::string_view AiUseFurniture::enterGroup() const
    {
        switch (mSeat.mKind)
        {
            case SceneUtil::FurnitureMarkerKind::ChairLeft:
                return "sitenterleft";
            case SceneUtil::FurnitureMarkerKind::ChairRight:
                return "sitenterright";
            case SceneUtil::FurnitureMarkerKind::ChairBack:
                return "sitenterback";
            case SceneUtil::FurnitureMarkerKind::ChairFront:
                return "sitenterfront";
            case SceneUtil::FurnitureMarkerKind::Stool:
                return "stoolenter";
        }
        return "sitenterfront";
    }

    std::string_view AiUseFurniture::exitGroup() const
    {
        switch (mSeat.mKind)
        {
            case SceneUtil::FurnitureMarkerKind::ChairLeft:
                return "sitexitleft";
            case SceneUtil::FurnitureMarkerKind::ChairRight:
                return "sitexitright";
            case SceneUtil::FurnitureMarkerKind::ChairBack:
                return "sitexitback";
            case SceneUtil::FurnitureMarkerKind::ChairFront:
                return "sitexitfront";
            case SceneUtil::FurnitureMarkerKind::Stool:
                return "stoolexit";
        }
        return "sitexitfront";
    }

    std::string_view AiUseFurniture::loopGroup() const
    {
        if (mSeat.mKind == SceneUtil::FurnitureMarkerKind::Stool)
            return "stoolloop";
        return "sitloop";
    }
}
