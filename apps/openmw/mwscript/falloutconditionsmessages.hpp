#ifndef GAME_SCRIPT_FALLOUTCONDITIONSMESSAGES_H
#define GAME_SCRIPT_FALLOUTCONDITIONSMESSAGES_H

#include <optional>

#include <components/esm/refid.hpp>

namespace MWScript
{
    class FalloutScripts;

    /// Condition functions the messages and notes runtime answers.
    namespace ConditionMessages
    {
        /// GetHasNote (382): 1 when the player knows \a note.
        std::optional<double> getHasNote(FalloutScripts& scripts, const ESM::RefId& note);
    }
}

#endif
