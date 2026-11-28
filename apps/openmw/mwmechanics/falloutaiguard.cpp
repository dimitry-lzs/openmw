// Guard and Ambush: procedures 41 (guard) and 30 (travel, ambush) in the
// game's table. Both put the actor at the location and keep it there; what
// they do about intruders belongs to detection and combat, which the engine
// does not run for FNV actors yet, and the log says so.
#include "falloutaiprocedure.hpp"

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/falloutai/procedures.hpp>

namespace MWMechanics
{
    namespace
    {
        class GuardProcedure final : public FalloutAiProcedure
        {
        public:
            using FalloutAiProcedure::FalloutAiProcedure;

            void start(const MWWorld::Ptr& actor) override
            {
                Log(Debug::Info) << "Fallout packages: " << actor.getCellRef().getRefId() << " "
                                 << mPlan.mPackage->mEditorId << " "
                                 << FalloutAI::getPackageTypeName(mPlan.mPackage->mData.type)
                                 << ": holds its location; watching for intruders needs detection, not supported yet"
                                 << (mPlan.mNote.empty() ? "" : " (" + mPlan.mNote + ")");
            }

            bool update(const MWWorld::Ptr& actor, float /*duration*/) override
            {
                if (mHolding)
                    return false;
                if (travel(actor))
                {
                    mHolding = true;
                    finishStep(mPlan.mPackage->mData.type == ESM4::AIPackage::Type_Ambush ? FalloutAI::sStepAmbush
                                                                                          : FalloutAI::sStepGuard);
                }
                return false;
            }

        private:
            bool mHolding = false;
        };
    }

    std::unique_ptr<FalloutAiProcedure> makeFalloutGuardProcedure(const FalloutPackagePlan& plan)
    {
        return std::make_unique<GuardProcedure>(plan);
    }
}
