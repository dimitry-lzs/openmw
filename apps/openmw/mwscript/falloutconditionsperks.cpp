#include "falloutconditionsperks.hpp"

#include "../mwmechanics/falloutperks.hpp"

#include "../mwworld/class.hpp"

namespace MWScript::ConditionPerks
{
    std::optional<double> hasPerk(const MWWorld::Ptr& actor, const ESM::RefId& perk, int companion)
    {
        if (actor.isEmpty() || !actor.getClass().isActor())
            return 0.0;
        return MWMechanics::FalloutPerks::get().hasPerk(actor, perk, companion != 0) ? 1.0 : 0.0;
    }

    std::optional<double> isPlayerTagSkill(const MWWorld::Ptr& actor, int skill)
    {
        if (actor.isEmpty() || !actor.getClass().isActor())
            return 0.0;
        return MWMechanics::FalloutPerks::get().isTagSkill(skill) ? 1.0 : 0.0;
    }
}
