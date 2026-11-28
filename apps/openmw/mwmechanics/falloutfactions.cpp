#include "falloutfactions.hpp"

#include <algorithm>
#include <sstream>
#include <variant>

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loadfact.hpp>
#include <components/esm4/loadgmst.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadrepu.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwclass/esm4npc.hpp"

#include "../mwworld/cellref.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/ptr.hpp"

namespace MWMechanics
{
    namespace
    {
        const MWWorld::ESMStore& store()
        {
            return *MWBase::Environment::get().getESMStore();
        }

        bool isPlayer(const MWWorld::Ptr& ptr)
        {
            return !ptr.isEmpty() && ptr == MWBase::Environment::get().getWorld()->getPlayerPtr();
        }

        const ESM::FormId* formIdOf(const ESM::RefId& id)
        {
            return id.getIf<ESM::FormId>();
        }

        const ESM4::Npc* playerRecord()
        {
            const ESM::RefId id = store().searchByEditorId("player");
            return id.empty() ? nullptr : store().get<ESM4::Npc>().search(id);
        }

        std::vector<FalloutFaction::Member> toMembers(const std::vector<ESM4::ActorFaction>& factions)
        {
            std::vector<FalloutFaction::Member> result;
            result.reserve(factions.size());
            for (const ESM4::ActorFaction& entry : factions)
                result.push_back({ ESM::FormId::fromUint32(entry.faction), entry.rank });
            return result;
        }

        std::string describe(const MWWorld::Ptr& ptr)
        {
            if (ptr.isEmpty())
                return "nothing";
            if (isPlayer(ptr))
                return "the player";
            return ESM::RefId(ptr.getCellRef().getRefNum()).toDebugString();
        }

        constexpr std::string_view combatName(FalloutFaction::Combat combat)
        {
            switch (combat)
            {
                case FalloutFaction::Combat::Neutral:
                    return "neutral";
                case FalloutFaction::Combat::Enemy:
                    return "enemy";
                case FalloutFaction::Combat::Ally:
                    return "ally";
                case FalloutFaction::Combat::Friend:
                    return "friend";
            }
            return {};
        }
    }

    FalloutFactions& FalloutFactions::get()
    {
        static FalloutFactions instance;
        return instance;
    }

    void FalloutFactions::reset()
    {
        mBuilt = false;
        mFactions.clear();
        mFactionOrder.clear();
        mReputations.clear();
        mChanges.clear();
        mPlayerChanges = {};
    }

    void FalloutFactions::build()
    {
        if (mBuilt)
            return;
        mBuilt = true;
        const MWWorld::ESMStore& records = store();
        for (const ESM4::Faction& faction : records.get<ESM4::Faction>())
        {
            FactionState& state = mFactions[faction.mId];
            state.mRecord = &faction;
            state.mFlags = faction.mFactionFlags;
            for (const ESM4::FactionRelation& relation : faction.mRelations)
                state.mReactions.add(
                    { relation.mOther, relation.mModifier, FalloutFaction::toCombat(relation.mCombatReaction) });
            mFactionOrder.push_back(faction.mId);
        }
        // The game checks the factions in load order, which FormIds follow.
        std::sort(mFactionOrder.begin(), mFactionOrder.end());
        const auto mutual = FalloutFaction::makeFriendshipsMutual(
            mFactionOrder, [this](const ESM::FormId& id) -> FalloutFaction::Reactions* {
                const auto found = mFactions.find(id);
                return found == mFactions.end() ? nullptr : &found->second.mReactions;
            });
        for (const auto& [first, second] : mutual)
            Log(Debug::Verbose) << "Fallout factions: " << nameOf(first) << " is a friend or ally of " << nameOf(second)
                                << " but not the other way round; " << nameOf(second)
                                << " is made a friend of it, as the game does";

        for (const ESM4::Reputation& record : records.get<ESM4::Reputation>())
            mReputations.emplace(record.mId, FalloutFaction::Reputation(record.mMaximum));

        std::map<std::string, float, std::less<>> numbers;
        for (const ESM4::GameSetting& setting : records.get<ESM4::GameSetting>())
        {
            if (const float* f = std::get_if<float>(&setting.mData))
                numbers[setting.mEditorId] = *f;
            else if (const std::string* s = std::get_if<std::string>(&setting.mData))
                mStrings[setting.mEditorId] = *s;
        }
        auto override = [&](std::string_view name, float& value) {
            const auto found = numbers.find(name);
            if (found != numbers.end())
                value = found->second;
        };
        override("fReputationThresholdOne", mSettings.mThresholds[0]);
        override("fReputationThresholdTwo", mSettings.mThresholds[1]);
        override("fReputationThresholdThree", mSettings.mThresholds[2]);
        override("fReputationBumpVeryMinor", mSettings.mBumps[0]);
        override("fReputationBumpMinor", mSettings.mBumps[1]);
        override("fReputationBumpAverage", mSettings.mBumps[2]);
        override("fReputationBumpMajor", mSettings.mBumps[3]);
        override("fReputationBumpVeryMajor", mSettings.mBumps[4]);

        Log(Debug::Info) << "Fallout factions: " << mFactions.size() << " factions, " << mReputations.size()
                         << " reputations, " << mutual.size() << " one-sided friendships made mutual";
    }

    std::string FalloutFactions::text(std::string_view setting, std::string_view fallback) const
    {
        const auto found = mStrings.find(setting);
        return found == mStrings.end() ? std::string(fallback) : found->second;
    }

    FalloutFactions::FactionState* FalloutFactions::state(const ESM::RefId& faction)
    {
        build();
        const ESM::FormId* id = formIdOf(faction);
        if (id == nullptr)
            return nullptr;
        const auto found = mFactions.find(*id);
        return found == mFactions.end() ? nullptr : &found->second;
    }

    std::uint32_t FalloutFactions::flagsOf(const ESM::FormId& faction)
    {
        build();
        const auto found = mFactions.find(faction);
        return found == mFactions.end() ? 0 : found->second.mFlags;
    }

    FalloutFaction::Reputation* FalloutFactions::reputation(const ESM::RefId& id)
    {
        build();
        const ESM::FormId* formId = formIdOf(id);
        if (formId == nullptr)
            return nullptr;
        const auto found = mReputations.find(*formId);
        return found == mReputations.end() ? nullptr : &found->second;
    }

    const ESM4::Faction* FalloutFactions::findFaction(const ESM::RefId& faction)
    {
        const FactionState* found = state(faction);
        return found == nullptr ? nullptr : found->mRecord;
    }

    const ESM4::Reputation* FalloutFactions::findReputationRecord(const ESM::RefId& reputation)
    {
        return store().get<ESM4::Reputation>().search(reputation);
    }

    bool FalloutFactions::hasFactions(const MWWorld::Ptr& ptr)
    {
        if (ptr.isEmpty())
            return false;
        return isPlayer(ptr) || ptr.getType() == ESM4::Npc::sRecordId || ptr.getType() == ESM4::Creature::sRecordId;
    }

    std::vector<FalloutFaction::Member> FalloutFactions::recordOf(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty())
            return {};
        if (isPlayer(actor))
        {
            const ESM4::Npc* record = playerRecord();
            return record == nullptr ? std::vector<FalloutFaction::Member>() : toMembers(record->mFactions);
        }
        if (actor.getType() == ESM4::Npc::sRecordId)
        {
            // The record a template says the factions come from.
            const ESM4::Npc* record = MWClass::ESM4Npc::getFactionsRecord(actor);
            return record == nullptr ? std::vector<FalloutFaction::Member>() : toMembers(record->mFactions);
        }
        if (actor.getType() == ESM4::Creature::sRecordId)
            return toMembers(actor.get<ESM4::Creature>()->mBase->mFactions);
        return {};
    }

    FalloutFaction::MembershipChanges* FalloutFactions::changesOf(const MWWorld::Ptr& actor, bool create)
    {
        if (!hasFactions(actor))
            return nullptr;
        if (isPlayer(actor))
            return &mPlayerChanges;
        const ESM::FormId key = actor.getCellRef().getRefNum();
        if (create)
            return &mChanges[key];
        const auto found = mChanges.find(key);
        return found == mChanges.end() ? nullptr : &found->second;
    }

    std::vector<ESM::FormId> FalloutFactions::currentOf(const MWWorld::Ptr& actor)
    {
        return FalloutFaction::currentFactions(recordOf(actor), changesOf(actor, false));
    }

    bool FalloutFactions::isInFaction(const MWWorld::Ptr& actor, const ESM::RefId& faction)
    {
        const ESM::FormId* id = formIdOf(faction);
        if (id == nullptr || !hasFactions(actor) || state(faction) == nullptr)
            return false;
        return FalloutFaction::isInFaction(recordOf(actor), changesOf(actor, false), *id);
    }

    int FalloutFactions::getFactionRank(const MWWorld::Ptr& actor, const ESM::RefId& faction)
    {
        const ESM::FormId* id = formIdOf(faction);
        if (id == nullptr || !hasFactions(actor) || state(faction) == nullptr)
            return -1;
        return FalloutFaction::gameFactionRank(recordOf(actor), changesOf(actor, false), *id);
    }

    int FalloutFactions::getKeptRank(const MWWorld::Ptr& actor, const ESM::RefId& faction)
    {
        const ESM::FormId* id = formIdOf(faction);
        if (id == nullptr || !hasFactions(actor))
            return -1;
        return FalloutFaction::keptRank(recordOf(actor), changesOf(actor, false), *id);
    }

    int FalloutFactions::getRecordRank(const MWWorld::Ptr& actor, const ESM::RefId& faction)
    {
        const ESM::FormId* id = formIdOf(faction);
        if (id == nullptr || !hasFactions(actor))
            return -1;
        return FalloutFaction::recordRank(
            recordOf(actor), *id, isPlayer(actor), [this](const ESM::FormId& f) { return flagsOf(f); });
    }

    std::vector<std::pair<ESM::FormId, int>> FalloutFactions::getFactions(const MWWorld::Ptr& actor)
    {
        std::vector<std::pair<ESM::FormId, int>> result;
        const std::vector<FalloutFaction::Member> record = recordOf(actor);
        const FalloutFaction::MembershipChanges* changes = changesOf(actor, false);
        for (const ESM::FormId& faction : FalloutFaction::currentFactions(record, changes))
            result.emplace_back(faction, FalloutFaction::keptRank(record, changes, faction));
        return result;
    }

    void FalloutFactions::logChange(const MWWorld::Ptr& actor, std::string_view what, const ESM::RefId& faction)
    {
        const ESM::FormId* id = formIdOf(faction);
        Log(Debug::Info) << "Fallout factions: " << what << " "
                         << (id == nullptr ? faction.toDebugString() : nameOf(*id)) << " on " << describe(actor)
                         << "; now in " << describeActor(actor);
    }

    void FalloutFactions::addToFaction(const MWWorld::Ptr& actor, const ESM::RefId& faction, int rank)
    {
        const ESM::FormId* id = formIdOf(faction);
        if (id == nullptr || state(faction) == nullptr || !hasFactions(actor))
            return;
        changesOf(actor, true)->setRank(*id, rank);
        logChange(actor, "AddToFaction rank " + std::to_string(rank), faction);
    }

    void FalloutFactions::removeFromFaction(const MWWorld::Ptr& actor, const ESM::RefId& faction)
    {
        const ESM::FormId* id = formIdOf(faction);
        if (id == nullptr || state(faction) == nullptr || !hasFactions(actor))
            return;
        changesOf(actor, true)->expel(*id);
        logChange(actor, "RemoveFromFaction", faction);
    }

    void FalloutFactions::removeFromAllFactions(const MWWorld::Ptr& actor)
    {
        if (!hasFactions(actor))
            return;
        const std::vector<FalloutFaction::Member> record = recordOf(actor);
        changesOf(actor, true)->expelAll(record);
        Log(Debug::Info) << "Fallout factions: RemoveFromAllFactions on " << describe(actor);
    }

    void FalloutFactions::setFactionRank(const MWWorld::Ptr& actor, const ESM::RefId& faction, int rank)
    {
        const ESM::FormId* id = formIdOf(faction);
        if (id == nullptr || state(faction) == nullptr || !hasFactions(actor))
            return;
        const std::vector<FalloutFaction::Member> record = recordOf(actor);
        FalloutFaction::setFactionRank(record, *changesOf(actor, true), *id, rank);
        logChange(actor, "SetFactionRank " + std::to_string(rank), faction);
    }

    void FalloutFactions::modFactionRank(const MWWorld::Ptr& actor, const ESM::RefId& faction, int delta)
    {
        const ESM::FormId* id = formIdOf(faction);
        if (id == nullptr || state(faction) == nullptr || !hasFactions(actor))
            return;
        const std::vector<FalloutFaction::Member> record = recordOf(actor);
        FalloutFaction::modifyFactionRank(record, *changesOf(actor, true), *id, delta);
        logChange(actor, "ModFactionRank " + std::to_string(delta), faction);
    }

    bool FalloutFactions::sameFaction(const MWWorld::Ptr& actor, const MWWorld::Ptr& other)
    {
        if (!hasFactions(actor) || !hasFactions(other))
            return false;
        const std::vector<FalloutFaction::Member> mine = recordOf(actor);
        const std::vector<FalloutFaction::Member> theirs = recordOf(other);
        const bool otherIsPlayer = isPlayer(other);
        const auto flags = [this](const ESM::FormId& f) { return flagsOf(f); };
        return std::any_of(mine.begin(), mine.end(), [&](const FalloutFaction::Member& member) {
            return FalloutFaction::recordRank(theirs, member.mFaction, otherIsPlayer, flags) != -1;
        });
    }

    int FalloutFactions::getFactionRankDifference(
        const ESM::RefId& faction, const MWWorld::Ptr& actor, const MWWorld::Ptr& other)
    {
        if (state(faction) == nullptr || !hasFactions(actor) || !hasFactions(other))
            return 0;
        const int mine = getRecordRank(actor, faction);
        const int theirs = getRecordRank(other, faction);
        if (mine == -1 || theirs == -1)
            return 0;
        return mine - theirs;
    }

    int FalloutFactions::getReaction(const ESM::RefId& faction, const ESM::RefId& other)
    {
        const FactionState* found = state(faction);
        const ESM::FormId* otherId = formIdOf(other);
        if (found == nullptr || otherId == nullptr)
            return 0;
        return found->mReactions.getModifier(*otherId);
    }

    void FalloutFactions::setReaction(const ESM::RefId& faction, const ESM::RefId& other, int modifier)
    {
        FactionState* found = state(faction);
        const ESM::FormId* otherId = formIdOf(other);
        if (found == nullptr || otherId == nullptr)
            return;
        found->mReactions.setModifier(*otherId, modifier);
    }

    void FalloutFactions::modReaction(const ESM::RefId& faction, const ESM::RefId& other, int delta)
    {
        FactionState* found = state(faction);
        const ESM::FormId* otherId = formIdOf(other);
        if (found == nullptr || otherId == nullptr)
            return;
        found->mReactions.modifyModifier(*otherId, delta);
    }

    FalloutFactions::Combat FalloutFactions::getCombatReaction(const ESM::RefId& faction, const ESM::RefId& other)
    {
        const FactionState* found = state(faction);
        const ESM::FormId* otherId = formIdOf(other);
        if (found == nullptr || otherId == nullptr)
            return Combat::Neutral;
        return found->mReactions.getCombat(*otherId);
    }

    void FalloutFactions::setEnemy(
        const ESM::RefId& first, const ESM::RefId& second, bool firstNeutral, bool secondNeutral)
    {
        FactionState* a = state(first);
        FactionState* b = state(second);
        if (a == nullptr || b == nullptr)
            return;
        a->mReactions.setCombat(b->mRecord->mId, firstNeutral ? Combat::Neutral : Combat::Enemy);
        b->mReactions.setCombat(a->mRecord->mId, secondNeutral ? Combat::Neutral : Combat::Enemy);
        Log(Debug::Info) << "Fallout factions: SetEnemy " << nameOf(a->mRecord->mId) << " -> "
                         << nameOf(b->mRecord->mId) << ": " << combatName(a->mReactions.getCombat(b->mRecord->mId))
                         << ", back: " << combatName(b->mReactions.getCombat(a->mRecord->mId))
                         << " (combat that would follow is not started: no FNV combat AI yet)";
    }

    void FalloutFactions::setAlly(
        const ESM::RefId& first, const ESM::RefId& second, bool firstFriend, bool secondFriend)
    {
        FactionState* a = state(first);
        FactionState* b = state(second);
        if (a == nullptr || b == nullptr)
            return;
        a->mReactions.setCombat(b->mRecord->mId, firstFriend ? Combat::Friend : Combat::Ally);
        b->mReactions.setCombat(a->mRecord->mId, secondFriend ? Combat::Friend : Combat::Ally);
        Log(Debug::Info) << "Fallout factions: SetAlly " << nameOf(a->mRecord->mId) << " -> " << nameOf(b->mRecord->mId)
                         << ": " << combatName(a->mReactions.getCombat(b->mRecord->mId))
                         << ", back: " << combatName(b->mReactions.getCombat(a->mRecord->mId));
    }

    FalloutFaction::ActorRelation FalloutFactions::getRelation(const MWWorld::Ptr& actor, const MWWorld::Ptr& other)
    {
        build();
        if (!hasFactions(actor) || !hasFactions(other))
            return {};
        const std::vector<ESM::FormId> mine = currentOf(actor);
        const std::vector<ESM::FormId> theirs = currentOf(other);
        return FalloutFaction::relationBetween(
            mine, theirs, isPlayer(other),
            [this](const ESM::FormId& f) -> const FalloutFaction::Reactions* {
                const auto found = mFactions.find(f);
                return found == mFactions.end() ? nullptr : &found->second.mReactions;
            },
            [this](const ESM::FormId& f) { return flagsOf(f); });
    }

    bool FalloutFactions::getFlag(const ESM::RefId& faction, std::uint32_t flag)
    {
        const FactionState* found = state(faction);
        return found != nullptr && (found->mFlags & flag) != 0;
    }

    void FalloutFactions::setFlag(const ESM::RefId& faction, std::uint32_t flag, bool value)
    {
        FactionState* found = state(faction);
        if (found == nullptr)
            return;
        const std::uint32_t before = found->mFlags;
        if (value)
            found->mFlags |= flag;
        else
            found->mFlags &= ~flag;
        if (before != found->mFlags)
            Log(Debug::Info) << "Fallout factions: " << nameOf(found->mRecord->mId) << " flag 0x" << std::hex << flag
                             << std::dec << (value ? " set" : " cleared");
    }

    int FalloutFactions::getCrimeCount(const MWWorld::Ptr& actor, bool major)
    {
        build();
        int total = 0;
        for (const ESM::FormId& faction : currentOf(actor))
        {
            const auto found = mFactions.find(faction);
            if (found != mFactions.end())
                total += major ? found->second.mMajorCrime : found->second.mMinorCrime;
        }
        return total;
    }

    const FalloutFaction::Reputation* FalloutFactions::findReputation(const ESM::RefId& id)
    {
        return reputation(id);
    }

    const FalloutFaction::ReputationSettings& FalloutFactions::getReputationSettings()
    {
        build();
        return mSettings;
    }

    FalloutFaction::ReputationChange FalloutFactions::changeReputation(
        const ESM::RefId& id, ReputationCall call, int sideValue, float value)
    {
        FalloutFaction::Reputation* found = reputation(id);
        if (found == nullptr)
            return {};
        const FalloutFaction::Side side = FalloutFaction::toSide(sideValue);
        FalloutFaction::ReputationChange change;
        bool gain = true;
        switch (call)
        {
            case ReputationCall::AddBump:
                change = found->addBump(side, static_cast<int>(value), mSettings);
                break;
            case ReputationCall::RemoveBump:
                change = found->removeBump(side, static_cast<int>(value), mSettings);
                gain = false;
                break;
            case ReputationCall::AddExact:
                change = found->addExact(side, value, mSettings);
                break;
            case ReputationCall::RemoveExact:
                change = found->removeExact(side, value, mSettings);
                gain = false;
                break;
            case ReputationCall::Set:
                change = found->set(side, value, mSettings);
                break;
        }
        if (!change.mApplied)
            return change;

        const ESM4::Reputation* record = findReputationRecord(id);
        const std::string name = record == nullptr ? id.toDebugString() : record->mFullName;
        Log(Debug::Info) << "Fallout reputation: " << name << " "
                         << (side == FalloutFaction::Side::Fame ? "fame" : "infamy") << " " << change.mBefore << " -> "
                         << change.mAfter << " (level " << change.mLevelBefore << " -> " << change.mLevelAfter
                         << "; thresholds mixed " << found->getThreshold(0, mSettings) << ", fame "
                         << found->getThreshold(1, mSettings) << ", infamy " << found->getThreshold(2, mSettings)
                         << ")";

        // SetReputation is silent in the game; the four others show a line.
        if (call == ReputationCall::Set)
            return change;
        const bool fame = side == FalloutFaction::Side::Fame;
        std::string line;
        std::string icon;
        if (fame && gain)
        {
            line = text("sRepPositiveGain", "Fame Gained!");
            icon
                = text("sRepPositiveGainIcon", "Interface\\Icons\\Message Icons\\glow_message_vaultboy_very_happy.dds");
        }
        else if (fame)
        {
            line = text("sRepPositiveLoss", "Fame Reduced");
            icon = text("sRepPositiveLossIcon", "Interface\\Icons\\Message Icons\\glow_message_vaultboy_sad.dds");
        }
        else if (gain)
        {
            line = text("sRepNegativeGain", "Infamy Gained!");
            icon = text("sRepNegativeGainIcon", "Interface\\Icons\\Message Icons\\glow_message_vaultboy_sad.dds");
        }
        else
        {
            // The game's RemoveReputation shows the "infamy gained" icon here;
            // RemoveReputationExact the "infamy lost" one, which is used for both.
            line = text("sRepNegativeLoss", "Infamy Reduced");
            icon
                = text("sRepNegativeLossIcon", "Interface\\Icons\\Message Icons\\glow_message_vaultboy_very_happy.dds");
        }
        const std::string notice = name + "\n" + line;
        if (mNotifier)
            mNotifier(notice, icon);
        else if (MWBase::WindowManager* windows = MWBase::Environment::get().getWindowManager())
            windows->messageBox(name + ": " + line);
        if (change.levelChanged())
            Log(Debug::Info) << "Fallout reputation: " << name
                             << " reaches a new level; the game shows the new title here (no FNV title "
                                "message yet)";
        return change;
    }

    std::string FalloutFactions::nameOf(const ESM::FormId& id)
    {
        build();
        const auto found = mFactions.find(id);
        if (found != mFactions.end() && found->second.mRecord != nullptr)
            return found->second.mRecord->mEditorId;
        const ESM::RefId refId = ESM::RefId::formIdRefId(id);
        if (const ESM4::Reputation* record = store().get<ESM4::Reputation>().search(refId))
            return record->mEditorId;
        return refId.toDebugString();
    }

    std::string FalloutFactions::describeActor(const MWWorld::Ptr& actor)
    {
        if (!hasFactions(actor))
            return "no factions (not an FNV actor)";
        std::ostringstream out;
        const std::vector<std::pair<ESM::FormId, int>> factions = getFactions(actor);
        if (factions.empty())
            out << "no factions";
        bool first = true;
        for (const auto& [faction, rank] : factions)
        {
            out << (first ? "" : ", ") << nameOf(faction) << " rank " << rank;
            first = false;
        }
        if (const FalloutFaction::MembershipChanges* changes = changesOf(actor, false); changes != nullptr)
        {
            out << " [changes:";
            for (const FalloutFaction::MembershipChanges::Entry& entry : changes->getEntries())
                out << " " << nameOf(entry.mFaction) << "=" << static_cast<int>(entry.mRank);
            out << "]";
        }
        return out.str();
    }

    std::string FalloutFactions::describeReputations()
    {
        build();
        std::ostringstream out;
        bool first = true;
        for (const auto& [id, value] : mReputations)
        {
            const ESM4::Reputation* record = store().get<ESM4::Reputation>().search(ESM::RefId::formIdRefId(id));
            out << (first ? "" : "; ") << (record == nullptr ? std::string("?") : record->mEditorId) << " fame "
                << value.getValue(FalloutFaction::Side::Fame) << " infamy "
                << value.getValue(FalloutFaction::Side::Infamy) << " of " << value.getMaximum() << " (levels "
                << value.getLevel(FalloutFaction::Side::Fame, mSettings) << "/"
                << value.getLevel(FalloutFaction::Side::Infamy, mSettings) << ", thresholds "
                << value.getThreshold(0, mSettings) << " " << value.getThreshold(1, mSettings) << " "
                << value.getThreshold(2, mSettings) << ")";
            first = false;
        }
        return out.str();
    }

    std::string FalloutFactions::describeFaction(const ESM::RefId& faction)
    {
        const FactionState* found = state(faction);
        if (found == nullptr)
            return "not a faction";
        std::ostringstream out;
        out << found->mRecord->mEditorId << " flags 0x" << std::hex << found->mFlags << std::dec << ", "
            << found->mReactions.getRelations().size() << " reactions:";
        for (const FalloutFaction::Relation& relation : found->mReactions.getRelations())
            out << " " << nameOf(relation.mOther) << " " << relation.mModifier << "/" << combatName(relation.mCombat);
        return out.str();
    }
}
