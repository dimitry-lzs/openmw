#ifndef GAME_SCRIPT_FALLOUTCONDITIONSCOMMANDS_H
#define GAME_SCRIPT_FALLOUTCONDITIONSCOMMANDS_H

#include <optional>

#include <components/esm/refid.hpp>

#include "../mwworld/ptr.hpp"

namespace MWScript
{
    class FalloutScripts;

    /// Condition functions the world and actor commands' runtime answers
    /// (falloutcommands.hpp). Each answers as the condition function of the
    /// same name in the original's TESConditionFunctions.
    namespace ConditionCommands
    {
        /// GetPlayerControlsDisabled (98): is any control in the bit mask
        /// \a mask disabled? (0x005a02f0)
        std::optional<double> getPlayerControlsDisabled(FalloutScripts& scripts, int mask);
        /// GetOpenState (157): 0 for what does not open, else 1 open .. 4 closing.
        std::optional<double> getOpenState(FalloutScripts& scripts, const MWWorld::Ptr& ref);
        /// GetDestroyed (203, 0x005a2330).
        std::optional<double> getDestroyed(FalloutScripts& scripts, const MWWorld::Ptr& ref);
        /// GetIsGhost (237, 0x005a2a60), GetUnconscious (242), GetPlayerTeammate
        /// (454): 0 for anything but an actor.
        std::optional<double> getIsGhost(FalloutScripts& scripts, const MWWorld::Ptr& ref);
        std::optional<double> getUnconscious(FalloutScripts& scripts, const MWWorld::Ptr& ref);
        std::optional<double> getPlayerTeammate(FalloutScripts& scripts, const MWWorld::Ptr& ref);
        /// GetPlayerTeammateCount (455).
        std::optional<double> getPlayerTeammateCount(FalloutScripts& scripts);
        /// IsLastIdlePlayed (451, 0x005a4780): was \a idle the actor's last
        /// idle? Only PlayIdle's are known: no idle AI picks one yet.
        std::optional<double> isLastIdlePlayed(
            FalloutScripts& scripts, const MWWorld::Ptr& ref, const ESM::RefId& idle);
    }
}

#endif
