#ifndef OPENMW_COMPONENTS_FALLOUTFACTION_FACTIONS_H
#define OPENMW_COMPONENTS_FALLOUTFACTION_FACTIONS_H

#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <vector>

#include <components/esm/formid.hpp>

/// Fallout: New Vegas factions as the game keeps them at run time: each
/// faction's reactions to the others and its flags, each actor's membership
/// (the record's list plus the changes scripts made), and how one actor
/// stands towards another. Pure logic over FormIds; the engine side is
/// MWMechanics::FalloutFactions.
namespace FalloutFaction
{
    /// The group combat reaction, as XNAM stores it.
    enum class Combat : std::uint8_t
    {
        Neutral = 0,
        Enemy = 1,
        Ally = 2,
        Friend = 3,
    };

    Combat toCombat(std::uint32_t value);

    /// The faction's flag word. The record sets the low byte and 0x100/0x200;
    /// 0x8 to 0x40 are the player's standing with the faction, which only
    /// scripts and crimes change.
    namespace Flag
    {
        constexpr std::uint32_t HiddenFromPC = 0x1;
        constexpr std::uint32_t Evil = 0x2;
        constexpr std::uint32_t SpecialCombat = 0x4;
        constexpr std::uint32_t PCExpelled = 0x8;
        constexpr std::uint32_t PCEnemy = 0x10;
        constexpr std::uint32_t PCAttacked = 0x20;
        constexpr std::uint32_t PCMurder = 0x40;
        constexpr std::uint32_t TrackCrime = 0x100;
        constexpr std::uint32_t AllowSell = 0x200;
    }

    struct Relation
    {
        ESM::FormId mOther;
        int mModifier = 0;
        Combat mCombat = Combat::Neutral;
    };

    /// One faction's reactions to others, in the record's order. A faction
    /// listed twice answers with the first entry, as the game's list does.
    class Reactions
    {
    public:
        void add(const Relation& relation) { mRelations.push_back(relation); }

        /// GetFactionReaction: the modifier, 0 when there is no entry.
        int getModifier(const ESM::FormId& other) const;
        /// The combat reaction, neutral when there is no entry.
        Combat getCombat(const ESM::FormId& other) const;

        /// SetFactionReaction. A zero modifier on an entry with a neutral
        /// combat reaction removes the entry; a zero for a faction without
        /// one adds nothing.
        void setModifier(const ESM::FormId& other, int modifier);
        /// ModFactionReaction. An entry is added for a faction without one.
        /// The game also drops an entry whose modifier comes back to 0 even
        /// when it carries a combat reaction, which loses that reaction; here
        /// the entry stays while its combat reaction is not neutral.
        void modifyModifier(const ESM::FormId& other, int delta);
        /// SetEnemy and SetAlly. A new entry is only added for a reaction
        /// that is not neutral.
        void setCombat(const ESM::FormId& other, Combat combat);

        const std::vector<Relation>& getRelations() const { return mRelations; }

    private:
        Relation* find(const ESM::FormId& other);
        const Relation* find(const ESM::FormId& other) const;

        std::vector<Relation> mRelations;
    };

    /// The game's check after loading: when faction A is a friend or an ally of
    /// faction B but B is neither towards A, B is made a friend of A.
    /// \a reactionsOf answers null for a FormId that is not a faction (a race).
    /// \return the (A, B) pairs that were changed, in the order visited.
    std::vector<std::pair<ESM::FormId, ESM::FormId>> makeFriendshipsMutual(
        std::span<const ESM::FormId> factions, const std::function<Reactions*(const ESM::FormId&)>& reactionsOf);

    /// How the combat reactions of several faction pairs combine: neutral
    /// gives way to anything, enemy to friend and ally, friend to ally.
    Combat combine(Combat current, Combat next);

    /// One entry of an actor record's faction list (SNAM).
    struct Member
    {
        ESM::FormId mFaction;
        int mRank = 0;
    };

    /// The faction changes scripts made to one actor. A rank of -1 means
    /// expelled; any other rank adds the faction or sets its rank. Newest
    /// first, as the game keeps them.
    class MembershipChanges
    {
    public:
        struct Entry
        {
            ESM::FormId mFaction;
            std::int8_t mRank = 0;
        };

        /// AddToFaction, and SetFactionRank's store. The rank is kept as the
        /// game keeps it, in a signed byte.
        void setRank(const ESM::FormId& faction, int rank);
        /// RemoveFromFaction.
        void expel(const ESM::FormId& faction);
        /// RemoveFromAllFactions: every faction changed so far and every one
        /// on the record.
        void expelAll(std::span<const Member> record);

        const Entry* find(const ESM::FormId& faction) const;
        bool isExpelled(const ESM::FormId& faction) const;
        bool hasRank(const ESM::FormId& faction) const;
        bool empty() const { return mEntries.empty(); }
        const std::vector<Entry>& getEntries() const { return mEntries; }

    private:
        std::vector<Entry> mEntries;
    };

    /// The factions an actor belongs to now: the record's entries with a rank
    /// of 0 or more that the changes did not expel, then the factions the
    /// changes added. Every query that walks an actor's factions uses this.
    std::vector<ESM::FormId> currentFactions(std::span<const Member> record, const MembershipChanges* changes);

    /// GetInFaction. Any record entry counts, whatever its rank, unless the
    /// changes expel it; a change with a rank of 0 or more counts.
    bool isInFaction(std::span<const Member> record, const MembershipChanges* changes, const ESM::FormId& faction);

    /// GetFactionRank as the game answers it: 1 for a member of the faction
    /// and -1 otherwise, whatever the rank (the shipped game's actor rank
    /// query; the content is authored against it, see the report).
    int gameFactionRank(std::span<const Member> record, const MembershipChanges* changes, const ESM::FormId& faction);

    /// The rank the record gives, -1 when it does not list the faction. For
    /// the player a faction that expelled them does not count.
    int recordRank(std::span<const Member> record, const ESM::FormId& faction, bool isPlayer,
        const std::function<std::uint32_t(const ESM::FormId&)>& flagsOf);

    /// The rank number kept for a member, from the changes or else the
    /// record; -1 for a non-member. For the console and the log.
    int keptRank(std::span<const Member> record, const MembershipChanges* changes, const ESM::FormId& faction);

    /// SetFactionRank on an actor: for a member, -1 expels and any other rank
    /// is stored; for anyone else the rank is stored as it is.
    void setFactionRank(
        std::span<const Member> record, MembershipChanges& changes, const ESM::FormId& faction, int rank);

    /// ModFactionRank: for a member, the rank GetFactionRank answers plus
    /// \a delta, at least 0.
    void modifyFactionRank(
        std::span<const Member> record, MembershipChanges& changes, const ESM::FormId& faction, int delta);

    struct ActorRelation
    {
        Combat mCombat = Combat::Neutral;
        /// The answer came from a faction that has the player as an enemy.
        bool mFromCrime = false;
    };

    /// How an actor with factions \a mine reacts to one with factions
    /// \a theirs (GetFactionRelation). Every pair is combined in order; an
    /// ally answer ends the search. Towards the player, a faction of mine that
    /// has the player as an enemy makes the answer enemy at that point.
    ActorRelation relationBetween(std::span<const ESM::FormId> mine, std::span<const ESM::FormId> theirs,
        bool theyArePlayer, const std::function<const Reactions*(const ESM::FormId&)>& reactionsOf,
        const std::function<std::uint32_t(const ESM::FormId&)>& flagsOf);
}

#endif
