// Follow, Escort and Accompany: procedures 45/7 (follow), 8/9 (escort) and
// 27 (accompany) in the game's table. All three keep the actor at its
// target's side, which is what the engine's AiFollow does; escorting (leading
// the target to the package's second location) and the follow distance are
// not reproduced yet, and the log says so.
#include "falloutaiprocedure.hpp"

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/falloutai/procedures.hpp>

#include "../mwworld/class.hpp"

#include "aifollow.hpp"
#include "aisequence.hpp"
#include "creaturestats.hpp"

namespace MWMechanics
{
    namespace
    {
        class FollowProcedure final : public FalloutAiProcedure
        {
        public:
            using FalloutAiProcedure::FalloutAiProcedure;

            void start(const MWWorld::Ptr& actor) override
            {
                const int type = mPlan.mPackage->mData.type;
                if (mPlan.mTarget.isEmpty() || !mPlan.mTarget.getClass().isActor())
                {
                    Log(Debug::Info) << "Fallout packages: " << actor.getCellRef().getRefId() << " "
                                     << mPlan.mPackage->mEditorId << " has no actor to "
                                     << FalloutAI::getPackageTypeName(type) << "; stands";
                    return;
                }
                if (type != ESM4::AIPackage::Type_Follow)
                    Log(Debug::Info) << "Fallout packages: " << actor.getCellRef().getRefId() << " "
                                     << mPlan.mPackage->mEditorId << ": " << FalloutAI::getPackageTypeName(type)
                                     << " runs as a follow (leading to the second location is not supported yet)";
                finishStep(
                    type == ESM4::AIPackage::Type_Accompany ? FalloutAI::sStepAccompany : FalloutAI::sStepFollow);
                // The player cannot be named by RefNum to AiFollow's saved
                // form, but following it live works like any other actor.
                actor.getClass().getCreatureStats(actor).getAiSequence().stack(
                    AiFollow(mPlan.mTarget), actor, /*cancelOther*/ false);
            }

            bool update(const MWWorld::Ptr& /*actor*/, float /*duration*/) override { return false; }
        };
    }

    std::unique_ptr<FalloutAiProcedure> makeFalloutFollowProcedure(const FalloutPackagePlan& plan)
    {
        return std::make_unique<FollowProcedure>(plan);
    }
}
