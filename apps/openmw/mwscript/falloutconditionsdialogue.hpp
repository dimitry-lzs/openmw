#ifndef GAME_SCRIPT_FALLOUTCONDITIONSDIALOGUE_H
#define GAME_SCRIPT_FALLOUTCONDITIONSDIALOGUE_H

#include <optional>

#include "../mwworld/ptr.hpp"

namespace MWScript
{
    class FalloutScripts;

    /// Condition functions the dialogue runtime answers.
    namespace DialogueConditions
    {
        /// GetTalkedToPC (50): has the actor talked to the player; 0 for
        /// anything that is not an actor.
        std::optional<double> getTalkedToPC(FalloutScripts& scripts, const MWWorld::Ptr& actor);
        /// IsTalking (141): is the actor saying a line or in the conversation.
        std::optional<double> isTalking(FalloutScripts& scripts, const MWWorld::Ptr& actor);
    }
}

#endif
