// Patrol: procedure 38 in the game's table. A patrol walks a chain of
// markers joined by their linked references (XLKR); no loader reads XLKR
// yet, so the actor walks to the first marker (the package's location) and
// stays, and the log says so.
#include "falloutaiprocedure.hpp"

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/falloutai/procedures.hpp>

namespace MWMechanics
{
    namespace
    {
        class PatrolProcedure final : public FalloutAiProcedure
        {
        public:
            using FalloutAiProcedure::FalloutAiProcedure;

            void start(const MWWorld::Ptr& actor) override
            {
                Log(Debug::Info) << "Fallout packages: " << actor.getCellRef().getRefId() << " "
                                 << mPlan.mPackage->mEditorId
                                 << " Patrol: walks to its first marker only (linked references, XLKR, are not loaded)";
            }

            bool update(const MWWorld::Ptr& actor, float /*duration*/) override
            {
                if (!mArrived && travel(actor))
                {
                    mArrived = true;
                    finishStep(FalloutAI::sStepPatrol);
                }
                return false;
            }

        private:
            bool mArrived = false;
        };
    }

    std::unique_ptr<FalloutAiProcedure> makeFalloutPatrolProcedure(const FalloutPackagePlan& plan)
    {
        return std::make_unique<PatrolProcedure>(plan);
    }
}
