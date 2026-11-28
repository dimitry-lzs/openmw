// Travel (and the two types that run as a travel here: Find without a
// target, FleeNotCombat). Procedure 0 in the game's table: travel, done.
//
// A Travel whose location is a piece of furniture ends on it: the game walks
// the actor to the furniture's closest free marker and sits it down, and the
// travel step counts as done once it is sitting (HighProcess::
// UpdateActorStateWithOptions in the reference project; Wander and Sandbox
// are excepted there, they use furniture their own way). Doc Mitchell's
// fallback package is such a travel, to the chair beside the bed.
#include "falloutaiprocedure.hpp"

#include <components/debug/debuglog.hpp>
#include <components/detournavigator/navigatorutils.hpp>
#include <components/esm4/loadfurn.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/falloutai/procedures.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"

#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"

#include "aisequence.hpp"
#include "aiusefurniture.hpp"
#include "creaturestats.hpp"
#include "furnitureseats.hpp"

namespace MWMechanics
{
    namespace
    {
        constexpr float sSeatSearchSlack = 256.f;
        // As the sandbox wander searches: no further from the entry marker
        // than the furniture package will walk the difference.
        const osg::Vec3f sSeatGroundExtents(
            AiUseFurniture::sMaxEntryGap, AiUseFurniture::sMaxEntryGap, AiUseFurniture::sMaxEntryStep);

        bool isFurniture(const MWWorld::Ptr& ptr)
        {
            return !ptr.isEmpty() && ptr.getType() == ESM4::Furniture::sRecordId;
        }

        float distanceTo(const MWWorld::Ptr& actor, const osg::Vec3f& point)
        {
            return (actor.getRefData().getPosition().asVec3() - point).length();
        }

        /// The seat of \a furniture the actor should take: the one it already
        /// sits in, or the nearest free one with walkable ground beside its
        /// entry marker. \a startSeated is set for the first.
        std::optional<SeatTarget> chooseSeat(
            const MWWorld::Ptr& actor, const MWWorld::Ptr& furniture, bool& startSeated)
        {
            FurnitureSeats& seats = FurnitureSeats::instance();
            if (std::optional<SeatTarget> under = seats.findSeatUnderActor(actor);
                under.has_value() && under->mFurniture == furniture)
            {
                startSeated = true;
                return under;
            }
            startSeated = false;
            const float radius = distanceTo(actor, furniture.getRefData().getPosition().asVec3()) + sSeatSearchSlack;
            MWBase::World& world = *MWBase::Environment::get().getWorld();
            for (SeatTarget& seat : seats.findFreeSeats(actor, radius, 64))
            {
                if (seat.mFurniture != furniture)
                    continue;
                std::optional<osg::Vec3f> ground = DetourNavigator::findNearestNavMeshPosition(*world.getNavigator(),
                    world.getPathfindingAgentBounds(actor), seat.mEntryPosition, sSeatGroundExtents,
                    DetourNavigator::Flag_walk);
                if (!ground.has_value())
                    continue;
                const osg::Vec3f gap = *ground - seat.mEntryPosition;
                if (osg::Vec2f(gap.x(), gap.y()).length() > AiUseFurniture::sMaxEntryGap)
                    continue;
                seat.mApproachPosition = *ground;
                return seat;
            }
            return std::nullopt;
        }

        class TravelProcedure final : public FalloutAiProcedure
        {
        public:
            using FalloutAiProcedure::FalloutAiProcedure;

            void start(const MWWorld::Ptr& actor) override
            {
                if (mPlan.mWhere == FalloutPackagePlan::Where::OtherCell
                    || mPlan.mWhere == FalloutPackagePlan::Where::Unresolved)
                    Log(Debug::Info) << "Fallout packages: " << actor.getCellRef().getRefId() << " "
                                     << mPlan.mPackage->mEditorId << " does not move: " << mPlan.mNote;
            }

            bool update(const MWWorld::Ptr& actor, float /*duration*/) override
            {
                if (mDone)
                {
                    // Seated at the end of the travel: hold the seat until
                    // another package takes over.
                    return true;
                }
                if (mPlan.mUsesFurniture && isFurniture(mPlan.mLocationRef)
                    && mPlan.mWhere != FalloutPackagePlan::Where::OtherCell)
                    return sitDown(actor);
                if (travel(actor))
                {
                    markDone();
                    return true;
                }
                return false;
            }

            std::string describe() const override
            {
                std::string text = FalloutAiProcedure::describe();
                if (mSeated)
                    text += "; seated on " + mPlan.mLocationRef.getCellRef().getRefId().toDebugString();
                return text;
            }

        private:
            bool sitDown(const MWWorld::Ptr& actor)
            {
                AiSequence& sequence = actor.getClass().getCreatureStats(actor).getAiSequence();
                if (!mSeatAsked)
                {
                    mSeatAsked = true;
                    bool startSeated = false;
                    std::optional<SeatTarget> seat = chooseSeat(actor, mPlan.mLocationRef, startSeated);
                    if (!seat.has_value())
                    {
                        // No free marker the actor can stand at: walk up to
                        // the furniture and stop there.
                        Log(Debug::Info) << "Fallout packages: " << actor.getCellRef().getRefId() << " "
                                         << mPlan.mPackage->mEditorId << ": no free seat on "
                                         << mPlan.mLocationRef.getCellRef().getRefId() << ", travelling to it";
                        mPlan.mLocationRef = MWWorld::Ptr();
                        return false;
                    }
                    Log(Debug::Info) << "Fallout packages: " << actor.getCellRef().getRefId() << " "
                                     << mPlan.mPackage->mEditorId << " takes seat slot " << seat->mSlot << " of "
                                     << seat->mFurniture.getCellRef().getRefId()
                                     << (startSeated ? " (already on it)" : "");
                    FurnitureSeats::instance().claim(*seat, actor);
                    AiUseFurniture furniture(*seat, startSeated);
                    furniture.setHoldSeat(true);
                    sequence.stack(furniture, actor, /*cancelOther*/ false);
                    return false;
                }
                const AiUseFurniture* furniture = sequence.getFrontPackage<AiUseFurniture>();
                if (furniture == nullptr)
                {
                    // The furniture package gave up (the way to the seat is
                    // blocked): the game counts a failed path as arrived.
                    markDone();
                    return true;
                }
                if (furniture->getSitState() == 4)
                {
                    mSeated = true;
                    markDone();
                    return true;
                }
                return false;
            }

            bool mSeatAsked = false;
            bool mSeated = false;
        };
    }

    std::unique_ptr<FalloutAiProcedure> makeFalloutTravelProcedure(const FalloutPackagePlan& plan)
    {
        return std::make_unique<TravelProcedure>(plan);
    }
}
