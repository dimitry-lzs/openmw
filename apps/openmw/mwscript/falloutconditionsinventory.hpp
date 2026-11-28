#ifndef GAME_SCRIPT_FALLOUTCONDITIONSINVENTORY_H
#define GAME_SCRIPT_FALLOUTCONDITIONSINVENTORY_H

#include <optional>

#include <components/esm/refid.hpp>

#include "../mwworld/ptr.hpp"

namespace MWScript::ConditionInventory
{
    /// GetItemCount (47): how many of @p item (with a form list, of everything in it) @p subject
    /// carries; 0 for something that is no container (Script::GetItemCountConditionFunction).
    std::optional<double> getItemCount(const MWWorld::Ptr& subject, const ESM::RefId& item);

    /// GetWeaponAnimType (108): the animation group of the actor's weapon, 1 when it holds none
    /// (Script::GetWeaponAnimTypeConditionFunction).
    std::optional<double> getWeaponAnimType(const MWWorld::Ptr& subject);

    /// GetEquipped (182): does the actor @p subject wear or hold @p item, or with a form list
    /// anything in it? 0 for anything but an actor (Script::GetEquippedConditionFunction).
    std::optional<double> getEquipped(const MWWorld::Ptr& subject, const ESM::RefId& item);

    /// GetWeaponHealthPerc (500): the condition of the actor's weapon in percent, 100 when it
    /// holds none; 0 for anything but an actor (Script::GetWeaponHealthPercConditionFunction).
    std::optional<double> getWeaponHealthPerc(const MWWorld::Ptr& subject);
}

#endif
