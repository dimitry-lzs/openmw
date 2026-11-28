// Wander and Sandbox. Procedures 1 (travel, wander) and 37 (travel,
// sandbox) in the game's table: the actor goes to the location if it is not
// there, then stays there for good -- neither ends of its own accord.
//
// The stay is the engine's AiWander, exactly as the furniture, navmesh and
// NPC fidelity milestones measured it: the same radius rule
// (ESM4::getWanderParameters), the same "No X" mask, stacked the same way.
#include "falloutaiprocedure.hpp"

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/esm4/wanderpackage.hpp>
#include <components/falloutai/procedures.hpp>

#include "../mwworld/class.hpp"

#include "aisequence.hpp"
#include "aiwander.hpp"
#include "creaturestats.hpp"

namespace MWMechanics
{
    namespace
    {
        class SandboxProcedure final : public FalloutAiProcedure
        {
        public:
            using FalloutAiProcedure::FalloutAiProcedure;

            void start(const MWWorld::Ptr& actor) override
            {
                // Already there (the usual case: near the current location,
                // in the actor's own cell): stay from the first frame, as the
                // engine always did.
                if (isAtLocation(actor) || mPlan.mWhere != FalloutPackagePlan::Where::Point)
                    stay(actor);
            }

            bool update(const MWWorld::Ptr& actor, float /*duration*/) override
            {
                if (mStaying)
                    return false;
                if (travel(actor))
                    stay(actor);
                return false;
            }

        private:
            void stay(const MWWorld::Ptr& actor)
            {
                mStaying = true;
                const bool sandbox = mPlan.mPackage->mData.type == ESM4::AIPackage::Type_Sandbox;
                finishStep(sandbox ? FalloutAI::sStepSandbox : FalloutAI::sStepWander);
                const std::optional<ESM4::WanderSelection> wander = ESM4::getWanderParameters(*mPlan.mPackage);
                if (!wander.has_value())
                {
                    Log(Debug::Verbose) << "ESM4 AI: " << actor.getCellRef().getRefId() << " "
                                        << mPlan.mPackage->mEditorId << " has no radius to wander in; stands";
                    return;
                }
                MWMechanics::AiWander aiWander(
                    wander->mRadius, /*duration*/ 0, /*timeOfDay*/ 0, /*idle*/ {}, /*repeat*/ true);
                if (wander->mIsSandbox && mPlan.mUsesFurniture)
                    aiWander.setFonvSandbox(wander->mSandboxFlags);
                if (mPlan.mUsesFurniture)
                    Log(Debug::Verbose) << "ESM4 AI: " << actor.getCellRef().getRefId()
                                        << " wanders r=" << wander->mRadius << " sandbox=" << wander->mIsSandbox
                                        << " flags=" << wander->mSandboxFlags;
                else
                    Log(Debug::Verbose) << "ESM4 AI: creature " << actor.getCellRef().getRefId()
                                        << " wanders r=" << wander->mRadius;
                actor.getClass().getCreatureStats(actor).getAiSequence().stack(aiWander, actor, /*cancelOther*/ false);
            }

            bool mStaying = false;
        };
    }

    std::unique_ptr<FalloutAiProcedure> makeFalloutSandboxProcedure(const FalloutPackagePlan& plan)
    {
        return std::make_unique<SandboxProcedure>(plan);
    }
}
