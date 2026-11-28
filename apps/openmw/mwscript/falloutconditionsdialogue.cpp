#include "falloutconditionsdialogue.hpp"

#include "../mwworld/class.hpp"

#include "falloutdialogue.hpp"
#include "falloutdialogueruntime.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace DialogueConditions
    {
        std::optional<double> getTalkedToPC(FalloutScripts& scripts, const MWWorld::Ptr& actor)
        {
            if (actor.isEmpty() || !actor.getClass().isActor())
                return 0.0;
            return scripts.getDialogue().getDialogue().hasTalkedToPlayer(actor) ? 1.0 : 0.0;
        }

        std::optional<double> isTalking(FalloutScripts& scripts, const MWWorld::Ptr& actor)
        {
            if (actor.isEmpty())
                return 0.0;
            return scripts.getDialogue().isTalking(actor) ? 1.0 : 0.0;
        }
    }
}
