#include "falloutconditionspackages.hpp"

#include <algorithm>

#include <components/esm4/loadflst.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/falloutai/procedures.hpp>

#include "../mwmechanics/aiusefurniture.hpp"
#include "../mwmechanics/falloutaiprocedure.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"

#include "falloutpackages.hpp"
#include "falloutscripts.hpp"

namespace MWScript::ConditionPackages
{
    // Script::Get...ConditionFunction in the reference project
    // (tesconditionfunctions.cpp), one per function below.

    namespace
    {
        bool isActor(const MWWorld::Ptr& ptr)
        {
            return !ptr.isEmpty() && ptr.getClass().isActor();
        }
    }

    double getIsCurrentPackage(FalloutScripts& scripts, const MWWorld::Ptr& actor, const ESM::RefId& package)
    {
        if (!isActor(actor) || package.empty())
            return 0.0;
        const ESM4::AIPackage* current = scripts.getPackages().getCurrentPackage(actor);
        return current != nullptr && ESM::RefId(current->mId) == package ? 1.0 : 0.0;
    }

    double getCurrentAIPackage(FalloutScripts& scripts, const MWWorld::Ptr& actor)
    {
        if (!isActor(actor))
            return 0.0;
        const ESM4::AIPackage* current = scripts.getPackages().getCurrentPackage(actor);
        if (current == nullptr)
            return 0.0;
        return FalloutAI::getCurrentAIPackageValue(current->mData.type);
    }

    double getCurrentAIProcedure(FalloutScripts& scripts, const MWWorld::Ptr& actor)
    {
        if (!isActor(actor))
            return 0.0;
        const int step = scripts.getPackages().getCurrentStep(actor);
        if (step < 0)
            return 0.0;
        return FalloutAI::getCurrentAIProcedureValue(step);
    }

    double getRestrained(FalloutScripts& scripts, const MWWorld::Ptr& actor)
    {
        return isActor(actor) && scripts.getPackages().isRestrained(actor) ? 1.0 : 0.0;
    }

    double getSitting(const MWWorld::Ptr& actor)
    {
        const MWMechanics::AiUseFurniture* furniture = MWMechanics::getFalloutFurniturePackage(actor);
        if (furniture == nullptr)
            return 0.0;
        // The game's sit states fold into four answers: want to sit and
        // waiting for the animation answer 2, sitting 3, want to stand 4.
        switch (furniture->getSitState())
        {
            case 2:
                return 2.0;
            case 4:
                return 3.0;
            case 5:
                return 4.0;
        }
        return 0.0;
    }

    double getSleeping(const MWWorld::Ptr& /*actor*/)
    {
        return 0.0;
    }

    double getFurnitureMarkerId(const MWWorld::Ptr& actor)
    {
        const MWMechanics::AiUseFurniture* furniture = MWMechanics::getFalloutFurniturePackage(actor);
        return furniture == nullptr ? 0.0 : static_cast<double>(furniture->getSeat().mSlot);
    }

    double isCurrentFurnitureRef(const MWWorld::Ptr& actor, const MWWorld::Ptr& furniture)
    {
        const MWMechanics::AiUseFurniture* package = MWMechanics::getFalloutFurniturePackage(actor);
        return package != nullptr && !furniture.isEmpty() && package->getSeat().mFurniture == furniture ? 1.0 : 0.0;
    }

    double isCurrentFurnitureObj(FalloutScripts& scripts, const MWWorld::Ptr& actor, const ESM::RefId& object)
    {
        const MWMechanics::AiUseFurniture* package = MWMechanics::getFalloutFurniturePackage(actor);
        if (package == nullptr || object.empty() || package->getSeat().mFurniture.isEmpty())
            return 0.0;
        const ESM::RefId base = package->getSeat().mFurniture.getCellRef().getRefId();
        if (base == object)
            return 1.0;
        if (const ESM4::FormIdList* list = scripts.getStore().get<ESM4::FormIdList>().search(object))
        {
            const bool listed = std::any_of(list->mObjects.begin(), list->mObjects.end(),
                [&](const ESM::FormId& id) { return ESM::RefId(id) == base; });
            return listed ? 1.0 : 0.0;
        }
        return 0.0;
    }
}
