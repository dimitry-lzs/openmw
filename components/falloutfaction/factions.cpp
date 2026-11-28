#include "factions.hpp"

#include <algorithm>

namespace FalloutFaction
{
    Combat toCombat(std::uint32_t value)
    {
        switch (value)
        {
            case 1:
                return Combat::Enemy;
            case 2:
                return Combat::Ally;
            case 3:
                return Combat::Friend;
            default:
                return Combat::Neutral;
        }
    }

    Relation* Reactions::find(const ESM::FormId& other)
    {
        for (Relation& relation : mRelations)
            if (relation.mOther == other)
                return &relation;
        return nullptr;
    }

    const Relation* Reactions::find(const ESM::FormId& other) const
    {
        for (const Relation& relation : mRelations)
            if (relation.mOther == other)
                return &relation;
        return nullptr;
    }

    int Reactions::getModifier(const ESM::FormId& other) const
    {
        const Relation* relation = find(other);
        return relation == nullptr ? 0 : relation->mModifier;
    }

    Combat Reactions::getCombat(const ESM::FormId& other) const
    {
        const Relation* relation = find(other);
        return relation == nullptr ? Combat::Neutral : relation->mCombat;
    }

    void Reactions::setModifier(const ESM::FormId& other, int modifier)
    {
        if (Relation* relation = find(other))
        {
            if (modifier == 0 && relation->mCombat == Combat::Neutral)
                mRelations.erase(mRelations.begin() + (relation - mRelations.data()));
            else
                relation->mModifier = modifier;
            return;
        }
        if (modifier != 0)
            mRelations.push_back({ other, modifier, Combat::Neutral });
    }

    void Reactions::modifyModifier(const ESM::FormId& other, int delta)
    {
        if (delta == 0)
            return;
        Relation* relation = find(other);
        if (relation == nullptr)
        {
            mRelations.push_back({ other, delta, Combat::Neutral });
            return;
        }
        relation->mModifier += delta;
        if (relation->mModifier == 0 && relation->mCombat == Combat::Neutral)
            mRelations.erase(mRelations.begin() + (relation - mRelations.data()));
    }

    void Reactions::setCombat(const ESM::FormId& other, Combat combat)
    {
        if (Relation* relation = find(other))
        {
            relation->mCombat = combat;
            return;
        }
        if (combat != Combat::Neutral)
            mRelations.push_back({ other, 0, combat });
    }

    std::vector<std::pair<ESM::FormId, ESM::FormId>> makeFriendshipsMutual(
        std::span<const ESM::FormId> factions, const std::function<Reactions*(const ESM::FormId&)>& reactionsOf)
    {
        std::vector<std::pair<ESM::FormId, ESM::FormId>> changed;
        for (const ESM::FormId& id : factions)
        {
            Reactions* reactions = reactionsOf(id);
            if (reactions == nullptr)
                continue;
            // Copy: setting the other faction's reaction may be this list when
            // a faction names itself.
            const std::vector<Relation> relations = reactions->getRelations();
            for (const Relation& relation : relations)
            {
                if (relation.mCombat != Combat::Friend && relation.mCombat != Combat::Ally)
                    continue;
                Reactions* other = reactionsOf(relation.mOther);
                if (other == nullptr)
                    continue;
                const Combat back = other->getCombat(id);
                if (back == Combat::Friend || back == Combat::Ally)
                    continue;
                other->setCombat(id, Combat::Friend);
                changed.emplace_back(id, relation.mOther);
            }
        }
        return changed;
    }

    Combat combine(Combat current, Combat next)
    {
        switch (current)
        {
            case Combat::Neutral:
                return next;
            case Combat::Enemy:
                return next == Combat::Neutral ? current : next;
            case Combat::Friend:
                return next == Combat::Ally ? next : current;
            case Combat::Ally:
                return current;
        }
        return current;
    }

    void MembershipChanges::setRank(const ESM::FormId& faction, int rank)
    {
        const std::int8_t stored = static_cast<std::int8_t>(rank);
        for (Entry& entry : mEntries)
            if (entry.mFaction == faction)
            {
                entry.mRank = stored;
                return;
            }
        mEntries.insert(mEntries.begin(), Entry{ faction, stored });
    }

    void MembershipChanges::expel(const ESM::FormId& faction)
    {
        setRank(faction, -1);
    }

    void MembershipChanges::expelAll(std::span<const Member> record)
    {
        for (Entry& entry : mEntries)
            entry.mRank = -1;
        for (const Member& member : record)
            if (find(member.mFaction) == nullptr)
                mEntries.insert(mEntries.begin(), Entry{ member.mFaction, -1 });
    }

    const MembershipChanges::Entry* MembershipChanges::find(const ESM::FormId& faction) const
    {
        for (const Entry& entry : mEntries)
            if (entry.mFaction == faction)
                return &entry;
        return nullptr;
    }

    bool MembershipChanges::isExpelled(const ESM::FormId& faction) const
    {
        const Entry* entry = find(faction);
        return entry != nullptr && entry->mRank == -1;
    }

    bool MembershipChanges::hasRank(const ESM::FormId& faction) const
    {
        const Entry* entry = find(faction);
        return entry != nullptr && entry->mRank > -1;
    }

    std::vector<ESM::FormId> currentFactions(std::span<const Member> record, const MembershipChanges* changes)
    {
        std::vector<ESM::FormId> result;
        for (const Member& member : record)
            if (static_cast<std::int8_t>(member.mRank) > -1)
                result.push_back(member.mFaction);
        if (changes == nullptr)
            return result;
        // The changes are walked oldest last, as the game walks them (newest
        // first): an added faction lands after the record's.
        for (const MembershipChanges::Entry& entry : changes->getEntries())
        {
            const auto found = std::find(result.begin(), result.end(), entry.mFaction);
            if (found == result.end())
            {
                if (entry.mRank > -1)
                    result.push_back(entry.mFaction);
            }
            else if (entry.mRank == -1)
                result.erase(found);
        }
        return result;
    }

    bool isInFaction(std::span<const Member> record, const MembershipChanges* changes, const ESM::FormId& faction)
    {
        const bool onRecord = std::any_of(
            record.begin(), record.end(), [&](const Member& member) { return member.mFaction == faction; });
        if (changes == nullptr)
            return onRecord;
        return (onRecord && !changes->isExpelled(faction)) || changes->hasRank(faction);
    }

    int gameFactionRank(std::span<const Member> record, const MembershipChanges* changes, const ESM::FormId& faction)
    {
        const std::vector<ESM::FormId> factions = currentFactions(record, changes);
        return std::find(factions.begin(), factions.end(), faction) == factions.end() ? -1 : 1;
    }

    int recordRank(std::span<const Member> record, const ESM::FormId& faction, bool isPlayer,
        const std::function<std::uint32_t(const ESM::FormId&)>& flagsOf)
    {
        for (const Member& member : record)
        {
            if (member.mFaction != faction)
                continue;
            if (isPlayer && flagsOf && (flagsOf(faction) & Flag::PCExpelled) != 0)
                continue;
            return member.mRank;
        }
        return -1;
    }

    int keptRank(std::span<const Member> record, const MembershipChanges* changes, const ESM::FormId& faction)
    {
        const std::vector<ESM::FormId> factions = currentFactions(record, changes);
        if (std::find(factions.begin(), factions.end(), faction) == factions.end())
            return -1;
        if (changes != nullptr)
            if (const MembershipChanges::Entry* entry = changes->find(faction))
                return entry->mRank;
        for (const Member& member : record)
            if (member.mFaction == faction)
                return member.mRank;
        return -1;
    }

    void setFactionRank(
        std::span<const Member> record, MembershipChanges& changes, const ESM::FormId& faction, int rank)
    {
        const std::vector<ESM::FormId> factions = currentFactions(record, &changes);
        const bool member = std::find(factions.begin(), factions.end(), faction) != factions.end();
        if (member && static_cast<std::int8_t>(rank) == -1)
            changes.expel(faction);
        else
            changes.setRank(faction, rank);
    }

    void modifyFactionRank(
        std::span<const Member> record, MembershipChanges& changes, const ESM::FormId& faction, int delta)
    {
        int rank = gameFactionRank(record, &changes, faction);
        if (rank < 0)
            return;
        rank = std::max(0, rank + delta);
        setFactionRank(record, changes, faction, rank);
    }

    ActorRelation relationBetween(std::span<const ESM::FormId> mine, std::span<const ESM::FormId> theirs,
        bool theyArePlayer, const std::function<const Reactions*(const ESM::FormId&)>& reactionsOf,
        const std::function<std::uint32_t(const ESM::FormId&)>& flagsOf)
    {
        ActorRelation result;
        for (const ESM::FormId& faction : mine)
        {
            if (theyArePlayer && (flagsOf(faction) & Flag::PCEnemy) != 0)
            {
                result.mCombat = Combat::Enemy;
                result.mFromCrime = true;
                continue;
            }
            const Reactions* reactions = reactionsOf(faction);
            for (const ESM::FormId& other : theirs)
            {
                const Combat combat = reactions == nullptr ? Combat::Neutral : reactions->getCombat(other);
                result.mCombat = combine(result.mCombat, combat);
                if (result.mCombat == Combat::Ally)
                    return result;
            }
        }
        return result;
    }
}
