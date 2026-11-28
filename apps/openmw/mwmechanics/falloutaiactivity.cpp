// Eat, Sleep and UseItemAt. Procedures 5 (travel, eat, wander), 4 (travel,
// sleep, wander) and 28 (acquire, travel, use item at) in the game's table.
// The engine has no eating, sleeping or item-use animation step yet: the
// actor goes to the location and then wanders there (the step these
// procedures end on for Eat and Sleep), or stands, and the log says which
// step was left out.
#include "falloutaiprocedure.hpp"

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/falloutai/procedures.hpp>

#include "../mwworld/class.hpp"

#include "aisequence.hpp"
#include "aiwander.hpp"
#include "creaturestats.hpp"

namespace MWMechanics
{
    namespace
    {
        class ActivityProcedure final : public FalloutAiProcedure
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
                if (mArrived)
                    return false;
                if (!travel(actor))
                    return false;
                mArrived = true;
                const int type = mPlan.mPackage->mData.type;
                const int activity = type == ESM4::AIPackage::Type_Eat
                    ? FalloutAI::sStepEat
                    : (type == ESM4::AIPackage::Type_Sleep ? FalloutAI::sStepSleep : FalloutAI::sStepUseItemAt);
                Log(Debug::Info) << "Fallout packages: " << actor.getCellRef().getRefId() << " "
                                 << mPlan.mPackage->mEditorId << " is at its location; the "
                                 << FalloutAI::getPackageTypeName(type)
                                 << " step itself is not supported yet (no eating, sleeping or item use)";
                if (type == ESM4::AIPackage::Type_UseItemAt || mPlan.mRadius <= 0.f)
                {
                    finishStep(activity);
                    return false;
                }
                finishStep(FalloutAI::sStepWander);
                actor.getClass().getCreatureStats(actor).getAiSequence().stack(
                    AiWander(static_cast<int>(mPlan.mRadius), 0, 0, {}, true), actor, /*cancelOther*/ false);
                return false;
            }

        private:
            bool mArrived = false;
        };
    }

    std::unique_ptr<FalloutAiProcedure> makeFalloutActivityProcedure(const FalloutPackagePlan& plan)
    {
        return std::make_unique<ActivityProcedure>(plan);
    }
}
