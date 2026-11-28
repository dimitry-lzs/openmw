#ifndef GAME_SCRIPT_FALLOUTCONDITIONSPACKAGES_H
#define GAME_SCRIPT_FALLOUTCONDITIONSPACKAGES_H

#include <optional>

#include <components/esm/refid.hpp>

#include "../mwworld/ptr.hpp"

namespace MWScript
{
    class FalloutScripts;

    /// Condition functions the AI package runtime and the furniture package
    /// answer. Each also backs the script function of the same name.
    namespace ConditionPackages
    {
        /// GetIsCurrentPackage (161): 1 when \a actor runs \a package.
        double getIsCurrentPackage(FalloutScripts& scripts, const MWWorld::Ptr& actor, const ESM::RefId& package);
        /// GetCurrentAIPackage (110): the game's number for the package type.
        double getCurrentAIPackage(FalloutScripts& scripts, const MWWorld::Ptr& actor);
        /// GetCurrentAIProcedure (143): the game's number for the step.
        double getCurrentAIProcedure(FalloutScripts& scripts, const MWWorld::Ptr& actor);
        /// GetRestrained (244)
        double getRestrained(FalloutScripts& scripts, const MWWorld::Ptr& actor);
        /// GetSitting (159): 0 not sitting, 2 about to sit, 3 sitting, 4
        /// getting up (1, sitting at load, does not occur here).
        double getSitting(const MWWorld::Ptr& actor);
        /// GetSleeping (49): the engine never puts an actor to sleep: 0.
        double getSleeping(const MWWorld::Ptr& actor);
        /// GetFurnitureMarkerID (160): the marker the actor uses, 0 when none.
        double getFurnitureMarkerId(const MWWorld::Ptr& actor);
        /// IsCurrentFurnitureRef (162)
        double isCurrentFurnitureRef(const MWWorld::Ptr& actor, const MWWorld::Ptr& furniture);
        /// IsCurrentFurnitureObj (163): the furniture's base record, or a
        /// form list holding it.
        double isCurrentFurnitureObj(FalloutScripts& scripts, const MWWorld::Ptr& actor, const ESM::RefId& object);
    }
}

#endif
