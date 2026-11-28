#ifndef GAME_MWMECHANICS_FALLOUTFACTIONS_H
#define GAME_MWMECHANICS_FALLOUTFACTIONS_H

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <components/esm/formid.hpp>
#include <components/esm/refid.hpp>
#include <components/falloutfaction/factions.hpp>
#include <components/falloutfaction/reputation.hpp>

namespace ESM4
{
    struct Faction;
    struct Reputation;
}

namespace MWWorld
{
    class ESMStore;
    class Ptr;
}

namespace MWMechanics
{
    /// Fallout: New Vegas factions and reputations for the session: each
    /// faction's flags and reactions (from FACT, as scripts change them), each
    /// actor's faction changes on top of its record (NPC_/CREA SNAM), and the
    /// player's fame and infamy with every REPU.
    ///
    /// One object, rebuilt from the records on the first query after reset()
    /// (a new game or a load; nothing is saved yet). Factions and reputations
    /// are named by the engine's id of their record; actors by their Ptr. The
    /// player is the engine's player, whose record is FalloutNV.esm's NPC_
    /// "Player".
    class FalloutFactions
    {
    public:
        using Combat = FalloutFaction::Combat;

        /// The session's.
        static FalloutFactions& get();

        void reset();

        /// What a reputation change shows: the reputation's name and the
        /// game's "Fame Gained!"-style line. Messages wires the FNV corner
        /// notification at integration; until then it is the engine's
        /// message box.
        using Notifier = std::function<void(const std::string& text, const std::string& icon)>;
        void setNotifier(Notifier notifier) { mNotifier = std::move(notifier); }

        // ---- records
        const ESM4::Faction* findFaction(const ESM::RefId& faction);
        const ESM4::Reputation* findReputationRecord(const ESM::RefId& reputation);
        /// Is \a ptr something with a faction list: an ESM4 NPC or creature, or the player?
        static bool hasFactions(const MWWorld::Ptr& ptr);

        // ---- membership (GetInFaction, AddToFaction, ...)
        /// GetInFaction / GetPCInFaction.
        bool isInFaction(const MWWorld::Ptr& actor, const ESM::RefId& faction);
        /// GetFactionRank as the game answers it: 1 for a member, -1 otherwise.
        int getFactionRank(const MWWorld::Ptr& actor, const ESM::RefId& faction);
        /// The rank number kept (the change, else the record), -1 for a non-member.
        int getKeptRank(const MWWorld::Ptr& actor, const ESM::RefId& faction);
        /// The rank the actor's record gives (SameFaction and
        /// GetFactionRankDifference read only the record).
        int getRecordRank(const MWWorld::Ptr& actor, const ESM::RefId& faction);
        /// The actor's current factions with their kept rank, in the order the
        /// game walks them.
        std::vector<std::pair<ESM::FormId, int>> getFactions(const MWWorld::Ptr& actor);

        void addToFaction(const MWWorld::Ptr& actor, const ESM::RefId& faction, int rank);
        void removeFromFaction(const MWWorld::Ptr& actor, const ESM::RefId& faction);
        void removeFromAllFactions(const MWWorld::Ptr& actor);
        void setFactionRank(const MWWorld::Ptr& actor, const ESM::RefId& faction, int rank);
        void modFactionRank(const MWWorld::Ptr& actor, const ESM::RefId& faction, int delta);

        /// SameFaction: does a faction on \a actor's record have \a other on
        /// its record too.
        bool sameFaction(const MWWorld::Ptr& actor, const MWWorld::Ptr& other);
        /// GetFactionRankDifference: record rank of \a actor minus that of
        /// \a other, 0 unless both records list the faction.
        int getFactionRankDifference(const ESM::RefId& faction, const MWWorld::Ptr& actor, const MWWorld::Ptr& other);

        // ---- reactions between factions
        int getReaction(const ESM::RefId& faction, const ESM::RefId& other);
        void setReaction(const ESM::RefId& faction, const ESM::RefId& other, int modifier);
        void modReaction(const ESM::RefId& faction, const ESM::RefId& other, int delta);
        Combat getCombatReaction(const ESM::RefId& faction, const ESM::RefId& other);
        /// SetEnemy: each side enemy of the other, or neutral where its flag is set.
        void setEnemy(const ESM::RefId& first, const ESM::RefId& second, bool firstNeutral, bool secondNeutral);
        /// SetAlly: each side ally of the other, or friend where its flag is set.
        void setAlly(const ESM::RefId& first, const ESM::RefId& second, bool firstFriend, bool secondFriend);

        /// GetFactionRelation: how \a actor reacts to \a other through their factions.
        FalloutFaction::ActorRelation getRelation(const MWWorld::Ptr& actor, const MWWorld::Ptr& other);

        // ---- the player's standing (SetPCEnemyofFaction, ...)
        bool getFlag(const ESM::RefId& faction, std::uint32_t flag);
        void setFlag(const ESM::RefId& faction, std::uint32_t flag, bool value);
        /// GetMajorCrimeCount / GetMinorCrimeCount: the sum over \a actor's
        /// factions. Nothing commits crimes yet, so these stay 0.
        int getCrimeCount(const MWWorld::Ptr& actor, bool major);

        // ---- reputation
        /// Null when \a reputation is not a REPU.
        const FalloutFaction::Reputation* findReputation(const ESM::RefId& reputation);
        const FalloutFaction::ReputationSettings& getReputationSettings();

        enum class ReputationCall
        {
            AddBump,
            RemoveBump,
            AddExact,
            RemoveExact,
            Set,
        };
        /// One of the reputation script calls; \a side is 1 for fame, 0 for
        /// infamy. Returns what changed (mApplied false: nothing).
        FalloutFaction::ReputationChange changeReputation(
            const ESM::RefId& reputation, ReputationCall call, int side, float value);

        // ---- console and log
        std::string describeActor(const MWWorld::Ptr& actor);
        std::string describeReputations();
        std::string describeFaction(const ESM::RefId& faction);
        std::string nameOf(const ESM::FormId& id);

    private:
        struct FactionState
        {
            const ESM4::Faction* mRecord = nullptr;
            std::uint32_t mFlags = 0;
            FalloutFaction::Reactions mReactions;
            int mMajorCrime = 0;
            int mMinorCrime = 0;
        };

        void build();
        FactionState* state(const ESM::RefId& faction);
        FalloutFaction::Reputation* reputation(const ESM::RefId& id);
        std::vector<FalloutFaction::Member> recordOf(const MWWorld::Ptr& actor);
        FalloutFaction::MembershipChanges* changesOf(const MWWorld::Ptr& actor, bool create);
        std::vector<ESM::FormId> currentOf(const MWWorld::Ptr& actor);
        std::uint32_t flagsOf(const ESM::FormId& faction);
        std::string text(std::string_view setting, std::string_view fallback) const;
        void logChange(const MWWorld::Ptr& actor, std::string_view what, const ESM::RefId& faction);

        bool mBuilt = false;
        std::map<ESM::FormId, FactionState> mFactions;
        std::vector<ESM::FormId> mFactionOrder;
        std::map<ESM::FormId, FalloutFaction::Reputation> mReputations;
        /// Faction changes by reference FormId; the player's apart.
        std::map<ESM::FormId, FalloutFaction::MembershipChanges> mChanges;
        FalloutFaction::MembershipChanges mPlayerChanges;
        FalloutFaction::ReputationSettings mSettings;
        std::map<std::string, std::string, std::less<>> mStrings;
        Notifier mNotifier;
    };
}

#endif
