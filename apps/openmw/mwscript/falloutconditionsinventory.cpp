#include "falloutconditionsinventory.hpp"

#include <components/esm/formid.hpp>

#include "../mwmechanics/falloutinventory.hpp"

namespace MWScript::ConditionInventory
{
    std::optional<double> getItemCount(const MWWorld::Ptr& subject, const ESM::RefId& item)
    {
        const ESM::FormId* formId = item.getIf<ESM::FormId>();
        if (formId == nullptr)
            return 0.0;
        return static_cast<double>(MWMechanics::FalloutInventory::getItemCount(subject, *formId));
    }

    std::optional<double> getWeaponAnimType(const MWWorld::Ptr& subject)
    {
        return static_cast<double>(MWMechanics::FalloutInventory::getWeaponAnimationGroup(subject));
    }

    std::optional<double> getEquipped(const MWWorld::Ptr& subject, const ESM::RefId& item)
    {
        const ESM::FormId* formId = item.getIf<ESM::FormId>();
        if (formId == nullptr)
            return 0.0;
        return MWMechanics::FalloutInventory::isEquipped(subject, *formId) ? 1.0 : 0.0;
    }
}
