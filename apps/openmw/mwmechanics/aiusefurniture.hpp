#ifndef GAME_MWMECHANICS_AIUSEFURNITURE_H
#define GAME_MWMECHANICS_AIUSEFURNITURE_H

#include <optional>
#include <string_view>

#include "furnitureseats.hpp"
#include "typedaipackage.hpp"

namespace MWMechanics
{
    /// \brief Engine-internal package driving FNV furniture use, the way the
    /// game's own data lays it out: walk to the seat's entry marker, turn to
    /// its heading, and let the enter animation do the rest -- its root track
    /// is what carries the body from the marker onto the seat, around the
    /// corner of a booth table or in from beside a stool. Hold the seated loop
    /// for a while, then the exit animation's track carries the body back to
    /// the marker, and control returns to the package below (normally the
    /// sandbox AiWander that stacked it).
    ///
    /// The actor is solid for every step it walks. Collision is off only
    /// while an enter or exit animation has hold of the body, and while it is
    /// seated: the animations are authored against the furniture and pass the
    /// legs through its edge by design. A seat whose marker cannot be walked
    /// to is never taken (see sMaxEntryGap). Not persisted: on reload the
    /// actor simply resumes wandering.
    class AiUseFurniture final : public TypedAiPackage<AiUseFurniture>
    {
    public:
        /// How close to its destination the pathed approach has to end. The
        /// destination is navmesh beside the marker, so it can be reached.
        static constexpr float sApproachTolerance = 16.f;
        /// The furthest a seat's entry marker may lie from walkable ground
        /// for the seat to be usable, and the furthest from the marker an
        /// enter animation may start. Furniture cuts the navmesh a body's
        /// width back from its edge, which regularly leaves a marker a few
        /// units outside it; a marker further out than this is behind
        /// something (the booth against the saloon's back wall has its entry
        /// inside the next booth), and getting to it means walking through
        /// that.
        static constexpr float sMaxEntryGap = 40.f;
        /// The same, vertically: a marker on another level is not this seat's floor.
        static constexpr float sMaxEntryStep = 24.f;

        /// Debugging aid for filming: OPENMW_FNV_SIT_SECONDS in the
        /// environment fixes how long a sit lasts (20 to 90 seconds
        /// otherwise) and how long the sandbox rests before the next one, so
        /// one short run holds several sit-down/stand-up pairs.
        static std::optional<float> debugSitSeconds();

        /// The seat must already be claimed for this actor by the caller.
        /// \a startSeated skips the approach: the actor is put straight
        /// onto the seat, for one the content placed there to begin with.
        explicit AiUseFurniture(const SeatTarget& seat, bool startSeated = false);

        bool execute(const MWWorld::Ptr& actor, CharacterController& characterController, AiState& state,
            float duration) override;

        static constexpr AiPackageTypeId getTypeId() { return AiPackageTypeId::UseFurniture; }

        static constexpr Options makeDefaultOptions()
        {
            AiPackage::Options options;
            options.mPriority = 0; // lands in front of the sandbox wander; any later stack preempts
            options.mUseVariableSpeed = true;
            options.mShouldCancelPreviousAi = false;
            return options;
        }

        osg::Vec3f getDestination(const MWWorld::Ptr& actor) const override { return mSeat.mApproachPosition; }

        /// Release the seat, stop the seated animation and restore collision;
        /// safe to call repeatedly.
        void cleanUp(const MWWorld::Ptr& actor);

        /// Another package takes over the front slot: clean up, and if the
        /// body was on its way onto the seat, on it or on its way off, put it
        /// on walkable ground. With collision back on it cannot stay inside
        /// the furniture, and the package taking over paths from where it is.
        void interrupt(const MWWorld::Ptr& actor);

        /// FNV packages that send an actor to a piece of furniture (a Travel
        /// whose location is a chair) keep it seated until the package
        /// changes, instead of standing it up after a while.
        void setHoldSeat(bool hold) { mHoldSeat = hold; }
        /// Stand up the ordinary way, through the exit animation, as soon as
        /// the actor is seated (or at once, if it already is).
        void standUp()
        {
            mHoldSeat = false;
            mRemainingSitTime = 0.f;
        }

        /// The game's sit/sleep states as far as this package goes: 0 not
        /// sitting (still walking up), 2 about to sit (turning to the seat,
        /// the enter animation), 4 sitting, 5 getting up (SIT_SLEEP_STATE in
        /// the reference project).
        int getSitState() const;
        const SeatTarget& getSeat() const { return mSeat; }

        /// For an actor whose furniture package was taken away without being
        /// run again (a script removing packages): the package could not put
        /// collision back or get the body off the seat, so do both.
        static void restoreStranded(const MWWorld::Ptr& actor);

    private:
        enum class Stage
        {
            Approach, // pathed, to walkable ground beside the entry marker
            StepToMarker, // on foot and solid, the last stretch onto the marker
            Turn, // to the facing the enter animation opens on
            SitDown, // collision off; the enter animation's root track moves the body
            Seated,
            StandUp, // the exit animation's root track moves the body back
            WalkOff, // collision off; only where the marker is not ground the actor can stand on
        };

        SeatTarget mSeat;
        Stage mStage = Stage::Approach;
        osg::Vec3f mEnterStart; // where the actor stood when the enter animation began
        osg::Vec3f mSeatSpot; // where the enter animation put the actor
        osg::Vec3f mExitSpot; // where the exit animation puts the actor
        osg::Vec3f mStepTarget; // walkable ground at the exit spot, or the nearest to it
        float mApproachDuration = 0.f;
        osg::Vec3f mApproachMark; // where the pathed approach last made headway
        float mApproachStall = 0.f; // time on the path since then
        bool mApproachMarked = false;
        float mSettleTime = 0.f; // time at rest after turning, before the animation starts
        float mAnimationTime = 0.f; // time since the current enter or exit animation was asked for
        bool mAnimationSeen = false; // whether it has been seen playing
        bool mNoGroundLogged = false; // one "nowhere to stand up to" diagnostic per sit
        float mWalkDuration = 0.f; // time spent in the current walked stretch
        float mWalkStall = 0.f; // time spent in it without gaining ground
        float mWalkClosest = 0.f; // best distance to the target reached in it
        float mWalkLastDistance = 0.f; // how far from the target it was a frame ago
        bool mWalkMeasured = false; // whether that is known yet
        SpeedSampler mWalkSpeed; // the speed it is measured to be closing on the target at
        float mWalkCommandTime = 0.f; // how long it has been told to walk forward in this stretch
        osg::Vec3f mPaceLastPosition; // where the pathed approach was a frame ago
        bool mPaceMeasured = false; // whether that is known yet
        SpeedSampler mPace; // the speed the pathed approach is measured to be moving at
        osg::Vec3f mPlaced; // where this package last put the body (while it moves it itself)
        bool mBraking = false; // told to stop, and coming to rest
        float mBrakeTime = 0.f;
        const char* mWalkEndReason = ""; // why the walked stretch ended, for the log
        bool mSeatedLogged = false; // one seated-state diagnostic per sit
        float mRemainingSitTime;
        bool mStartSeated = false;
        bool mHoldSeat = false;
        bool mCollisionDisabled = false;
        bool mCleanedUp = false;
        float mActorWait = 0.f; // time held still for another actor in the way

        /// Walk one step of the way toward a spot, solid. False once it is
        /// within tolerance horizontally, stops gaining ground, has climbed
        /// onto something, or has come up to something in the way.
        bool walkTowards(const MWWorld::Ptr& actor, const osg::Vec3f& destination, float duration, float tolerance,
            bool solid = true);

        /// Whether the actor's heading is close enough to the direction of
        /// a spot to set off toward it.
        bool facesTowards(const MWWorld::Ptr& actor, const osg::Vec3f& destination) const;

        /// How far along the walk the body can go before it touches anything
        /// the physics actor could step onto; no limit when a stride ahead is
        /// clear.
        float clearAhead(const MWWorld::Ptr& actor, const osg::Vec3f& destination) const;

        /// Another actor (the player included) whose body a straight line
        /// from \a from to \a to would enter, or who stands at \a to.
        /// \a ignoreSeatHolders leaves out actors that hold a seat of their
        /// own: someone sitting on the next cushion is beside the way onto
        /// this one, not in it.
        std::optional<ActorFootprint> actorInTheWay(
            const MWWorld::Ptr& actor, const osg::Vec3f& from, const osg::Vec3f& to, bool ignoreSeatHolders) const;

        /// True while another actor is in the way of \a destination, with
        /// the actor held still. After sActorWaitLimit the seat is given up
        /// (the package is cleaned up; the caller returns true) -- except
        /// while walking off, where the caller decides.
        bool holdForActor(const MWWorld::Ptr& actor, const osg::Vec3f& destination, float duration,
            std::string_view what, bool ignoreSeatHolders);

        /// Give the seat up, saying why. Always returns true (the package is over).
        bool abandon(const MWWorld::Ptr& actor, std::string_view why);

        /// Reset the progress trackers a walked stretch is bounded by.
        /// \a speed is how fast the body is moving as the stretch begins.
        void beginWalk(float speed);

        /// Whether something other than this package has moved the actor: it
        /// is in another space than the furniture, or further than \a reach
        /// from \a expected, where the package has it. A script or a test rig
        /// teleports actors; the package must not drag one back.
        bool movedFromOutside(const MWWorld::Ptr& actor, const osg::Vec3f& expected, float reach) const;

        /// The actor was moved from outside: say so and end the package where
        /// the actor now is. Always returns true (the package is over).
        bool giveUpWhereMoved(const MWWorld::Ptr& actor, const osg::Vec3f& expected);

        /// Move the body with collision off, remembering where it was put.
        void place(const MWWorld::Ptr& actor, const osg::Vec3f& position);

        /// Take the actor out of collision until cleanUp puts it back.
        void disableCollision(const MWWorld::Ptr& actor);

        /// Put the actor on the seat in the seated loop.
        void sitOnSeat(const MWWorld::Ptr& actor);

        /// Release the seat, restore collision and hand the actor back.
        /// Always returns true (the package is over).
        bool finish(const MWWorld::Ptr& actor);

        /// How much further the actor travels once told to stop.
        float stoppingDistance(const MWWorld::Ptr& actor) const;

        /// Put an actor that is not standing where the navigator can path
        /// from onto the nearest walkable ground.
        void returnToGround(const MWWorld::Ptr& actor) const;

        /// Put an actor onto the nearest walkable ground, wherever it stands.
        static void putOnGround(const MWWorld::Ptr& actor);

        /// Whether the actor is standing where the navigator can path from.
        bool isOnNavMesh(const MWWorld::Ptr& actor, const osg::Vec3f& position) const;

        /// Nearest walkable point to a spot, if there is any nearby.
        std::optional<osg::Vec3f> groundSpot(const MWWorld::Ptr& actor, const osg::Vec3f& position) const;

        /// Walkable ground for an actor that stands up at a spot: the spot
        /// itself where the navmesh reaches it, and otherwise ground a step
        /// or two off, preferring what a straight step reaches without
        /// passing through anything. Empty when there is none in reach.
        std::optional<osg::Vec3f> wayOffGround(const MWWorld::Ptr& actor, const osg::Vec3f& position) const;

        /// Where to walk to from \a from so as to end up standing clear on
        /// the walkable ground found at \a ground: a few steps past it, in
        /// the same direction, where that is walkable and the way is clear,
        /// and otherwise \a ground itself.
        osg::Vec3f clearOfTheEdge(const MWWorld::Ptr& actor, const osg::Vec3f& from, const osg::Vec3f& ground) const;

        /// Whether a body walking straight from one spot to another would
        /// pass through anything solid.
        bool isStraightWayClear(const MWWorld::Ptr& actor, const osg::Vec3f& from, const osg::Vec3f& to) const;

        /// How far an animation group's root track has carried the body, as a
        /// world-space displacement: up to the frame it is on while it plays
        /// (\a whole unset), or over the whole group. The track is authored
        /// in the entry marker's frame, so the actor's own heading plays no
        /// part. Empty when the actor has no such track.
        std::optional<osg::Vec3f> rootTravel(const MWWorld::Ptr& actor, std::string_view group, bool whole) const;

        static void setActorHeading(const MWWorld::Ptr& actor, float heading);

        std::string_view enterGroup() const;
        std::string_view exitGroup() const;
        std::string_view loopGroup() const;
    };
}

#endif
