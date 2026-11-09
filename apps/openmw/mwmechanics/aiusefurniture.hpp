#ifndef GAME_MWMECHANICS_AIUSEFURNITURE_H
#define GAME_MWMECHANICS_AIUSEFURNITURE_H

#include <optional>
#include <string_view>

#include "furnitureseats.hpp"
#include "typedaipackage.hpp"

namespace MWMechanics
{
    /// \brief Engine-internal package driving FNV furniture use: path to
    /// walkable ground beside a claimed seat, walk up to its entry marker
    /// (solid until the next stride would touch something, then with
    /// collision off onto the marker itself), turn, play the enter animation
    /// while sliding the actor onto the seat, hold the seated loop for a
    /// while, then exit back onto the marker and -- if the marker is not
    /// ground the actor can stand on -- walk off to the ground the approach
    /// came in over, and hand control back to the package below (normally
    /// the sandbox AiWander that stacked it). Not persisted: on reload the
    /// actor simply resumes wandering.
    class AiUseFurniture final : public TypedAiPackage<AiUseFurniture>
    {
    public:
        /// Furniture collision cuts the navmesh right around the entry spot,
        /// so the approach accepts arrival this far out and a corrective step
        /// covers the rest. Seat selection probes reachability with the same
        /// tolerance, so a seat it accepts is one the approach can reach.
        static constexpr float sEntryTolerance = 48.f;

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
        /// safe to call repeatedly. AiSequence calls this when another
        /// package takes over the front slot while the actor is seated.
        void cleanUp(const MWWorld::Ptr& actor);

    private:
        enum class Stage
        {
            Approach,
            WalkToEntry, // on foot, collision on, stops short of touching anything
            WalkThrough, // on foot, collision off, onto the marker itself
            Turn,
            StepToEntry,
            SitDown,
            Seated,
            StandUp,
            WalkOff, // on foot, collision off, from an unstandable marker to walkable ground
        };

        SeatTarget mSeat;
        Stage mStage = Stage::Approach;
        osg::Vec3f mSlideStart; // where the walked leg ended (may be on furniture)
        osg::Vec3f mEntrySpot; // floor-level stand-up return point
        osg::Vec3f mSeatSpot; // seat position at floor height
        float mApproachDuration = 0.f;
        float mSettleTime = 0.f; // time at rest after turning, before the anims start
        float mSlideProgress = 0.f; // entry<->seat travel, driven by the enter/exit animations
        float mStepDuration = 0.f; // corrective step onto the entry marker
        float mWalkDuration = 0.f; // time spent in the current walked stretch
        float mWalkStall = 0.f; // time spent in it without gaining ground
        float mWalkClosest = 0.f; // best distance to the target reached in it
        const char* mWalkEndReason = ""; // why the walked stretch ended, for the log
        bool mExitWalkable = false; // whether the entry marker can be stood on once collision is back
        osg::Vec3f mStepTarget; // walkable ground the stand-up steps onto when the marker is not
        bool mSeatedLogged = false; // one seated-state diagnostic per sit
        float mRemainingSitTime;
        bool mStartSeated = false;
        bool mCollisionDisabled = false;
        bool mCleanedUp = false;
        float mActorWait = 0.f; // time held still for another actor in the way of a collision-off leg

        /// Walk one step of the way toward a spot no path could be built to.
        /// False once it is within tolerance horizontally, or stops gaining
        /// ground. With \a solid set the leg also ends before the next
        /// stride would touch anything, or once the actor has climbed.
        bool walkTowards(
            const MWWorld::Ptr& actor, const osg::Vec3f& destination, float duration, bool solid, float tolerance);

        /// Whether the actor's heading is close enough to the direction of
        /// a spot to set off toward it.
        bool facesTowards(const MWWorld::Ptr& actor, const osg::Vec3f& destination) const;

        /// Whether a stride ahead along the walk would touch anything the
        /// physics actor could step onto.
        bool isBlockedAhead(const MWWorld::Ptr& actor, const osg::Vec3f& destination) const;

        /// Another actor (the player included) whose body a straight walk
        /// from \a from to \a to would enter, or who stands at \a to.
        std::optional<ActorFootprint> actorInTheWay(
            const MWWorld::Ptr& actor, const osg::Vec3f& from, const osg::Vec3f& to) const;

        /// For a leg walked or glided with collision off: true while another
        /// actor is in the way, with the actor held still. After
        /// sActorWaitLimit the seat is given up (the package is cleaned up;
        /// the caller returns true) -- except while walking off, where the
        /// caller decides.
        bool holdForActor(
            const MWWorld::Ptr& actor, const osg::Vec3f& destination, float duration, std::string_view what);

        /// Give the seat up because of another actor, restoring collision
        /// on walkable ground. Always returns true (the package is over).
        bool abandon(const MWWorld::Ptr& actor, const ActorFootprint& other, std::string_view why);

        /// Reset the progress trackers a walked stretch is bounded by.
        void beginWalk();

        /// Take the actor out of collision until cleanUp puts it back.
        void disableCollision(const MWWorld::Ptr& actor);

        /// Release the seat, restore collision and hand the actor back on
        /// walkable ground. Always returns true (the package is over).
        bool finish(const MWWorld::Ptr& actor);

        /// Whether the actor is standing where the navigator can path from.
        bool isOnNavMesh(const MWWorld::Ptr& actor, const osg::Vec3f& position) const;

        /// Nearest walkable point to a spot the animations end on, so the
        /// actor is not handed back to the wander AI standing off the navmesh.
        osg::Vec3f groundSpot(const MWWorld::Ptr& actor, const osg::Vec3f& position) const;

        /// Adopt the heading the enter/exit animation has just left the body
        /// on, so the actor's facing and the rendered pose agree again.
        void faceApproachHeading(const MWWorld::Ptr& actor) const;
        void faceSeatedHeading(const MWWorld::Ptr& actor) const;
        static void setActorHeading(const MWWorld::Ptr& actor, float heading);

        std::string_view enterGroup() const;
        std::string_view exitGroup() const;
        std::string_view loopGroup() const;
    };
}

#endif
