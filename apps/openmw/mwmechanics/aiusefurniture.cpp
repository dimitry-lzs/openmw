#include "aiusefurniture.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <ostream>

#include <components/debug/debuglog.hpp>
#include <components/detournavigator/navigatorutils.hpp>
#include <components/misc/mathutil.hpp>
#include <components/misc/rng.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwphysics/collisiontype.hpp"
#include "../mwphysics/raycasting.hpp"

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
        // The same stretch continued with collision off, where nothing can
        // stop the actor short: walked to within a frame's travel of the
        // spot, and the corrective step closes exactly that.
        constexpr float sWalkThroughTolerance = 6.f;
        constexpr float sWalkThroughTimeout = 3.f;
        // A walked leg turns on the spot until it faces this close to where
        // it is going, then sets off.
        const float sWalkTurnFirst = osg::DegreesToRadians(40.f);
        // Walking into furniture makes the physics actor step up onto it, in
        // a single physics step: by the time the actor is measurably higher
        // it is already standing on the chair. So the walked leg stops
        // before contact instead: each frame a sphere of the actor's radius
        // is swept a stride ahead along the walk, its underside just clear of
        // the floor, and the leg ends on the first hit. The height check
        // below stays as the backstop for a step the sweep did not see.
        constexpr float sProbeLookAhead = 24.f;
        constexpr float sProbeClearance = 4.f;
        constexpr float sClimbTolerance = 16.f;
        constexpr float sWalkInTimeout = 3.f;
        // Longest corrective step the package will glide: the approach
        // tolerance, the marker-to-ground distance the wander AI accepts
        // when it picks a seat, and a stride of slack.
        constexpr float sMaxStepLength = 192.f;
        // A seated actor further than this from its seat spot was moved
        // there by something else; the seat is abandoned rather than
        // returned to.
        constexpr float sMaxDisplacedWhileSeated = 96.f;
        // How long an actor may fail to gain ground before the leg is over.
        constexpr float sWalkStallTime = 0.4f;
        // Other actors: with collision off nothing but this package keeps the
        // body out of theirs. Someone in the way of a collision-off leg is
        // waited for this long, then the seat is given up.
        constexpr float sActorWaitLimit = 3.f;
        // Someone standing on the entry marker when the sit is over: stay
        // seated this much longer and look again, rather than stand up into
        // them.
        constexpr float sStandUpDeferral = 2.f;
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

        // smoothstep, so the correcting step eases in and out instead of
        // starting and stopping dead
        osg::Vec3f lerpEased(const osg::Vec3f& from, const osg::Vec3f& to, float t)
        {
            const float eased = t * t * (3.f - 2.f * t);
            return from + (to - from) * eased;
        }
    }

    AiUseFurniture::AiUseFurniture(const SeatTarget& seat, bool startSeated)
        : mSeat(seat)
        , mStartSeated(startSeated)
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

        if (mStartSeated && mStage == Stage::Approach)
        {
            // Placed on the seat by the content: the editor put the actor
            // in the chair, so the chair is where the actor starts. Walking
            // up to a seat one is already standing in reads as the actor
            // being lifted onto the chair by collision and climbing back
            // down to sit in it.
            mEntrySpot = mSeat.mEntryPosition;
            mSeatSpot = mSeat.mSeatPosition;
            disableCollision(actor);
            world.moveObject(actor, mSeatSpot, true);
            faceSeatedHeading(actor);
            if (!mechanics.playAnimationGroup(actor, loopGroup(), 0, std::numeric_limits<uint32_t>::max()))
                Log(Debug::Warning) << "AiUseFurniture: missing animation " << loopGroup();
            Log(Debug::Info) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " starts seated at slot "
                             << mSeat.mSlot << " of " << mSeat.mFurniture.getCellRef().getRefId() << ", seat "
                             << Pos{ mSeatSpot } << " for " << mRemainingSitTime << "s";
            FurnitureSeats::instance().noteSatDown(actor);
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
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " path ended at "
                                        << Pos{ pos } << ", approach " << Pos{ mSeat.mApproachPosition } << ", entry "
                                        << Pos{ mSeat.mEntryPosition } << ", seat " << Pos{ mSeat.mSeatPosition }
                                        << "; walking the last " << (mSeat.mEntryPosition - pos).length() << " units";
                    beginWalk();
                    mStage = Stage::WalkToEntry;
                }
                return false;
            }
            case Stage::WalkToEntry:
            {
                // The navmesh corridor ends on walkable floor beside the seat,
                // a stride or two short of the marker: the strip of floor the
                // marker stands on is eroded out of the navmesh by the
                // furniture around it. Cover what can be covered on foot with
                // collision on, and stop short of touching anything; the
                // corrective step below closes the rest.
                mWalkDuration += duration;
                if (walkTowards(actor, mSeat.mEntryPosition, duration, /*solid*/ true, sWalkTolerance)
                    && mWalkDuration < sWalkInTimeout)
                    return false;
                {
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " walked leg over ("
                                        << mWalkEndReason << ") after " << mWalkDuration << "s at " << Pos{ pos }
                                        << ", " << (mSeat.mEntryPosition - pos).length() << " units from entry, "
                                        << (pos.z() - mSeat.mEntryPosition.z()) << " above it";
                }
                // Further than the approach tolerance plus the walked stretch
                // could leave it: the actor was moved while it was walking
                // up. Walking it across the room with collision off would be
                // worse than giving the seat up.
                if ((mSeat.mEntryPosition - actor.getRefData().getPosition().asVec3()).length() > sMaxStepLength)
                {
                    actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " is "
                                        << (mSeat.mEntryPosition - actor.getRefData().getPosition().asVec3()).length()
                                        << " units from the entry marker after the walk-up, giving the seat up";
                    cleanUp(actor);
                    return true;
                }
                // A stall or block that is another actor, or someone standing
                // on or across the rest of the way to the marker: the
                // collision-off walk below would carry the actor straight
                // through them. That walk is for furniture edges only; an
                // actor in the way means the seat is not free right now, and
                // the wander AI retries after its short cooldown.
                if (const std::optional<ActorFootprint> other
                    = actorInTheWay(actor, actor.getRefData().getPosition().asVec3(), mSeat.mEntryPosition))
                    return abandon(actor, *other, "is in the way of the walk-up");
                // From here the marker is reached with collision off: the
                // strip of floor it stands on is by definition one the
                // physics actor cannot walk into (that is why the navmesh
                // and the solid leg both stop short of it). Walking it rather
                // than gliding it keeps the legs moving under the body; the
                // price is a few frames of the body clipping whatever edge
                // is in the way, and that edge is what the solid leg just
                // stopped in front of.
                disableCollision(actor);
                beginWalk();
                mStage = Stage::WalkThrough;
                return false;
            }
            case Stage::WalkThrough:
            {
                if (holdForActor(actor, mSeat.mEntryPosition, duration, "walking through to the entry marker"))
                    return mCleanedUp;
                mWalkDuration += duration;
                if (walkTowards(actor, mSeat.mEntryPosition, duration, /*solid*/ false, sWalkThroughTolerance)
                    && mWalkDuration < sWalkThroughTimeout)
                    return false;
                actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
                {
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " walked through ("
                                        << mWalkEndReason << ") after " << mWalkDuration << "s at " << Pos{ pos }
                                        << ", " << (mSeat.mEntryPosition - pos).length() << " units from entry, pitch "
                                        << osg::RadiansToDegrees(actor.getRefData().getPosition().rot[0]) << " deg";
                }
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
                // The step onto the marker glides the body with collision
                // off; nobody may be standing there.
                if (holdForActor(actor, mSeat.mEntryPosition, duration, "stepping onto the entry marker"))
                    return mCleanedUp;
                // Whatever the walked legs left -- a frame's travel, or more
                // when they timed out -- is closed here with a short step
                // onto the marker itself. The enter animation is authored to
                // start exactly there; correcting from inside the sit instead
                // drags the actor down through the chair.
                mSlideStart = actor.getRefData().getPosition().asVec3();
                mEntrySpot = mSeat.mEntryPosition;
                mSeatSpot = mSeat.mSeatPosition;
                mSlideProgress = 0.f;
                mStepDuration = std::max(sMinStepDuration, (mEntrySpot - mSlideStart).length() / sStepSpeed);
                Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " stepping from "
                                    << Pos{ mSlideStart } << " onto entry " << Pos{ mEntrySpot } << " over "
                                    << mStepDuration << "s";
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
                // The travel is driven here rather than left to the root
                // motion so the body stays on the marker's floor plane and
                // ends exactly on the seat spot whatever the animation's own
                // accumulated drift. (An earlier note here blamed collision
                // for lifting the actor onto the chair during this slide;
                // collision was in fact never off -- Actors::update switched
                // it back on every frame -- which CreatureStats::setNoclip
                // now prevents.)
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
                // Moved off the seat from outside -- a script or a test rig
                // teleporting the actor mid-sit. The exit animation would
                // drag it back across the room to stand up; give the seat up
                // where it is instead.
                if ((actor.getRefData().getPosition().asVec3() - mSeatSpot).length() > sMaxDisplacedWhileSeated)
                {
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " was moved "
                                        << (pos - mSeatSpot).length() << " units off its seat to " << Pos{ pos }
                                        << ", giving it up";
                    cleanUp(actor);
                    return true;
                }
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
                // The exit animation puts the body down on the entry marker
                // whoever is standing there. Someone is: sit a little longer.
                {
                    const std::vector<ActorFootprint> others
                        = otherActorFootprints(actor, mEntrySpot, sActorSearchRange);
                    if (const std::optional<std::size_t> hit
                        = findOverlappingFootprint(mEntrySpot, footprintRadius(actor), others))
                    {
                        const ActorFootprint& other = others[*hit];
                        Log(Debug::Verbose)
                            << "AiUseFurniture: " << actor.getCellRef().getRefId() << " stays seated another "
                            << sStandUpDeferral << "s: actor " << other.mActor.getCellRef().getRefId() << " stands "
                            << distanceIgnoreZ(other.mPosition, mEntrySpot) << " units from the entry marker "
                            << Pos{ mEntrySpot };
                        mRemainingSitTime = sStandUpDeferral;
                        return false;
                    }
                }
                mechanics.clearAnimationQueue(actor, false);
                // The exit animation is authored to put the actor down on the
                // entry marker, and its own root motion is what the eye
                // follows, so that is where the body goes. The marker is not
                // always somewhere the actor can stand with collision back on
                // (Doc's chair stands in the corner of his bed, and the marker
                // is inside the bed's edge): then the stand-up is followed by
                // a short step to the walkable ground the approach came in
                // over, rather than the whole stand-up being dragged sideways
                // to it while the animation steps forward.
                mExitWalkable = isOnNavMesh(actor, mEntrySpot);
                if (mExitWalkable)
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId()
                                        << " standing up to the entry marker " << Pos{ mEntrySpot };
                else
                {
                    // The ground the approach came in over, when there was
                    // an approach; an actor that started seated looks the
                    // nearest walkable ground up now instead.
                    mStepTarget = mStartSeated ? groundSpot(actor, mEntrySpot) : mSeat.mApproachPosition;
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId()
                                        << " standing up to the entry marker " << Pos{ mEntrySpot }
                                        << ", which is off the navmesh, then stepping "
                                        << (mStepTarget - mEntrySpot).length() << " units to " << Pos{ mStepTarget };
                }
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
                    world.moveObject(actor, lerpEased(mSeatSpot, mEntrySpot, mSlideProgress), true);
                    return false;
                }
                world.moveObject(actor, mEntrySpot, true);
                // Every chair and stool exit ends on the same pose, a half
                // turn from the standing one, so the actor steps 180 degrees
                // whichever way it entered -- it stands up facing away from the
                // seat, ready to walk off. Adopt that before the wander AI
                // takes over, or its first idle frame snaps the body round.
                setActorHeading(actor, Misc::normalizeAngle(mSeat.mApproachHeading + osg::PIf));
                if (mExitWalkable)
                    return finish(actor);
                // Mirror of the walk-through: collision is still off, so the
                // actor walks off over whatever made the marker unstandable,
                // and is handed back on ground it can path from.
                beginWalk();
                mStage = Stage::WalkOff;
                return false;
            }
            case Stage::WalkOff:
            {
                if (holdForActor(actor, mStepTarget, duration, "walking off to the ground spot"))
                {
                    // Waited long enough: hand the actor back where it stands
                    // instead, collision on, rather than walk into anyone.
                    if (mActorWait > sActorWaitLimit)
                        return finish(actor);
                    return false;
                }
                mWalkDuration += duration;
                if (walkTowards(actor, mStepTarget, duration, /*solid*/ false, sWalkThroughTolerance)
                    && mWalkDuration < sWalkThroughTimeout)
                    return false;
                actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
                {
                    const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
                    Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " walked off ("
                                        << mWalkEndReason << ") after " << mWalkDuration << "s at " << Pos{ pos }
                                        << ", " << (mStepTarget - pos).length() << " units from the ground spot";
                }
                // The remaining frame's travel, so collision comes back on
                // exactly the spot the navmesh vouched for.
                world.moveObject(actor, mStepTarget, true);
                return finish(actor);
            }
        }
        return true;
    }

    bool AiUseFurniture::finish(const MWWorld::Ptr& actor)
    {
        MWBase::World& world = *MWBase::Environment::get().getWorld();
        // Releases the seat and puts collision back.
        cleanUp(actor);
        const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
        Log(Debug::Info) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " stood up from "
                         << mSeat.mFurniture.getCellRef().getRefId() << " at " << Pos{ position };
        // Safety net: the pocket a chair stands in can be ringed by
        // furniture, and an actor left off the navmesh is done for -- no
        // wander legs, no further seats, for the rest of the session. A
        // visible step onto walkable ground beats that.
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

    bool AiUseFurniture::walkTowards(
        const MWWorld::Ptr& actor, const osg::Vec3f& destination, float duration, bool solid, float tolerance)
    {
        const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
        // Horizontal only: the destination and the actor are routinely a
        // furniture height apart, and that gap is for gravity to close.
        const float distance = osg::Vec2f(destination.x() - position.x(), destination.y() - position.y()).length();
        if (distance <= tolerance)
        {
            mWalkEndReason = "arrived";
            return false;
        }
        if (solid && position.z() > destination.z() + sClimbTolerance)
        {
            mWalkEndReason = "climbed";
            return false;
        }
        if (solid && isBlockedAhead(actor, destination))
        {
            mWalkEndReason = "blocked";
            return false;
        }

        // Facing well away from the destination -- a stand-up leaves the
        // actor facing away from the seat, and the ground to walk off to is
        // usually behind it -- turn on the spot first. Walking while turning
        // would carry the actor the wrong way and read as a stall below.
        if (!facesTowards(actor, destination))
        {
            zTurn(actor, getZAngleToPoint(position, destination));
            actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
            return true;
        }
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
            {
                mWalkEndReason = "stalled";
                return false;
            }
        }
        zTurn(actor, getZAngleToPoint(position, destination));
        actor.getClass().getMovementSettings(actor).mPosition[1] = 1.f;
        return true;
    }

    bool AiUseFurniture::facesTowards(const MWWorld::Ptr& actor, const osg::Vec3f& destination) const
    {
        const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
        const float error
            = Misc::normalizeAngle(getZAngleToPoint(position, destination) - actor.getRefData().getPosition().rot[2]);
        return std::abs(error) <= sWalkTurnFirst;
    }

    bool AiUseFurniture::isBlockedAhead(const MWWorld::Ptr& actor, const osg::Vec3f& destination) const
    {
        MWBase::World& world = *MWBase::Environment::get().getWorld();
        const osg::Vec3f position = actor.getRefData().getPosition().asVec3();
        const osg::Vec3f halfExtents = world.getHalfExtents(actor);
        const float radius = std::max(halfExtents.x(), halfExtents.y());
        osg::Vec3f direction(destination.x() - position.x(), destination.y() - position.y(), 0.f);
        if (direction.normalize() == 0.f)
            return false;
        // The reference position is the actor's feet. Start the sphere with
        // its underside just above them and sweep it a stride ahead, so the
        // floor itself is never a hit but anything the actor could step onto
        // is. Only the world and doors: the sweep starts inside the actor's
        // own capsule, and other actors are handled by the walk itself.
        const osg::Vec3f from = position + osg::Vec3f(0.f, 0.f, sProbeClearance + radius);
        const osg::Vec3f to = from + direction * (sProbeLookAhead + radius);
        const MWPhysics::RayCastingResult hit = world.getRayCasting()->castSphere(
            from, to, radius, MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door);
        if (hit.mHit)
            Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " walk-up blocked by "
                                << (hit.mHitObject.isEmpty() ? std::string("<no object>")
                                                             : hit.mHitObject.getCellRef().getRefId().toDebugString())
                                << " at " << Pos{ hit.mHitPos } << ", sweep from " << Pos{ from } << " to "
                                << Pos{ to };
        return hit.mHit;
    }

    std::optional<ActorFootprint> AiUseFurniture::actorInTheWay(
        const MWWorld::Ptr& actor, const osg::Vec3f& from, const osg::Vec3f& to) const
    {
        const std::vector<ActorFootprint> others = otherActorFootprints(actor, from, sActorSearchRange);
        const float radius = footprintRadius(actor);
        std::optional<std::size_t> hit = findFootprintOnPath(from, to, radius, others);
        if (!hit.has_value())
            hit = findOverlappingFootprint(to, radius, others);
        if (!hit.has_value())
            return std::nullopt;
        return others[*hit];
    }

    bool AiUseFurniture::holdForActor(
        const MWWorld::Ptr& actor, const osg::Vec3f& destination, float duration, std::string_view what)
    {
        const std::optional<ActorFootprint> other
            = actorInTheWay(actor, actor.getRefData().getPosition().asVec3(), destination);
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
        // Walking off is the one leg that cannot give the seat up (it is
        // already given up); the caller decides what to do after the wait.
        if (mActorWait > sActorWaitLimit && mStage != Stage::WalkOff)
            abandon(actor, *other, "stayed in the way");
        return true;
    }

    bool AiUseFurniture::abandon(const MWWorld::Ptr& actor, const ActorFootprint& other, std::string_view why)
    {
        actor.getClass().getMovementSettings(actor).mPosition[1] = 0.f;
        const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
        Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId() << " gives up seat slot "
                            << mSeat.mSlot << " of " << mSeat.mFurniture.getCellRef().getRefId() << ": actor "
                            << other.mActor.getCellRef().getRefId() << " at " << Pos{ other.mPosition } << " " << why
                            << " (actor at " << Pos{ pos } << ", " << distanceIgnoreZ(other.mPosition, pos)
                            << " units apart, entry " << Pos{ mSeat.mEntryPosition } << ")";
        const bool wasNoclip = mCollisionDisabled;
        cleanUp(actor);
        // Given up part-way through a collision-off leg: the actor can be
        // standing in the edge of whatever the solid leg stopped in front of.
        // Same safety net as a stand-up that ends off the navmesh.
        if (wasNoclip && !isOnNavMesh(actor, pos))
        {
            const osg::Vec3f ground = groundSpot(actor, pos);
            Log(Debug::Verbose) << "AiUseFurniture: " << actor.getCellRef().getRefId()
                                << " gave the seat up off the navmesh, moved " << (ground - pos).length()
                                << " units onto it";
            MWBase::Environment::get().getWorld()->moveObject(actor, ground, true);
        }
        return true;
    }

    void AiUseFurniture::beginWalk()
    {
        mWalkEndReason = "timed out";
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

    void AiUseFurniture::disableCollision(const MWWorld::Ptr& actor)
    {
        // Both halves are needed: the world call takes effect this frame,
        // and the flag stops Actors::update from switching collision back on
        // for every living actor next frame, which it does unconditionally.
        // Internal only: the actor stops colliding with the world, but keeps
        // its body, so the player still cannot walk through someone sitting.
        actor.getClass().getCreatureStats(actor).setNoclip(true);
        MWBase::Environment::get().getWorld()->setActorCollisionMode(actor, false, true);
        mCollisionDisabled = true;
        // With collision off the movement solver steers by pitch as well as
        // heading (that is how noclip follows the player's camera), and some
        // references are placed with a pitch (Doc Mitchell's is -4 degrees).
        // Actors stand upright: drop it.
        const ESM::Position& position = actor.getRefData().getPosition();
        if (position.rot[0] != 0.f || position.rot[1] != 0.f)
            MWBase::Environment::get().getWorld()->rotateObject(actor, osg::Vec3f(0.f, 0.f, position.rot[2]));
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
            actor.getClass().getCreatureStats(actor).setNoclip(false);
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
