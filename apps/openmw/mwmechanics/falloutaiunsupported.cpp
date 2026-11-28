// UseWeapon and CastMagic (and any type the table does not know): they need
// combat, which the engine does not run for FNV actors yet. The actor stands
// where it is, and the log says why.
#include "falloutaiprocedure.hpp"

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/falloutai/procedures.hpp>

namespace MWMechanics
{
    namespace
    {
        class UnsupportedProcedure final : public FalloutAiProcedure
        {
        public:
            using FalloutAiProcedure::FalloutAiProcedure;

            void start(const MWWorld::Ptr& actor) override
            {
                Log(Debug::Info) << "Fallout packages: " << actor.getCellRef().getRefId() << " "
                                 << (mPlan.mPackage != nullptr ? mPlan.mPackage->mEditorId : std::string("?")) << " "
                                 << FalloutAI::getPackageTypeName(
                                        mPlan.mPackage != nullptr ? mPlan.mPackage->mData.type : -1)
                                 << " needs combat, not supported yet; stands";
            }

            bool update(const MWWorld::Ptr& /*actor*/, float /*duration*/) override { return false; }
        };
    }

    std::unique_ptr<FalloutAiProcedure> makeFalloutUnsupportedProcedure(const FalloutPackagePlan& plan)
    {
        return std::make_unique<UnsupportedProcedure>(plan);
    }
}
