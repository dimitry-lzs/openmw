#include "falloutaiprocedure.hpp"

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/falloutai/procedures.hpp>

#include "../mwworld/class.hpp"

#include "aisequence.hpp"
#include "aitravel.hpp"
#include "aiusefurniture.hpp"
#include "creaturestats.hpp"

namespace MWMechanics
{
    namespace
    {
        /// How close counts as "at the spot" for a package with no radius:
        /// AiTravel's own end tolerance.
        constexpr float sArrivalTolerance = 64.f;
        /// The longest a stand-up is waited for before the actor is simply
        /// taken off the seat.
        constexpr float sMaxReleaseTime = 10.f;

        AiSequence& sequenceOf(const MWWorld::Ptr& actor)
        {
            return actor.getClass().getCreatureStats(actor).getAiSequence();
        }
    }

    FalloutAiProcedure::FalloutAiProcedure(FalloutPackagePlan plan)
        : mPlan(std::move(plan))
    {
        const std::span<const int> steps = FalloutAI::getProcedureSteps(mPlan.mProcedureType);
        mStep = steps.empty() ? FalloutAI::sStepDone : steps.front();
    }

    bool FalloutAiProcedure::release(const MWWorld::Ptr& actor, float duration)
    {
        AiSequence& sequence = sequenceOf(actor);
        if (AiUseFurniture* furniture = sequence.getFrontPackage<AiUseFurniture>())
        {
            // Get up the ordinary way: the exit animation carries the body off
            // the seat, and the furniture package removes itself once done.
            mReleaseTime += duration;
            if (mReleaseTime < sMaxReleaseTime && furniture->getSitState() != 0)
            {
                furniture->standUp();
                return false;
            }
        }
        clearFalloutActorAi(actor);
        return true;
    }

    bool FalloutAiProcedure::isAtLocation(const MWWorld::Ptr& actor) const
    {
        switch (mPlan.mWhere)
        {
            case FalloutPackagePlan::Where::Here:
                return true;
            case FalloutPackagePlan::Where::Point:
            {
                const float reach = std::max(mPlan.mRadius, sArrivalTolerance);
                const osg::Vec3f offset = actor.getRefData().getPosition().asVec3() - mPlan.mLocation;
                return osg::Vec2f(offset.x(), offset.y()).length() <= reach;
            }
            case FalloutPackagePlan::Where::OtherCell:
            case FalloutPackagePlan::Where::Unresolved:
                return false;
        }
        return false;
    }

    std::string FalloutAiProcedure::describe() const
    {
        std::string text = "step " + std::to_string(mStep);
        if (mDone)
            text += " (done)";
        if (!mPlan.mNote.empty())
            text += "; " + mPlan.mNote;
        return text;
    }

    bool FalloutAiProcedure::travel(const MWWorld::Ptr& actor)
    {
        if (mPlan.mWhere != FalloutPackagePlan::Where::Point)
            return true;
        if (isAtLocation(actor))
        {
            if (mTravelling)
                sequenceOf(actor).removePackagesById(AiPackageTypeId::Travel);
            mTravelling = false;
            return true;
        }
        AiSequence& sequence = sequenceOf(actor);
        if (!mTravelling)
        {
            mTravelling = true;
            sequence.stack(AiTravel(mPlan.mLocation.x(), mPlan.mLocation.y(), mPlan.mLocation.z(), false), actor,
                /*cancelOther*/ false);
            return false;
        }
        // AiTravel takes itself off once it is as close as it gets.
        if (!sequence.hasPackage(AiPackageTypeId::Travel))
        {
            mTravelling = false;
            return true;
        }
        return false;
    }

    void FalloutAiProcedure::finishStep(int nextStep)
    {
        mStep = nextStep;
        if (nextStep == FalloutAI::sStepDone)
            mDone = true;
    }

    void FalloutAiProcedure::markDone()
    {
        finishStep(FalloutAI::sStepDone);
    }

    std::unique_ptr<FalloutAiProcedure> makeFalloutAiProcedure(const FalloutPackagePlan& plan)
    {
        using P = ESM4::AIPackage;
        switch (plan.mPackage == nullptr ? -1 : plan.mPackage->mData.type)
        {
            case P::Type_Travel:
            case P::Type_FleeNotCombat:
            case P::Type_Find:
                return makeFalloutTravelProcedure(plan);
            case P::Type_Wander:
            case P::Type_Sandbox:
                return makeFalloutSandboxProcedure(plan);
            case P::Type_Eat:
            case P::Type_Sleep:
            case P::Type_UseItemAt:
                return makeFalloutActivityProcedure(plan);
            case P::Type_Follow:
            case P::Type_Escort:
            case P::Type_Accompany:
                return makeFalloutFollowProcedure(plan);
            case P::Type_Guard:
            case P::Type_Ambush:
                return makeFalloutGuardProcedure(plan);
            case P::Type_Patrol:
                return makeFalloutPatrolProcedure(plan);
            case P::Type_Dialogue:
                return makeFalloutDialogueProcedure(plan);
            default:
                return makeFalloutUnsupportedProcedure(plan);
        }
    }

    void clearFalloutActorAi(const MWWorld::Ptr& actor)
    {
        AiSequence& sequence = sequenceOf(actor);
        if (AiUseFurniture* furniture = sequence.getFrontPackage<AiUseFurniture>())
            furniture->interrupt(actor);
        sequence.clear();
    }

    const AiUseFurniture* getFalloutFurniturePackage(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty() || !actor.getClass().isActor())
            return nullptr;
        return sequenceOf(actor).getFrontPackage<AiUseFurniture>();
    }
}
