#include "aiusefurniture.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <optional>
#include <ostream>
#include <vector>

#include <components/debug/debuglog.hpp>
#include <components/detournavigator/navigatorutils.hpp>
#include <components/misc/mathutil.hpp>
#include <components/misc/rng.hpp>
#include <components/settings/values.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwphysics/collisiontype.hpp"
#include "../mwphysics/raycasting.hpp"

#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"

#include "character.hpp"
#include "creaturestats.hpp"
#include "movement.hpp"
#include "pathfinding.hpp"
#include "steering.hpp"

namespace MWMechanics
{
    namespace
    {
        // give up (and release the seat) if the approach spot can't be reached
        constexpr float sApproachTimeout = 30.f;

        // Box searched for walkable ground around a spot the actor is to stand
        // on: the reach of the short walked stretch between such a spot and
        // the navmesh, and no further.
        const osg::Vec3f sEntryGroundExtents(
            AiUseFurniture::sMaxEntryGap, AiUseFurniture::sMaxEntryGap, AiUseFurniture::sMaxEntryStep);
        // Box searched when the package has to hand back an actor that
        // something else left off the navmesh.
        const osg::Vec3f sStrandedGroundExtents(256.f, 256.f, 256.f);
        // An exit spot this close to the navmesh is as good as on it: the
        // actor is handed back there, and the wander AI paths from it.
        constexpr float sOnGroundTolerance = 12.f;

        // An actor already on a seat whose marker the navmesh does not reach
        // may step this far to ground when it stands up. Looked for on rings
        // round the marker, in this many directions.
        constexpr float sMaxWalkOff = 96.f;
        constexpr float sWayOffRings[] = { 48.f, 72.f, 96.f };
        constexpr int sWayOffDirections = 12;
        const osg::Vec3f sWayOffSampleExtents(24.f, 24.f, AiUseFurniture::sMaxEntryStep);
        // The nearest walkable ground is by construction the edge of it,
        // where a body is only just clear of what the navmesh was cut back
        // from, give or take the navmesh's own resolution. A body at rest
        // that overlaps furniture when collision comes back is lifted onto it
        // by the physics: Doc Mitchell, at rest 2.8 units short of such a
        // spot, was stood on his chair for four seconds. So the walk off goes
        // this much further in, where the ground carries on that far.
        constexpr float sWayOffInset = 16.f;
        const osg::Vec3f sWayOffInsetExtents(4.f, 4.f, AiUseFurniture::sMaxEntryStep);
        constexpr float sWayOffInsetTolerance = 2.f;
        // A walk off ends where the body, told to stop, comes to rest on its
        // spot; the stop is good to a few units, and this much is left over
        // on the near side rather than risk turning back for it.
        constexpr float sWalkOffTolerance = 2.f;
        constexpr float sWayOffHalfWidth = 12.f;
        constexpr float sWayOffShinHeight = 20.f;
        constexpr float sWayOffHipHeight = 50.f;

        // A pathed approach that covers less than this much ground in this
        // much time is not getting anywhere.
        constexpr float sApproachHeadway = 16.f;
        constexpr float sApproachStallTime = 3.f;

        // The stretch from the end of the path onto the entry marker is walked
        // straight, and counts as arrived within a couple of frames' travel:
        // the enter animation takes up what is left.
        constexpr float sMarkerTolerance = 6.f;
        constexpr float sStepTimeout = 4.f;
        // Smooth movement does not stop an actor on the frame it is told to:
        // it changes an NPC's speed by three times its top speed per second
        // (CharacterController::update), so a walking actor travels another
        // sixth of a second's worth of ground. The marker stands about that
        // far from the furniture, and a body that coasts into furniture is
        // lifted onto it by the physics. The walk is called off a stopping
        // distance early, and nothing is decided until the body is at rest.
        constexpr float sSmoothStopRate = 3.f;
        constexpr float sStopTime = 1.f / sSmoothStopRate + 0.1f;
        // The stretch of time the walk's speed is measured over.
        constexpr float sSpeedSampleTime = 0.05f;
        constexpr float sWalkOffTimeout = 3.f;
        // A walked stretch turns on the spot until it faces this close to
        // where it is going, then sets off.
        const float sWalkTurnFirst = osg::DegreesToRadians(40.f);
        // Walking into furniture makes the physics actor step up onto it, in
        // a single physics step: by the time the actor is measurably higher
        // it is already standing on the chair. So a walked stretch stops
        // before contact instead: each frame a sphere of the actor's radius
        // is swept a stride ahead along the walk, its underside just clear of
        // the floor, and the stretch ends where the body, told to stop, would
        // come to rest just short of what the sweep hit. The height check
        // stays as the backstop for a step the sweep did not see.
        constexpr float sProbeLookAhead = 24.f;
        constexpr float sProbeClearance = 4.f;
        // How much floor is left between the body and what it stops for.
        // The body is a box that turns with the actor and the sweep is of a
        // sphere its width: this covers its corners as it turns on the spot,
        // and a few units of error in the stop.
        constexpr float sProbeMargin = 10.f;
        constexpr float sClimbTolerance = 16.f;
        // How long an actor may fail to gain ground before the stretch is over.
        constexpr float sWalkStallTime = 0.4f;

        // The character controller has to be at rest before the sit
        // animations are queued: with smooth movement the eased velocity keeps
        // the movement state non-idle for a few more frames, and any movement
        // state clears the animation queue (character.cpp).
        constexpr float sSettleTime = 0.6f;
        // An animation asked for is given this long to show up as playing
        // before it is taken to be missing.
        constexpr float sAnimationStartGrace = 0.5f;

        // An actor this package holds in place (turning, on the animation's
        // track, seated) that is further than this from where it has it was
        // moved there by something else; the seat is abandoned rather than
        // returned to.
        constexpr float sMaxDisplaced = 96.f;
        // With collision off nothing but this package keeps the body out of
        // other actors. Someone in the way is waited for this long, then the
        // seat is given up.
        constexpr float sActorWaitLimit = 3.f;
        // Someone standing where the exit animation ends when the sit is
        // over: stay seated this much longer and look again, rather than
        // stand up into them.
        constexpr float sStandUpDeferral = 2.f;
        // Nowhere to stand up to at all: look again this much later.
        constexpr float sNoGroundDeferral = 10.f;
        // Actors further than this from the actor never matter to a check.
        constexpr float sActorSearchRange = 400.f;

        struct Pos
        {
            const osg::Vec3f& mValue;
        };

        std::ostream& operator<<(std::ostream& stream, const Pos& position)
        {
            return stream << '(' << position.mValue.x() << ", " << position.mValue.y() << ", " << position.mValue.z()
                          << ')';
        }
    }

    AiUseFurniture::AiUseFurniture(const SeatTarget& seat, bool startSeated)
        : mSeat(seat)
        , mWalkSpeed(sSpeedSampleTime)
        , mPace(sSpeedSampleTime)
        , mStartSeated(startSeated)
    {
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        mRemainingSitTime = 20.f + 70.f * Misc::Rng::rollProbability(prng);
        if (const std::optional<float> fixed = debugSitSeconds())
            mRemainingSitTime = *fixed;
    }

    std::optional<float> AiUseFurniture::debugSitSeconds()
    {
        static const float seconds = [] {
            const char* env = std::getenv("OPENMW_FNV_SIT_SECONDS");
            return env != nullptr ? static_cast<float>(std::atof(env)) : 0.f;
        }();
        if (seconds > 0.f)
            return seconds;
        return std::nullopt;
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

        // A claim counts for nothing while its holder is out of the scene (a
        // script disabled the actor), so the seat may have gone to someone
        // else by the time this package runs again.
        if (!FurnitureSeats::instance().keepClaim(mSeat, actor))
        {
            Log(Debug::Info) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " lost seat slot " << mSeat.mSlot
                             << " of " << mSeat.mFurniture.getCellRef().getRefId()
                             << " to another actor while it was away";
            const bool onTheSeat = mCollisionDisabled;
            cleanUp(actor);
            if (onTheSeat)
                putOnGround(actor);
            return true;
        }

        if (mStartSeated && mStage == Stage::Approach)
        {
            // Placed on the seat by the content: the editor put the actor
            // in the chair, so the chair is where the actor starts. Walking
            // up to a seat one is already standing in reads as the actor
            // being lifted onto the chair by collision and climbing back
            // down to sit in it.
            sitOnSeat(actor);
            Log(Debug::Info) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " starts seated at slot "
                             << mSeat.mSlot << " of " << mSeat.mFurniture.getCellRef().getRefId() << ", seat "
                             << Pos{ mSeatSpot } << " for " << mRemainingSitTime << "s";
            mStage = Stage::Seated;
            return false;
        }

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
                    return abandon(actor, "found no path to its approach spot");
                if (mApproachDuration > sApproachTimeout)
                    return abandon(actor, "did not reach its approach spot in time");
                // Someone standing in a passage one body wide stops the walk
                // dead, and the path, which knows nothing of actors, keeps
                // pointing through them: the actor would tread on the spot
                // behind them until the timeout. A few seconds without
                // headway and the seat is left for another time.
                {
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    if (!mApproachMarked || distanceIgnoreZ(pos, mApproachMark) > sApproachHeadway
                        || !mPathFinder.isPathConstructed())
                    {
                        mApproachMark = pos;
                        mApproachStall = 0.f;
                        mApproachMarked = true;
                    }
                    else
                    {
                        mApproachStall += duration;
                        if (mApproachStall > sApproachStallTime)
                            return abandon(actor, "made no headway toward its approach spot");
                    }
                    // The path follower hands the body over without stopping
                    // it: how fast it is going then is what the walked
                    // stretch has to brake from.
                    if (mPaceMeasured)
                        mPace.add(distanceIgnoreZ(pos, mPaceLastPosition), duration);
                    mPaceLastPosition = pos;
                    mPaceMeasured = true;
                }
                // The path runs to walkable ground at the marker, which is
                // the marker itself wherever the navmesh reaches it. Where it
                // does not -- furniture cuts the navmesh a body's width back
                // from its edge -- pathing to the marker was tried and is
                // actively harmful: the nearest polygon to it can be the top
                // of the bed next to it, and the actor strands itself there.
                if (pathTo(actor, mSeat.mApproachPosition, duration,
                        characterController.getSupportedMovementDirections(), sApproachTolerance,
                        /*endTolerance*/ sApproachTolerance))
                {
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " path ended at "
                                        << Pos{ pos } << ", approach " << Pos{ mSeat.mApproachPosition } << ", entry "
                                        << Pos{ mSeat.mEntryPosition } << ", seat " << Pos{ mSeat.mSeatPosition }
                                        << "; walking the last " << (mSeat.mEntryPosition - pos).length()
                                        << " units, arriving at " << mPace.speed() << " units/s";
                    beginWalk(mPace.speed());
                    mStage = Stage::StepToMarker;
                }
                return false;
            }
            case Stage::StepToMarker:
            {
                // Onto the marker on foot, as solid as on the rest of the way.
                // Whatever stops the body short of it -- the edge of the
                // furniture, when the marker stands closer to it than a body
                // is wide -- is as far as the actor goes.
                mWalkDuration += duration;
                if (!mBraking)
                {
                    if (walkTowards(actor, mSeat.mEntryPosition, duration, sMarkerTolerance + stoppingDistance(actor))
                        && mWalkDuration < sStepTimeout)
                        return false;
                    mBraking = true;
                    mBrakeTime = 0.f;
                }
                actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
                mBrakeTime += duration;
                if (mBrakeTime < sStopTime)
                    return false;
                const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                const float gap = distanceIgnoreZ(pos, mSeat.mEntryPosition);
                const float step = std::abs(pos.z() - mSeat.mEntryPosition.z());
                Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " walked leg over ("
                                    << mWalkEndReason << ") after " << mWalkDuration << "s, at rest at " << Pos{ pos }
                                    << ", " << gap << " units from entry, " << (pos.z() - mSeat.mEntryPosition.z())
                                    << " above it";
                // The enter animation is authored from the marker. Started a
                // little off it, the difference disappears into its first
                // steps; started further off, the body would be dragged
                // through whatever kept it from getting there.
                if (gap > sMaxEntryGap || step > sMaxEntryStep)
                {
                    const bool byTheRoom = std::string_view(mWalkEndReason) == "blocked"
                        || std::string_view(mWalkEndReason) == "climbed";
                    FurnitureSeats::instance().noteFailedApproach(mSeat, byTheRoom);
                    return abandon(actor, "could not get within reach of the entry marker");
                }
                mSettleTime = 0.f;
                mStage = Stage::Turn;
                return false;
            }
            case Stage::Turn:
            {
                if (movedFromOutside(actor, mSeat.mEntryPosition, sMaxDisplaced))
                    return giveUpWhereMoved(actor, mSeat.mEntryPosition);
                actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
                // Face the marker's heading -- toward the seat. The enter
                // animation is authored from here: it turns the body onto the
                // seat itself (a front entry spins a full 180 degrees), so
                // turning to the seated heading now would apply that turn
                // twice and sit the actor facing the backrest.
                if (!zTurn(actor, mSeat.mApproachHeading, osg::DegreesToRadians(3.f)))
                {
                    mSettleTime = 0.f;
                    return false;
                }
                mSettleTime += duration;
                if (mSettleTime < sSettleTime)
                    return false;
                // From here the animation moves the body with collision off;
                // nobody may be standing where it goes.
                if (holdForActor(actor, mSeat.mSeatPosition, duration, "sitting down", /*ignoreSeatHolders*/ true))
                    return mCleanedUp;
                disableCollision(actor);
                mEnterStart = actor.getRefData().getPosition().asVec3();
                mPlaced = mEnterStart;
                setActorHeading(actor, mSeat.mApproachHeading);
                // Queue the enter one-shot and the seated loop back to back;
                // either may be missing (playAnimationGroup returns false) and
                // the stage machine degrades to whatever did start.
                mechanics.clearAnimationQueue(actor, false);
                if (!mechanics.playAnimationGroup(actor, enterGroup(), 0, 1))
                    Log(Debug::Warning) << "AiUseFurniture: missing animation " << enterGroup();
                if (!mechanics.playAnimationGroup(actor, loopGroup(), 0, std::numeric_limits<uint32_t>::max()))
                    Log(Debug::Warning) << "AiUseFurniture: missing animation " << loopGroup();
                Log(Debug::Info) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " sitting down at slot "
                                 << mSeat.mSlot << " of " << mSeat.mFurniture.getCellRef().getRefId() << " from "
                                 << Pos{ mEnterStart } << ", " << distanceIgnoreZ(mEnterStart, mSeat.mEntryPosition)
                                 << " units off the entry marker " << Pos{ mSeat.mEntryPosition } << ", for "
                                 << mRemainingSitTime << "s";
                mAnimationTime = 0.f;
                mAnimationSeen = false;
                mStage = Stage::SitDown;
                return false;
            }
            case Stage::SitDown:
            {
                // The enter animation's own root track is the way onto the
                // seat: straight in for a chair, a step to the side and round
                // for a stool, at the pace of the animation's own feet. A
                // queued animation's root motion is not otherwise applied to
                // a body that is repositioned every frame, so it is read from
                // the track and applied here, from the marker.
                if (movedFromOutside(actor, mPlaced, sMaxDisplaced))
                    return giveUpWhereMoved(actor, mPlaced);
                mAnimationTime += duration;
                const float completion = mechanics.getAnimationCompletion(actor, enterGroup());
                if (completion >= 0.f)
                {
                    mAnimationSeen = true;
                    if (const std::optional<osg::Vec3f> travel = rootTravel(actor, enterGroup(), false))
                        place(actor, followEnterTrack(mEnterStart, mSeat.mEntryPosition, *travel, completion));
                    return false;
                }
                if (!mAnimationSeen && mAnimationTime < sAnimationStartGrace)
                    return false;
                // Finished, or never there: the seat is where the whole track
                // leads. The seated loop is authored facing the way the enter
                // animation ends, and takes over on this same frame.
                const std::optional<osg::Vec3f> travel = rootTravel(actor, enterGroup(), true);
                mSeatSpot = travel.has_value() ? mSeat.mEntryPosition + *travel : mSeat.mSeatPosition;
                place(actor, mSeatSpot);
                setActorHeading(actor, mSeat.mHeading);
                Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " sat at "
                                    << Pos{ mSeatSpot } << " after " << mAnimationTime << "s ("
                                    << (travel.has_value() ? "end of the enter track" : "no enter track, marker table")
                                    << ")";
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
                // Moved off the seat from outside -- a script or a test rig
                // teleporting the actor mid-sit. The exit animation would
                // drag it back across the room to stand up; give the seat up
                // where it is instead.
                if (movedFromOutside(actor, mSeatSpot, sMaxDisplaced))
                    return giveUpWhereMoved(actor, mSeatSpot);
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
                                        << mechanics.checkAnimationPlaying(actor, loopGroup()) << ", actor "
                                        << Pos{ pos };
                }
                if (mRemainingSitTime > 0.f || mHoldSeat)
                    return false;
                // The exit animation walks the body back off the seat along
                // its own track and puts it down where that ends: on the
                // entry marker, give or take a step.
                const std::optional<osg::Vec3f> travel = rootTravel(actor, exitGroup(), true);
                mExitSpot = travel.has_value() ? mSeatSpot + *travel : mSeat.mEntryPosition;
                // Whoever is standing there. Someone is: sit a little longer.
                {
                    const std::vector<ActorFootprint> others
                        = otherActorFootprints(actor, mExitSpot, sActorSearchRange);
                    if (const std::optional<std::size_t> hit
                        = findOverlappingFootprint(mExitSpot, footprintRadius(actor), others))
                    {
                        const ActorFootprint& other = others[*hit];
                        Log(Debug::Verbose)
                            << "AiUseFurniture: " << actor.getCellRef().getRefId() << " stays seated another "
                            << sStandUpDeferral << "s: actor " << other.mActor.getCellRef().getRefId() << " stands "
                            << distanceIgnoreZ(other.mPosition, mExitSpot) << " units from where it would stand up, "
                            << Pos{ mExitSpot };
                        mRemainingSitTime = sStandUpDeferral;
                        return false;
                    }
                }
                // Standing up takes ground to stand on. An actor the content
                // sat on a chair in a corner the navmesh does not reach has
                // none, and getting it out would mean walking it through the
                // corner: it stays in its chair.
                const std::optional<osg::Vec3f> ground = wayOffGround(actor, mExitSpot);
                if (!ground.has_value())
                {
                    if (!mNoGroundLogged)
                    {
                        const std::optional<osg::Vec3f> nearest = DetourNavigator::findNearestNavMeshPosition(
                            *world.getNavigator(), world.getPathfindingAgentBounds(actor), mExitSpot,
                            sStrandedGroundExtents, getNavigatorFlags(actor));
                        Log(Debug::Verbose)
                            << "AiUseFurniture: " << actor.getCellRef().getRefId()
                            << " stays seated: no walkable ground within " << sMaxWalkOff
                            << " units of where it would stand up, " << Pos{ mExitSpot } << "; the nearest is "
                            << (nearest.has_value() ? distanceIgnoreZ(*nearest, mExitSpot) : -1.f) << " units off at "
                            << Pos{ nearest.value_or(osg::Vec3f()) };
                    }
                    mNoGroundLogged = true;
                    mRemainingSitTime = sNoGroundDeferral;
                    return false;
                }
                mStepTarget = *ground;
                if (distanceIgnoreZ(mExitSpot, mStepTarget) > sOnGroundTolerance)
                    mStepTarget = clearOfTheEdge(actor, mExitSpot, *ground);
                Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " standing up to "
                                    << Pos{ mExitSpot } << ", " << distanceIgnoreZ(mExitSpot, *ground)
                                    << " units from walkable ground, to walk "
                                    << distanceIgnoreZ(mExitSpot, mStepTarget) << " units to " << Pos{ mStepTarget };
                mechanics.clearAnimationQueue(actor, false);
                // The exit animation is authored in the marker's frame like
                // the enter animation, and opens on the seated pose: step the
                // actor's heading back on the frame the pose changes, so the
                // two cancel and the body does not move.
                setActorHeading(actor, mSeat.mApproachHeading);
                if (!mechanics.playAnimationGroup(actor, exitGroup(), 0, 1))
                    Log(Debug::Warning) << "AiUseFurniture: missing animation " << exitGroup();
                mAnimationTime = 0.f;
                mAnimationSeen = false;
                mStage = Stage::StandUp;
                return false;
            }
            case Stage::StandUp:
            {
                if (movedFromOutside(actor, mPlaced, sMaxDisplaced))
                    return giveUpWhereMoved(actor, mPlaced);
                mAnimationTime += duration;
                const float completion = mechanics.getAnimationCompletion(actor, exitGroup());
                if (completion >= 0.f)
                {
                    mAnimationSeen = true;
                    if (const std::optional<osg::Vec3f> travel = rootTravel(actor, exitGroup(), false))
                        place(actor, mSeatSpot + *travel);
                    return false;
                }
                if (!mAnimationSeen && mAnimationTime < sAnimationStartGrace)
                    return false;
                place(actor, mExitSpot);
                // The exit ends with the body turned away from the seat, a few
                // degrees short of right round. Adopt that before the wander
                // AI takes over, or its first idle frame snaps the body.
                setActorHeading(actor,
                    Misc::normalizeAngle(mSeat.mApproachHeading + SceneUtil::standingHeadingOffset(mSeat.mKind)));
                if (distanceIgnoreZ(mExitSpot, mStepTarget) <= sOnGroundTolerance)
                    return finish(actor);
                // The marker stands in the strip beside the furniture that a
                // solid body does not fit into: a step or two out of it, the
                // way the sit-down came in, before collision comes back.
                beginWalk(0.f);
                mStage = Stage::WalkOff;
                return false;
            }
            case Stage::WalkOff:
            {
                // (the walk itself is of at most sMaxWalkOff)
                if (movedFromOutside(actor, mStepTarget, sMaxWalkOff + sMaxDisplaced))
                    return giveUpWhereMoved(actor, mStepTarget);
                if (holdForActor(
                        actor, mStepTarget, duration, "walking off to the ground spot", /*ignoreSeatHolders*/ false))
                {
                    // Waited long enough: hand the actor back where it stands
                    // instead, collision on, rather than walk into anyone.
                    if (mActorWait > sActorWaitLimit)
                        return finish(actor);
                    return false;
                }
                mWalkDuration += duration;
                if (!mBraking)
                {
                    if (walkTowards(actor, mStepTarget, duration, sWalkOffTolerance + stoppingDistance(actor),
                            /*solid*/ false)
                        && mWalkDuration < sWalkOffTimeout)
                        return false;
                    mBraking = true;
                    mBrakeTime = 0.f;
                }
                // To rest, on the spot, before collision comes back: switched
                // on under a body in mid-stride, the physics moved it a
                // twelfth of a second's walk in one frame and held it still
                // for the next four (measured, at Doc Mitchell's bed-side
                // chair), and the body coasted a stride past its spot.
                actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
                mBrakeTime += duration;
                if (mBrakeTime < sStopTime)
                    return false;
                {
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " walked off ("
                                        << mWalkEndReason << ") after " << mWalkDuration << "s, at rest at "
                                        << Pos{ pos } << ", " << distanceIgnoreZ(mStepTarget, pos)
                                        << " units from the spot it walked to";
                }
                return finish(actor);
            }
        }
        return true;
    }

    void AiUseFurniture::sitOnSeat(const MWWorld::Ptr& actor)
    {
        MWBase::MechanicsManager& mechanics = *MWBase::Environment::get().getMechanicsManager();
        const std::optional<osg::Vec3f> travel = rootTravel(actor, enterGroup(), true);
        mSeatSpot = travel.has_value() ? mSeat.mEntryPosition + *travel : mSeat.mSeatPosition;
        disableCollision(actor);
        place(actor, mSeatSpot);
        setActorHeading(actor, mSeat.mHeading);
        if (!mechanics.playAnimationGroup(actor, loopGroup(), 0, std::numeric_limits<uint32_t>::max()))
            Log(Debug::Warning) << "AiUseFurniture: missing animation " << loopGroup();
        FurnitureSeats::instance().noteSatDown(actor);
    }

    bool AiUseFurniture::finish(const MWWorld::Ptr& actor)
    {
        cleanUp(actor);
        const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
        Log(Debug::Info) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " stood up from "
                         << mSeat.mFurniture.getCellRef().getRefId() << " at " << Pos{ position };
        returnToGround(actor);
        return true;
    }

    bool AiUseFurniture::walkTowards(
        const MWWorld::Ptr& actor, const osg::Vec3f& destination, float duration, float tolerance, bool solid)
    {
        const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
        const float distance = distanceIgnoreZ(destination, position);
        // The speed the body is actually closing in at, for the stopping
        // distance: it lags what is asked of it on the way up as on the way
        // down. Measured over a stretch of frames and toward the target only.
        // Frame times and physics steps do not line up, so one frame's travel
        // over its duration reads as up to twice the real speed, and a body
        // nudged aside by something it touches is not arriving any sooner; a
        // stopping distance from either ends the walk a room's width early.
        if (mWalkMeasured)
            mWalkSpeed.add(mWalkLastDistance - distance, duration);
        mWalkLastDistance = distance;
        mWalkMeasured = true;
        if (distance <= tolerance)
        {
            mWalkEndReason = "arrived";
            return false;
        }
        // The physics actor steps onto whatever low edge it walks into, and
        // an actor standing on the furniture has nowhere to go from there.
        // Only while solid: with collision off nothing lifts it.
        if (solid && position.z() > destination.z() + sClimbTolerance)
        {
            mWalkEndReason = "climbed";
            return false;
        }
        // Up to what stands in the way and no further: the marker of a chair
        // drawn up to a fireplace is closer to the hearth than a body is
        // wide, and the body stops where it would touch.
        if (solid && clearAhead(actor, destination) - sProbeMargin <= stoppingDistance(actor))
        {
            mWalkEndReason = "blocked";
            return false;
        }
        // Turn on the spot first: an actor walking while it turns swings out
        // in an arc, and the arc is what carries it into the furniture.
        if (!facesTowards(actor, destination))
        {
            zTurn(actor, getZAngleToPoint(position, destination));
            actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
            return true;
        }
        if (distance < mWalkClosest - 1.f)
        {
            mWalkClosest = distance;
            mWalkStall = 0.f;
        }
        else
        {
            mWalkStall += duration;
            if (mWalkStall > sWalkStallTime)
            {
                mWalkEndReason = "stalled";
                return false;
            }
        }
        zTurn(actor, getZAngleToPoint(position, destination));
        actor.getClass().getMovementSettings(actor).mPosition[1] = 1.f;
        mWalkCommandTime += duration;
        return true;
    }

    bool AiUseFurniture::facesTowards(const MWWorld::Ptr& actor, const osg::Vec3f& destination) const
    {
        const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
        const float error
            = Misc::normalizeAngle(getZAngleToPoint(position, destination) - actor.getRefData().getPosition().rot[2]);
        return std::abs(error) <= sWalkTurnFirst;
    }

    float AiUseFurniture::clearAhead(const MWWorld::Ptr& actor, const osg::Vec3f& destination) const
    {
        MWBase::World& world = *MWBase::Environment::get().getWorld();
        const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
        const osg::Vec3f halfExtents = world.getHalfExtents(actor);
        const float radius = std::max(halfExtents.x(), halfExtents.y());
        osg::Vec3f direction(destination.x() - position.x(), destination.y() - position.y(), 0.f);
        const float distance = direction.normalize();
        if (distance == 0.f)
            return std::numeric_limits<float>::max();
        // No further than the destination: what stands beyond the spot the
        // body is going to is not in its way.
        const osg::Vec3f from = position + osg::Vec3f(0.f, 0.f, sProbeClearance + radius);
        const osg::Vec3f to = from + direction * std::min(sProbeLookAhead + radius, distance);
        const MWPhysics::RayCastingResult hit = world.getRayCasting()->castSphere(
            from, to, radius, MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door);
        if (!hit.mHit)
            return std::numeric_limits<float>::max();
        const float travel = sweptSphereTravel(from, direction, radius, hit.mHitPos);
        if (travel - sProbeMargin <= stoppingDistance(actor))
            Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " walk-up stops for "
                                << (hit.mHitObject.isEmpty() ? std::string("<no object>")
                                                             : hit.mHitObject.getCellRef().getRefId().toDebugString())
                                << " at " << Pos{ hit.mHitPos } << ", " << travel << " units ahead of "
                                << Pos{ position };
        return travel;
    }

    std::optional<ActorFootprint> AiUseFurniture::actorInTheWay(
        const MWWorld::Ptr& actor, const osg::Vec3f& from, const osg::Vec3f& to, bool ignoreSeatHolders) const
    {
        std::vector<ActorFootprint> others = otherActorFootprints(actor, from, sActorSearchRange);
        // (out of collision is on a seat, getting onto it or getting off it:
        // an actor still walking up to its own seat is in the way like anyone)
        if (ignoreSeatHolders)
            std::erase_if(others, [](const ActorFootprint& other) {
                return other.mActor.getClass().getCreatureStats(other.mActor).getNoclip();
            });
        const float radius = footprintRadius(actor);
        std::optional<std::size_t> hit = findFootprintOnPath(from, to, radius, others);
        if (!hit.has_value())
            hit = findOverlappingFootprint(to, radius, others);
        if (!hit.has_value())
            return std::nullopt;
        return others[*hit];
    }

    bool AiUseFurniture::holdForActor(const MWWorld::Ptr& actor, const osg::Vec3f& destination, float duration,
        std::string_view what, bool ignoreSeatHolders)
    {
        const std::optional<ActorFootprint> other
            = actorInTheWay(actor, actor.getRefData().getPosition().asVec3(), destination, ignoreSeatHolders);
        if (!other.has_value())
        {
            if (mActorWait > 0.f)
                Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " resumes " << what
                                    << " after waiting " << mActorWait << "s";
            mActorWait = 0.f;
            return false;
        }
        actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
        if (mActorWait == 0.f)
            Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " waits: actor "
                                << other->mActor.getCellRef().getRefId() << " at " << Pos{ other->mPosition }
                                << " is in the way of " << what;
        mActorWait += duration;
        if (mActorWait > sActorWaitLimit && mStage != Stage::WalkOff)
            abandon(actor, "another actor stayed in the way");
        return true;
    }

    bool AiUseFurniture::abandon(const MWWorld::Ptr& actor, std::string_view why)
    {
        actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
        const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
        Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " gives up seat slot "
                            << mSeat.mSlot << " of " << mSeat.mFurniture.getCellRef().getRefId() << ": " << why
                            << " (actor at " << Pos{ pos } << ", " << distanceIgnoreZ(mSeat.mEntryPosition, pos)
                            << " units from entry " << Pos{ mSeat.mEntryPosition } << ", approach "
                            << Pos{ mSeat.mApproachPosition } << ")";
        cleanUp(actor);
        returnToGround(actor);
        return true;
    }

    void AiUseFurniture::returnToGround(const MWWorld::Ptr& actor) const
    {
        // The wander AI below needs a position it can path from, and an actor
        // left where it cannot -- up on the furniture it walked into -- would
        // stand there for good. This is the backstop, not the way down: a
        // stand-up is only begun with ground to end on.
        if (!isOnNavMesh(actor, actor.getRefData().getPosition().asVec3()))
            putOnGround(actor);
    }

    void AiUseFurniture::putOnGround(const MWWorld::Ptr& actor)
    {
        MWBase::World& world = *MWBase::Environment::get().getWorld();
        const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
        // (what a package of a walking, door-opening actor asks the navigator
        // for; this also runs for an actor whose package is already gone)
        const DetourNavigator::Flags flags
            = DetourNavigator::Flag_walk | DetourNavigator::Flag_usePathgrid | DetourNavigator::Flag_openDoor;
        const std::optional<osg::Vec3f> ground = DetourNavigator::findNearestNavMeshPosition(
            *world.getNavigator(), world.getPathfindingAgentBounds(actor), position, sStrandedGroundExtents, flags);
        if (!ground.has_value())
        {
            Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " at " << Pos{ position }
                                << " found no walkable ground nearby to be put on";
            return;
        }
        Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " at " << Pos{ position }
                            << " is put on walkable ground " << (*ground - position).length() << " units off";
        world.moveObject(actor, *ground, true);
    }

    float AiUseFurniture::stoppingDistance(const MWWorld::Ptr& actor) const
    {
        if (!Settings::game().mSmoothMovement)
            return 0.f;
        return smoothStoppingDistance(
            mWalkSpeed.speed(), mWalkCommandTime, actor.getClass().getMaxSpeed(actor), sSmoothStopRate);
    }

    void AiUseFurniture::beginWalk(float speed)
    {
        mWalkEndReason = "timed out";
        mWalkDuration = 0.f;
        mWalkStall = 0.f;
        mWalkClosest = std::numeric_limits<float>::max();
        mWalkSpeed.reset(speed);
        mWalkLastDistance = 0.f;
        mWalkCommandTime = 0.f;
        mWalkMeasured = false;
        mBraking = false;
        mBrakeTime = 0.f;
    }

    bool AiUseFurniture::movedFromOutside(const MWWorld::Ptr& actor, const osg::Vec3f& expected, float reach) const
    {
        if (actor.getCell()->getCell()->getWorldSpace() != mSeat.mFurniture.getCell()->getCell()->getWorldSpace())
            return true;
        return (actor.getRefData().getPosition().asVec3() - expected).length() > reach;
    }

    bool AiUseFurniture::giveUpWhereMoved(const MWWorld::Ptr& actor, const osg::Vec3f& expected)
    {
        const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
        Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " was moved from "
                            << Pos{ expected } << " to " << Pos{ pos } << " in " << actor.getCell()->getCell()->getId()
                            << " by something else; giving up seat slot " << mSeat.mSlot << " of "
                            << mSeat.mFurniture.getCellRef().getRefId();
        actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
        cleanUp(actor);
        return true;
    }

    void AiUseFurniture::place(const MWWorld::Ptr& actor, const osg::Vec3f& position)
    {
        MWBase::Environment::get().getWorld()->moveObject(actor, position, true);
        mPlaced = position;
    }

    bool AiUseFurniture::isOnNavMesh(const MWWorld::Ptr& actor, const osg::Vec3f& position) const
    {
        return groundSpot(actor, position).has_value();
    }

    std::optional<osg::Vec3f> AiUseFurniture::wayOffGround(const MWWorld::Ptr& actor, const osg::Vec3f& position) const
    {
        // The spot itself, where the navmesh reaches it. Ground that is a
        // few steps off has to be walked to like any other, and is weighed
        // with the rest below.
        const std::optional<osg::Vec3f> nearby = groundSpot(actor, position);
        if (nearby.has_value() && distanceIgnoreZ(*nearby, position) <= sOnGroundTolerance)
            return nearby;
        // The content sits actors on chairs nobody could walk up to: Doc
        // Mitchell's stands against the bed he watches over, its one marker
        // in the strip between the two, and the nearest floor the navmesh
        // knows is round the corner of the chair. Such an actor still has to
        // be able to get up. Look a step or two further, all round.
        MWBase::World& world = *MWBase::Environment::get().getWorld();
        const DetourNavigator::AgentBounds agentBounds = world.getPathfindingAgentBounds(actor);
        const DetourNavigator::Flags flags = getNavigatorFlags(actor);
        std::vector<WayOff> candidates;
        if (nearby.has_value())
            candidates.push_back({ *nearby, distanceIgnoreZ(*nearby, position) });
        for (const float radius : sWayOffRings)
        {
            for (int i = 0; i < sWayOffDirections; ++i)
            {
                const float angle = 2.f * osg::PIf * static_cast<float>(i) / static_cast<float>(sWayOffDirections);
                const osg::Vec3f sample = position + osg::Vec3f(std::cos(angle), std::sin(angle), 0.f) * radius;
                const std::optional<osg::Vec3f> ground = DetourNavigator::findNearestNavMeshPosition(
                    *world.getNavigator(), agentBounds, sample, sWayOffSampleExtents, flags);
                if (!ground.has_value())
                    continue;
                const float distance = distanceIgnoreZ(*ground, position);
                if (distance > sMaxWalkOff)
                    continue;
                candidates.push_back({ *ground, distance });
            }
        }
        const std::optional<std::size_t> chosen = chooseWayOff(candidates,
            [&](const WayOff& candidate) { return isStraightWayClear(actor, position, candidate.mPosition); });
        if (!chosen.has_value())
            return std::nullopt;
        Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " has no walkable ground at "
                            << Pos{ position } << "; steps off to " << Pos{ candidates[*chosen].mPosition } << ", "
                            << candidates[*chosen].mDistance << " units away, "
                            << (candidates[*chosen].mClear ? "a clear step" : "past the edge of something") << " (of "
                            << candidates.size() << " spots)";
        return candidates[*chosen].mPosition;
    }

    osg::Vec3f AiUseFurniture::clearOfTheEdge(
        const MWWorld::Ptr& actor, const osg::Vec3f& from, const osg::Vec3f& ground) const
    {
        MWBase::World& world = *MWBase::Environment::get().getWorld();
        osg::Vec3f direction(ground.x() - from.x(), ground.y() - from.y(), 0.f);
        if (direction.normalize() == 0.f)
            return ground;
        const osg::Vec3f further = ground + direction * sWayOffInset;
        const std::optional<osg::Vec3f> onGround = DetourNavigator::findNearestNavMeshPosition(*world.getNavigator(),
            world.getPathfindingAgentBounds(actor), further, sWayOffInsetExtents, getNavigatorFlags(actor));
        if (!onGround.has_value() || distanceIgnoreZ(*onGround, further) > sWayOffInsetTolerance
            || !isStraightWayClear(actor, from, *onGround))
            return ground;
        return *onGround;
    }

    bool AiUseFurniture::isStraightWayClear(
        const MWWorld::Ptr& actor, const osg::Vec3f& from, const osg::Vec3f& to) const
    {
        MWBase::World& world = *MWBase::Environment::get().getWorld();
        osg::Vec3f direction(to.x() - from.x(), to.y() - from.y(), 0.f);
        if (direction.normalize() == 0.f)
            return true;
        const osg::Vec3f side(-direction.y(), direction.x(), 0.f);
        // Along the middle of the body and half its width to either side, at
        // shin and at hip height. Rays, not a swept body: the spot stood up
        // on is already in touch with the furniture just left.
        for (const float offset : { 0.f, -sWayOffHalfWidth, sWayOffHalfWidth })
        {
            for (const float height : { sWayOffShinHeight, sWayOffHipHeight })
            {
                const osg::Vec3f lift = side * offset + osg::Vec3f(0.f, 0.f, height);
                const osg::Vec3f start(from.x(), from.y(), std::max(from.z(), to.z()));
                const osg::Vec3f end(to.x(), to.y(), start.z());
                if (world.getRayCasting()
                        ->castRay(
                            start + lift, end + lift, MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door)
                        .mHit)
                    return false;
            }
        }
        return true;
    }

    std::optional<osg::Vec3f> AiUseFurniture::groundSpot(const MWWorld::Ptr& actor, const osg::Vec3f& position) const
    {
        MWBase::World& world = *MWBase::Environment::get().getWorld();
        const std::optional<osg::Vec3f> ground = DetourNavigator::findNearestNavMeshPosition(*world.getNavigator(),
            world.getPathfindingAgentBounds(actor), position, sEntryGroundExtents, getNavigatorFlags(actor));
        // The search is a box; the reach is a distance.
        if (ground.has_value() && distanceIgnoreZ(*ground, position) > sMaxEntryGap)
            return std::nullopt;
        return ground;
    }

    std::optional<osg::Vec3f> AiUseFurniture::rootTravel(
        const MWWorld::Ptr& actor, std::string_view group, bool whole) const
    {
        const std::optional<osg::Vec3f> travel
            = MWBase::Environment::get().getMechanicsManager()->getAnimationRootTravel(actor, group, whole);
        if (!travel.has_value())
            return std::nullopt;
        // The track moves the body over the floor, in the units of the
        // actor's own skeleton; its height is the pose's business.
        const float scale = actor.getCellRef().getScale();
        return actorFrameToWorld(osg::Vec3f(travel->x() * scale, travel->y() * scale, 0.f), mSeat.mApproachHeading);
    }

    void AiUseFurniture::disableCollision(const MWWorld::Ptr& actor)
    {
        // Both switches, because Actors::update re-derives the physics
        // collision mode from the creature's noclip state every frame.
        actor.getClass().getCreatureStats(actor).setNoclip(true);
        MWBase::Environment::get().getWorld()->setActorCollisionMode(actor, false, true);
        mCollisionDisabled = true;
        // A collision-off body moves along its own pitch, and the path
        // follower leaves the actor pitched toward its last waypoint: level
        // it, or the body sinks into the floor as it moves.
        const ESM::Position& position = actor.getRefData().getPosition();
        if (position.rot[0] != 0.f || position.rot[1] != 0.f)
            MWBase::Environment::get().getWorld()->rotateObject(actor, osg::Vec3f(0.f, 0.f, position.rot[2]));
    }

    void AiUseFurniture::setActorHeading(const MWWorld::Ptr& actor, float heading)
    {
        const ESM::Position& position = actor.getRefData().getPosition();
        MWBase::Environment::get().getWorld()->rotateObject(
            actor, osg::Vec3f(position.rot[0], position.rot[1], heading));
    }

    void AiUseFurniture::cleanUp(const MWWorld::Ptr& actor)
    {
        if (mCleanedUp)
            return;
        mCleanedUp = true;
        FurnitureSeats::instance().release(mSeat, actor);
        if (mCollisionDisabled)
        {
            MWBase::Environment::get().getMechanicsManager()->clearAnimationQueue(actor, false);
            actor.getClass().getCreatureStats(actor).setNoclip(false);
            MWBase::Environment::get().getWorld()->setActorCollisionMode(actor, true, true);
            mCollisionDisabled = false;
        }
    }

    int AiUseFurniture::getSitState() const
    {
        switch (mStage)
        {
            case Stage::Approach:
            case Stage::StepToMarker:
                return 0;
            case Stage::Turn:
            case Stage::SitDown:
                return 2;
            case Stage::Seated:
                return 4;
            case Stage::StandUp:
            case Stage::WalkOff:
                return 5;
        }
        return 0;
    }

    void AiUseFurniture::interrupt(const MWWorld::Ptr& actor)
    {
        const bool onTheSeat = mCollisionDisabled;
        cleanUp(actor);
        if (!onTheSeat)
            return;
        Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " is interrupted on seat slot "
                            << mSeat.mSlot << " of " << mSeat.mFurniture.getCellRef().getRefId()
                            << " by another package";
        putOnGround(actor);
    }

    void AiUseFurniture::restoreStranded(const MWWorld::Ptr& actor)
    {
        Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId()
                            << " lost its furniture package while out of collision; putting it back";
        MWBase::Environment::get().getMechanicsManager()->clearAnimationQueue(actor, false);
        actor.getClass().getCreatureStats(actor).setNoclip(false);
        MWBase::Environment::get().getWorld()->setActorCollisionMode(actor, true, true);
        putOnGround(actor);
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
