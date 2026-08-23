#ifndef GAME_MWMECHANICS_AIUSEFURNITURE_H
#define GAME_MWMECHANICS_AIUSEFURNITURE_H

#include <string_view>

#include "furnitureseats.hpp"
#include "typedaipackage.hpp"

namespace MWMechanics
{
    /// \brief Engine-internal package driving FNV furniture use: walk to a
    /// claimed seat's entry marker, turn to the seated heading, then play
    /// the in-place enter animation with collision disabled while sliding
    /// the actor onto the seat, hold the seated loop for a while, then exit,
    /// slide back to the entry spot and hand control back to the package
    /// below (normally the sandbox AiWander that stacked it). Not persisted:
    /// on reload the actor simply resumes wandering.
    class AiUseFurniture final : public TypedAiPackage<AiUseFurniture>
    {
    public:
        /// Furniture collision cuts the navmesh right around the entry spot,
        /// so the approach accepts arrival this far out and a corrective step
        /// covers the rest. Seat selection probes reachability with the same
        /// tolerance, so a seat it accepts is one the approach can reach.
        static constexpr float sEntryTolerance = 48.f;

        /// The seat must already be claimed for this actor by the caller.
        explicit AiUseFurniture(const SeatTarget& seat);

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
            WalkToEntry,
            Turn,
            StepToEntry,
            SitDown,
            Seated,
            StandUp,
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
        osg::Vec3f mPathEnd; // where the approach path ran out, on the navmesh
        osg::Vec3f mExitSpot; // where the exit animation puts the actor down
        bool mSeatedLogged = false; // one seated-state diagnostic per sit
        float mRemainingSitTime;
        bool mCollisionDisabled = false;
        bool mCleanedUp = false;

        /// Walk one step of the way toward a spot no path could be built to,
        /// with collision on. False once it is close enough horizontally.
        bool walkTowards(const MWWorld::Ptr& actor, const osg::Vec3f& destination, float duration);

        /// Reset the progress trackers a walked stretch is bounded by.
        void beginWalk();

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
