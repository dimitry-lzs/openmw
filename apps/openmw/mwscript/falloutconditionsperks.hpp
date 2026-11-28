#ifndef GAME_SCRIPT_FALLOUTCONDITIONSPERKS_H
#define GAME_SCRIPT_FALLOUTCONDITIONSPERKS_H

#include <optional>

#include <components/esm/refid.hpp>

#include "../mwworld/ptr.hpp"

namespace MWScript
{
    /// Condition functions the perks runtime (MWMechanics::FalloutPerks) answers.
    namespace ConditionPerks
    {
        /// HasPerk (449): 1 when \a actor holds \a perk at a rank above 0, in its
        /// own list or (\a companion non-zero) the companion list. Only the
        /// player holds perks, as in the original.
        std::optional<double> hasPerk(const MWWorld::Ptr& actor, const ESM::RefId& perk, int companion);

        /// IsPlayerTagSkill (462): 1 when the item runs on an actor and \a skill
        /// is one of the player's tag skills, whoever that actor is.
        std::optional<double> isPlayerTagSkill(const MWWorld::Ptr& actor, int skill);
    }
}

#endif
