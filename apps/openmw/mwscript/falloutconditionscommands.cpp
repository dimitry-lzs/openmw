#include "falloutconditionscommands.hpp"

#include <components/esm4/loadacti.hpp>
#include <components/esm4/loadcont.hpp>
#include <components/esm4/loaddoor.hpp>
#include <components/esm4/loadterm.hpp>

#include "../mwworld/class.hpp"

#include "falloutcommands.hpp"
#include "falloutscripts.hpp"

namespace MWScript::ConditionCommands
{
    namespace
    {
        double boolean(bool value)
        {
            return value ? 1.0 : 0.0;
        }

        bool isActor(const MWWorld::Ptr& ref)
        {
            return !ref.isEmpty() && ref.getClass().isActor();
        }
    }

    std::optional<double> getPlayerControlsDisabled(FalloutScripts& scripts, int mask)
    {
        return boolean(FalloutCommandRules::anyDisabled(
            scripts.getCommands().getDisabledControls(), static_cast<std::uint8_t>(mask)));
    }

    std::optional<double> getOpenState(FalloutScripts& scripts, const MWWorld::Ptr& ref)
    {
        const unsigned int type = ref.getType();
        if (type != ESM4::Door::sRecordId && type != ESM4::Activator::sRecordId && type != ESM4::Container::sRecordId
            && type != ESM4::Terminal::sRecordId)
            return 0.0;
        return static_cast<double>(scripts.getCommands().getOpenState(ref));
    }

    std::optional<double> getDestroyed(FalloutScripts& scripts, const MWWorld::Ptr& ref)
    {
        return boolean(scripts.getCommands().isDestroyed(ref));
    }

    std::optional<double> getIsGhost(FalloutScripts& scripts, const MWWorld::Ptr& ref)
    {
        return boolean(isActor(ref) && scripts.getCommands().isGhost(ref));
    }

    std::optional<double> getUnconscious(FalloutScripts& scripts, const MWWorld::Ptr& ref)
    {
        return boolean(isActor(ref) && scripts.getCommands().isUnconscious(ref));
    }

    std::optional<double> getPlayerTeammate(FalloutScripts& scripts, const MWWorld::Ptr& ref)
    {
        return boolean(isActor(ref) && scripts.getCommands().isTeammate(ref));
    }

    std::optional<double> getPlayerTeammateCount(FalloutScripts& scripts)
    {
        return scripts.getCommands().getTeammateCount();
    }

    std::optional<double> isLastIdlePlayed(FalloutScripts& scripts, const MWWorld::Ptr& ref, const ESM::RefId& idle)
    {
        return boolean(isActor(ref) && !idle.empty() && scripts.getCommands().getLastIdle(ref) == idle);
    }
}
