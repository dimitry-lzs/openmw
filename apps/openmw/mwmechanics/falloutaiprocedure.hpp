#ifndef GAME_MWMECHANICS_FALLOUTAIPROCEDURE_H
#define GAME_MWMECHANICS_FALLOUTAIPROCEDURE_H

#include <memory>
#include <optional>
#include <string>

#include <osg/Vec3f>

#include "../mwworld/ptr.hpp"

namespace ESM4
{
    struct AIPackage;
}

namespace MWMechanics
{
    /// Where an FNV package sends its actor, worked out by the package
    /// runtime (MWScript::FalloutPackageRuntime) from the package's PLDT, the
    /// actor and the world.
    struct FalloutPackagePlan
    {
        enum class Where
        {
            /// The actor is where the package wants it (its cell, or the spot
            /// it stood on when the package began).
            Here,
            /// A point in the actor's cell (or in the same exterior).
            Point,
            /// A reference or cell elsewhere: the engine cannot walk an actor
            /// through a door yet, so the actor stays.
            OtherCell,
            /// The package names something the engine cannot find (an
            /// object type, a linked reference).
            Unresolved,
        };

        const ESM4::AIPackage* mPackage = nullptr;
        /// The game's procedure type (FalloutAI::getProcedureType).
        int mProcedureType = -1;
        Where mWhere = Where::Here;
        osg::Vec3f mLocation;
        /// The package's radius; 0 means "at the spot".
        float mRadius = 0.f;
        /// The reference the location names, when it names one.
        MWWorld::Ptr mLocationRef;
        /// What mWhere could not resolve, for the log.
        std::string mNote;
        /// The target reference (PTDT), when the package names one.
        MWWorld::Ptr mTarget;
        /// False for creatures: they never sit, and a Sandbox only wanders.
        bool mUsesFurniture = true;
    };

    /// \brief One FNV package running on the engine's AI.
    ///
    /// A package runs as the game's procedure for its type: a few steps in
    /// order (walk to the location, then sit or sandbox or follow there),
    /// ending on "done". Each package type maps those steps onto the engine's
    /// own AI packages (AiTravel, AiWander, AiUseFurniture, AiFollow), which it
    /// stacks on the actor's AiSequence; this object watches them and reports
    /// the step the game would be on.
    class FalloutAiProcedure
    {
    public:
        explicit FalloutAiProcedure(FalloutPackagePlan plan);
        virtual ~FalloutAiProcedure() = default;

        /// The package became the actor's. Called once, before update.
        virtual void start(const MWWorld::Ptr& actor) = 0;

        /// One frame. \return has the procedure reached its last step?
        virtual bool update(const MWWorld::Ptr& actor, float duration) = 0;

        /// Another package takes over. A seated actor gets up the ordinary
        /// way first: \return false while it is still doing so (ask again
        /// next frame), true once the actor's AI is clear.
        virtual bool release(const MWWorld::Ptr& actor, float duration);

        /// The game's step code (FalloutAI::sStepTravel ...).
        int getStep() const { return mStep; }
        bool isDone() const { return mDone; }

        /// Within the package's location radius, as the hold rules ask.
        bool isAtLocation(const MWWorld::Ptr& actor) const;

        const FalloutPackagePlan& getPlan() const { return mPlan; }

        /// What it is doing, for the console listing and the log.
        virtual std::string describe() const;

    protected:
        /// Walk to the plan's location (AiTravel). \return true when there:
        /// within the radius, or the engine's travel package has finished.
        bool travel(const MWWorld::Ptr& actor);
        void finishStep(int nextStep);
        void markDone();

        FalloutPackagePlan mPlan;
        int mStep = 0;
        bool mDone = false;
        bool mTravelling = false;
        float mReleaseTime = 0.f;
    };

    /// The procedure for \a plan's package type.
    std::unique_ptr<FalloutAiProcedure> makeFalloutAiProcedure(const FalloutPackagePlan& plan);

    // One per package family, in a file of its own each.
    std::unique_ptr<FalloutAiProcedure> makeFalloutTravelProcedure(const FalloutPackagePlan& plan);
    std::unique_ptr<FalloutAiProcedure> makeFalloutSandboxProcedure(const FalloutPackagePlan& plan);
    std::unique_ptr<FalloutAiProcedure> makeFalloutActivityProcedure(const FalloutPackagePlan& plan);
    std::unique_ptr<FalloutAiProcedure> makeFalloutFollowProcedure(const FalloutPackagePlan& plan);
    std::unique_ptr<FalloutAiProcedure> makeFalloutGuardProcedure(const FalloutPackagePlan& plan);
    std::unique_ptr<FalloutAiProcedure> makeFalloutPatrolProcedure(const FalloutPackagePlan& plan);
    std::unique_ptr<FalloutAiProcedure> makeFalloutDialogueProcedure(const FalloutPackagePlan& plan);
    std::unique_ptr<FalloutAiProcedure> makeFalloutUnsupportedProcedure(const FalloutPackagePlan& plan);

    /// Take every engine AI package off \a actor, getting it off a seat first
    /// if it is on one (collision back on, on walkable ground).
    void clearFalloutActorAi(const MWWorld::Ptr& actor);

    /// The furniture package in front of \a actor's AI, if any: what the
    /// sit conditions (GetSitting, IsCurrentFurnitureRef ...) read.
    class AiUseFurniture;
    const AiUseFurniture* getFalloutFurniturePackage(const MWWorld::Ptr& actor);
}

#endif
