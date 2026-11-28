// Dialogue: procedure 10 in the game's table (travel, find the target,
// approach it, talk). The actor walks to the location; starting the
// conversation itself (with the player, or with another actor) is not done
// yet: the procedure stops on the dialogue step and the log says so.
#include "falloutaiprocedure.hpp"

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/falloutai/procedures.hpp>

namespace MWMechanics
{
    namespace
    {
        class DialogueProcedure final : public FalloutAiProcedure
        {
        public:
            using FalloutAiProcedure::FalloutAiProcedure;

            void start(const MWWorld::Ptr& /*actor*/) override {}

            bool update(const MWWorld::Ptr& actor, float /*duration*/) override
            {
                if (mArrived)
                    return false;
                if (!travel(actor))
                    return false;
                mArrived = true;
                finishStep(FalloutAI::sStepDialogue);
                Log(Debug::Info) << "Fallout packages: " << actor.getCellRef().getRefId() << " "
                                 << mPlan.mPackage->mEditorId << " is ready to talk to "
                                 << (mPlan.mTarget.isEmpty() ? std::string("nobody")
                                                             : mPlan.mTarget.getCellRef().getRefId().toDebugString())
                                 << "; a package starting a conversation is not supported yet";
                return false;
            }

        private:
            bool mArrived = false;
        };
    }

    std::unique_ptr<FalloutAiProcedure> makeFalloutDialogueProcedure(const FalloutPackagePlan& plan)
    {
        return std::make_unique<DialogueProcedure>(plan);
    }
}
