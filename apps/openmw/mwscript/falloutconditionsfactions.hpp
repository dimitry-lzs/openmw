#ifndef GAME_SCRIPT_FALLOUTCONDITIONSFACTIONS_H
#define GAME_SCRIPT_FALLOUTCONDITIONSFACTIONS_H

#include <cstdint>

#include <components/esm/refid.hpp>

#include "../mwworld/ptr.hpp"

namespace MWScript
{
    /// The faction, reputation and crime condition functions, answered by
    /// MWMechanics::FalloutFactions with the original's rules for each
    /// (Script::*ConditionFunction in the game). \a actor is the reference the
    /// item runs on; record parameters are the engine's ids, empty when the
    /// condition leaves them empty.
    namespace ConditionFactions
    {
        double getInFaction(const MWWorld::Ptr& actor, const ESM::RefId& faction);
        double getFactionRank(const MWWorld::Ptr& actor, const ESM::RefId& faction);
        double getPCInFaction(const ESM::RefId& faction);
        double sameFaction(const MWWorld::Ptr& actor, const MWWorld::Ptr& other);
        double sameFactionAsPC(const MWWorld::Ptr& actor);
        double getFactionRankDifference(
            const MWWorld::Ptr& actor, const ESM::RefId& faction, const MWWorld::Ptr& other);
        double getFactionRelation(const MWWorld::Ptr& actor, const MWWorld::Ptr& other);
        double getFactionCombatReaction(const ESM::RefId& faction, const ESM::RefId& other);
        /// GetPCEnemyofFaction, GetPCExpelled, GetPCFactionAttack,
        /// GetPCFactionMurder: one of the player-standing flags.
        double getPlayerFlag(const ESM::RefId& faction, std::uint32_t flag);
        double getActorFactionPlayerEnemy(const MWWorld::Ptr& actor);
        double getCrimeCount(const MWWorld::Ptr& actor, bool major);
        /// GetReputation (573), GetReputationPct (574), GetReputationThreshold
        /// (575): the second parameter is not range-checked in conditions.
        double getReputation(const ESM::RefId& reputation, int side);
        double getReputationPct(const ESM::RefId& reputation, int side);
        double getReputationThreshold(const ESM::RefId& reputation, int mode);
    }
}

#endif
