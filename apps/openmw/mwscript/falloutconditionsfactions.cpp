#include "falloutconditionsfactions.hpp"

#include <components/falloutfaction/factions.hpp>
#include <components/falloutfaction/reputation.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/falloutfactions.hpp"

namespace MWScript::ConditionFactions
{
    namespace
    {
        MWMechanics::FalloutFactions& factions()
        {
            return MWMechanics::FalloutFactions::get();
        }

        MWWorld::Ptr player()
        {
            return MWBase::Environment::get().getWorld()->getPlayerPtr();
        }

        double boolean(bool value)
        {
            return value ? 1.0 : 0.0;
        }
    }

    double getInFaction(const MWWorld::Ptr& actor, const ESM::RefId& faction)
    {
        return boolean(factions().isInFaction(actor, faction));
    }

    double getFactionRank(const MWWorld::Ptr& actor, const ESM::RefId& faction)
    {
        return factions().getFactionRank(actor, faction);
    }

    double getPCInFaction(const ESM::RefId& faction)
    {
        return getInFaction(player(), faction);
    }

    double sameFaction(const MWWorld::Ptr& actor, const MWWorld::Ptr& other)
    {
        return boolean(factions().sameFaction(actor, other));
    }

    double sameFactionAsPC(const MWWorld::Ptr& actor)
    {
        return sameFaction(actor, player());
    }

    double getFactionRankDifference(const MWWorld::Ptr& actor, const ESM::RefId& faction, const MWWorld::Ptr& other)
    {
        return factions().getFactionRankDifference(faction, actor, other);
    }

    double getFactionRelation(const MWWorld::Ptr& actor, const MWWorld::Ptr& other)
    {
        return static_cast<double>(factions().getRelation(actor, other).mCombat);
    }

    double getFactionCombatReaction(const ESM::RefId& faction, const ESM::RefId& other)
    {
        return static_cast<double>(factions().getCombatReaction(faction, other));
    }

    double getPlayerFlag(const ESM::RefId& faction, std::uint32_t flag)
    {
        return boolean(factions().getFlag(faction, flag));
    }

    double getActorFactionPlayerEnemy(const MWWorld::Ptr& actor)
    {
        return boolean(factions().getRelation(actor, player()).mFromCrime);
    }

    double getCrimeCount(const MWWorld::Ptr& actor, bool major)
    {
        return factions().getCrimeCount(actor, major);
    }

    double getReputation(const ESM::RefId& id, int side)
    {
        const FalloutFaction::Reputation* reputation = factions().findReputation(id);
        return reputation == nullptr ? 0.0 : reputation->getValue(FalloutFaction::toSide(side));
    }

    double getReputationPct(const ESM::RefId& id, int side)
    {
        const FalloutFaction::Reputation* reputation = factions().findReputation(id);
        return reputation == nullptr ? 0.0 : reputation->getFraction(FalloutFaction::toSide(side));
    }

    double getReputationThreshold(const ESM::RefId& id, int mode)
    {
        const FalloutFaction::Reputation* reputation = factions().findReputation(id);
        return reputation == nullptr ? 0.0 : reputation->getThreshold(mode, factions().getReputationSettings());
    }
}
