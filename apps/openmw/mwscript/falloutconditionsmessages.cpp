#include "falloutconditionsmessages.hpp"

#include "falloutmessages.hpp"
#include "falloutscripts.hpp"

namespace MWScript::ConditionMessages
{
    std::optional<double> getHasNote(FalloutScripts& scripts, const ESM::RefId& note)
    {
        return scripts.getMessages().hasNote(note) ? 1.0 : 0.0;
    }
}
