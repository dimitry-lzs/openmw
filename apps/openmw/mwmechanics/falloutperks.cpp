#include "falloutperks.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <variant>

#include <components/debug/debuglog.hpp>
#include <components/esm4/condition.hpp>
#include <components/esm4/loadclas.hpp>
#include <components/esm4/loadgmst.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadperk.hpp>
#include <components/falloutav/actorvalue.hpp>
#include <components/falloutav/sheet.hpp>
#include <components/falloutperk/entrypoints.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwscript/falloutconditions.hpp"
#include "../mwscript/falloutscripts.hpp"

#include "../mwworld/esmstore.hpp"
#include "../mwworld/ptr.hpp"

#include "falloutactorvalues.hpp"

namespace MWMechanics
{
    namespace
    {
        /// The game's own player record (NPC_ 00000007).
        constexpr std::uint32_t sPlayerRecord = 0x00000007;

        bool isPlayer(const MWWorld::Ptr& ptr)
        {
            return !ptr.isEmpty() && ptr == MWBase::Environment::get().getWorld()->getPlayerPtr();
        }

        MWWorld::Ptr player()
        {
            return MWBase::Environment::get().getWorld()->getPlayerPtr();
        }

        MWScript::FalloutScripts& scripts()
        {
            return MWBase::Environment::get().getScriptManager()->getFalloutScripts();
        }

        const MWWorld::ESMStore* store()
        {
            return MWBase::Environment::get().getESMStore();
        }

        std::string formatNumber(float value)
        {
            std::ostringstream out;
            if (value == std::floor(value) && std::abs(value) < 1e7f)
                out << static_cast<long long>(value);
            else
                out << std::setprecision(4) << value;
            return out.str();
        }

        /// One condition item in words, for a reason in the console and the log.
        std::string describeItem(const ESM4::Condition& condition, const std::optional<double>& value)
        {
            static constexpr const char* sComparisons[] = { "==", "!=", ">", ">=", "<", "<=" };
            const ESM4::ConditionFunctionInfo* info = ESM4::findConditionFunction(condition.mFunction);
            std::ostringstream out;
            out << (info == nullptr ? std::string("function ") + std::to_string(condition.mFunction)
                                    : std::string(info->mName));
            if (info != nullptr && info->mParams[0] != ESM4::ConditionParam::None)
            {
                out << " ";
                if (info->mParams[0] == ESM4::ConditionParam::ActorValue)
                    out << FalloutAV::getName(condition.getInt(0));
                else if (condition.isForm(0))
                    out << ESM::RefId::formIdRefId(condition.mForms[0]).toDebugString();
                else
                    out << condition.getInt(0);
            }
            out << " " << (condition.mComparison < 6 ? sComparisons[condition.mComparison] : "?") << " "
                << formatNumber(condition.mValue);
            if (value)
                out << " (is " << formatNumber(static_cast<float>(*value)) << ")";
            return out.str();
        }

        /// Evaluate \a conditions on \a subject; \a why receives the first item
        /// that was false.
        bool holds(std::span<const ESM4::Condition> conditions, const MWWorld::Ptr& subject, std::string* why)
        {
            if (conditions.empty())
                return true;
            std::vector<MWScript::FalloutConditions::ItemReport> report;
            const ESM4::ConditionListResult result
                = scripts().getConditions().evaluate(conditions, subject, MWWorld::Ptr(), &report);
            if (!result.mValue && why != nullptr)
                for (const auto& item : report)
                    if (item.mEvaluated && !item.mResult.mValue)
                    {
                        *why = describeItem(*item.mCondition, item.mTrace.mFunctionValue);
                        break;
                    }
            return result.mValue;
        }

        std::string skillName(int code)
        {
            return code < 0 ? std::string("-") : std::string(FalloutAV::getName(code));
        }
    }

    FalloutPerks& FalloutPerks::get()
    {
        static FalloutPerks instance;
        return instance;
    }

    void FalloutPerks::reset()
    {
        mBuilt = false;
        mPlayer.clear();
        mCompanion.clear();
        mTags = FalloutPerk::TagSkills();
        mTagsRead = false;
        mAbilities.clear();
        mPendingLevels.clear();
        mRequests.clear();
        mStats = Stats();
    }

    void FalloutPerks::build()
    {
        const MWWorld::ESMStore* current = store();
        if (mBuilt && mStore == current)
            return;
        if (mStore != current && mBuilt)
        {
            // A different set of game files: no record pointer held still stands.
            reset();
        }
        mBuilt = true;
        mStore = current;
        mSettings = FalloutPerk::Settings();
        if (current == nullptr)
            return;
        std::unordered_map<std::string, float, Misc::StringUtils::CiHash, Misc::StringUtils::CiEqual> values;
        for (const ESM4::GameSetting& setting : current->get<ESM4::GameSetting>())
        {
            if (const float* f = std::get_if<float>(&setting.mData))
                values[setting.mEditorId] = *f;
            else if (const std::int32_t* i = std::get_if<std::int32_t>(&setting.mData))
                values[setting.mEditorId] = static_cast<float>(*i);
            else if (const std::uint32_t* u = std::get_if<std::uint32_t>(&setting.mData))
                values[setting.mEditorId] = static_cast<float>(*u);
            else if (const bool* b = std::get_if<bool>(&setting.mData))
                values[setting.mEditorId] = *b ? 1.f : 0.f;
        }
        const int found = mSettings.load([&](std::string_view name) -> std::optional<float> {
            const auto it = values.find(std::string(name));
            if (it == values.end())
                return std::nullopt;
            return it->second;
        });
        Log(Debug::Info) << "Fallout perks: " << current->get<ESM4::Perk>().getSize() << " perks; " << found
                         << " of the settings from the game files: iLevelsPerPerk " << mSettings.mLevelsPerPerk
                         << ", iTraitMenuMaxNumTraits " << mSettings.mMaxTraits << ", bHideUnavailablePerks "
                         << mSettings.mHideUnavailablePerks;
    }

    const ESM4::Perk* FalloutPerks::findPerk(const ESM::RefId& perk) const
    {
        const MWWorld::ESMStore* current = store();
        if (current == nullptr || perk.empty())
            return nullptr;
        return current->get<ESM4::Perk>().search(perk);
    }

    const FalloutPerk::Settings& FalloutPerks::getSettings()
    {
        build();
        return mSettings;
    }

    FalloutPerk::PerkSet* FalloutPerks::setOf(const MWWorld::Ptr& actor, bool companion)
    {
        build();
        if (!isPlayer(actor))
            return nullptr;
        return companion ? &mCompanion : &mPlayer;
    }

    std::string FalloutPerks::nameOf(const ESM4::Perk* perk) const
    {
        if (perk == nullptr)
            return "no perk";
        std::string out = perk->mEditorId;
        if (!perk->mFullName.empty())
            out += " \"" + perk->mFullName + "\"";
        return out;
    }

    void FalloutPerks::carryOut(const FalloutPerk::RankChange& change, bool companion)
    {
        using Type = ESM4::PerkEntry::Type;
        for (const FalloutPerk::ActiveEntry& removed : change.mRemoved)
            if (removed.mEntry->mType == Type::Ability && !companion)
            {
                const auto found = std::find(mAbilities.begin(), mAbilities.end(), removed.mEntry->mAbility);
                if (found != mAbilities.end())
                    mAbilities.erase(found);
            }
        for (const FalloutPerk::ActiveEntry& applied : change.mApplied)
        {
            const ESM4::PerkEntry& entry = *applied.mEntry;
            switch (entry.mType)
            {
                case Type::Quest:
                {
                    // BGSQuestPerkEntry: the stage is set whoever holds the perk.
                    const ESM::RefId quest = ESM::RefId::formIdRefId(entry.mQuest);
                    const bool found = scripts().getQuests().setStage(quest, entry.mStage);
                    Log(Debug::Info) << "Fallout perks: " << nameOf(applied.mPerk) << " sets " << quest.toDebugString()
                                     << " stage " << int(entry.mStage)
                                     << (found ? "" : " (the quest has no such stage)");
                    break;
                }
                case Type::Ability:
                    if (companion)
                        Log(Debug::Info) << "Fallout perks: " << nameOf(applied.mPerk) << " gives the teammates "
                                         << ESM::RefId::formIdRefId(entry.mAbility).toDebugString()
                                         << "; teammates are not known here and abilities do nothing yet";
                    else
                    {
                        mAbilities.push_back(entry.mAbility);
                        Log(Debug::Info) << "Fallout perks: " << nameOf(applied.mPerk) << " gives the ability "
                                         << ESM::RefId::formIdRefId(entry.mAbility).toDebugString()
                                         << " (recorded; the magic system that would cast it is not there yet)";
                    }
                    break;
                case Type::EntryPoint:
                    break;
            }
        }
    }

    int FalloutPerks::getRank(const MWWorld::Ptr& actor, const ESM::RefId& perk, bool companion)
    {
        const FalloutPerk::PerkSet* set = setOf(actor, companion);
        const ESM4::Perk* record = findPerk(perk);
        if (set == nullptr || record == nullptr)
            return 0;
        return set->getRank(record->mId);
    }

    bool FalloutPerks::hasPerk(const MWWorld::Ptr& actor, const ESM::RefId& perk, bool companion)
    {
        return getRank(actor, perk, companion) != 0;
    }

    int FalloutPerks::addPerk(const MWWorld::Ptr& actor, const ESM::RefId& perk, bool companion)
    {
        FalloutPerk::PerkSet* set = setOf(actor, companion);
        const ESM4::Perk* record = findPerk(perk);
        if (set == nullptr || record == nullptr)
            return 0;
        const int rank = set->getRank(record->mId);
        if (rank >= record->mRanks)
            return rank;
        const FalloutPerk::RankChange change = set->setRank(*record, rank + 1);
        Log(Debug::Info) << "Fallout perks: the player " << (companion ? "(for the teammates) " : "") << "takes "
                         << nameOf(record) << " at rank " << rank + 1 << " of " << int(record->mRanks);
        carryOut(change, companion);
        return rank + 1;
    }

    bool FalloutPerks::setRank(const MWWorld::Ptr& actor, const ESM::RefId& perk, int rank, bool companion)
    {
        FalloutPerk::PerkSet* set = setOf(actor, companion);
        const ESM4::Perk* record = findPerk(perk);
        if (set == nullptr || record == nullptr || rank < 0)
            return false;
        const FalloutPerk::RankChange change = set->setRank(*record, rank);
        if (change.mChanged)
            Log(Debug::Info) << "Fallout perks: the player's " << nameOf(record) << " goes from rank "
                             << change.mOldRank << " to " << rank;
        carryOut(change, companion);
        return true;
    }

    void FalloutPerks::removePerk(const MWWorld::Ptr& actor, const ESM::RefId& perk, bool companion)
    {
        FalloutPerk::PerkSet* set = setOf(actor, companion);
        const ESM4::Perk* record = findPerk(perk);
        if (set == nullptr || record == nullptr)
            return;
        const FalloutPerk::RankChange change = set->remove(*record);
        if (!change.mChanged)
            return;
        Log(Debug::Info) << "Fallout perks: the player " << (companion ? "(for the teammates) " : "") << "loses "
                         << nameOf(record) << " (rank " << change.mOldRank << ")";
        carryOut(change, companion);
    }

    FalloutPerk::EligibilityInputs FalloutPerks::eligibilityInputs(int rank)
    {
        FalloutPerk::EligibilityInputs inputs;
        const MWWorld::Ptr pc = player();
        inputs.mPlayerLevel = FalloutActorValues::getPlayerLevel();
        inputs.mRank = rank;
        inputs.mSexMatches = [pc](const ESM4::Condition& condition) {
            // The function's own answer for the item's sex, comparison aside.
            std::vector<MWScript::FalloutConditions::ItemReport> report;
            scripts().getConditions().evaluate(std::span(&condition, 1), pc, MWWorld::Ptr(), &report);
            return !report.empty() && report[0].mTrace.mFunctionValue && *report[0].mTrace.mFunctionValue == 1.0;
        };
        inputs.mItemHolds
            = [pc](const ESM4::Condition& condition) { return holds(std::span(&condition, 1), pc, nullptr); };
        return inputs;
    }

    std::vector<FalloutPerks::PerkChoice> FalloutPerks::listFor(FalloutPerk::PerkMenu menu, bool everything)
    {
        build();
        std::vector<PerkChoice> result;
        const MWWorld::ESMStore* current = store();
        if (current == nullptr)
            return result;
        const MWWorld::Ptr pc = player();
        for (const ESM4::Perk& perk : current->get<ESM4::Perk>())
        {
            if (everything && perk.mLevel == 0)
                continue;
            if (everything && (menu == FalloutPerk::PerkMenu::Trait) != perk.mTrait)
                continue;
            PerkChoice choice;
            choice.mPerk = ESM::RefId::formIdRefId(perk.mId);
            choice.mRecord = &perk;
            choice.mRank = mPlayer.getRank(perk.mId);
            FalloutPerk::EligibilityInputs inputs = eligibilityInputs(choice.mRank);
            const ESM4::Perk* record = &perk;
            inputs.mRequirementsHold = [record, pc](std::string* why) { return holds(record->mConditions, pc, why); };
            choice.mStatus = FalloutPerk::getPerkStatus(perk, menu, inputs, mSettings);
            if (choice.mStatus.mListed || everything)
                result.push_back(std::move(choice));
        }
        // The menus sort by level, then by name.
        std::stable_sort(result.begin(), result.end(), [](const PerkChoice& a, const PerkChoice& b) {
            if (a.mRecord->mLevel != b.mRecord->mLevel)
                return a.mRecord->mLevel < b.mRecord->mLevel;
            return a.mRecord->mFullName < b.mRecord->mFullName;
        });
        return result;
    }

    std::vector<FalloutPerks::PerkChoice> FalloutPerks::listLevelUpPerks(bool everything)
    {
        return listFor(FalloutPerk::PerkMenu::LevelUp, everything);
    }

    std::vector<FalloutPerks::PerkChoice> FalloutPerks::listTraits(bool everything)
    {
        return listFor(FalloutPerk::PerkMenu::Trait, everything);
    }

    int FalloutPerks::getMaxTraits()
    {
        return getSettings().mMaxTraits;
    }

    float FalloutPerks::applyEntryPoint(int entryPoint, const MWWorld::Ptr& owner, float value,
        std::span<const MWWorld::Ptr> filters, std::vector<FalloutPerk::EntryTrace>* trace)
    {
        const FalloutPerk::EntryPointInfo* info = FalloutPerk::getEntryPoint(entryPoint);
        FalloutPerk::PerkSet* set = setOf(owner, false);
        if (info == nullptr || set == nullptr || info->mType != FalloutPerk::FunctionType::Value)
            return value;
        const std::span<const FalloutPerk::ActiveEntry> entries = set->getEntries(entryPoint);
        if (entries.empty())
            return value;
        // Every filter form the entry point names must be there, or nothing applies.
        if (filters.size() + 1 < info->mTabs.size())
            return value;
        for (std::size_t i = 0; i + 1 < info->mTabs.size(); ++i)
            if (filters[i].isEmpty())
                return value;

        const auto start = std::chrono::steady_clock::now();
        const auto tabsHold = [&](const ESM4::PerkEntry& entry) {
            if (entry.mTabs.size() != info->mTabs.size())
                return false;
            for (std::size_t tab = 0; tab < entry.mTabs.size(); ++tab)
            {
                const MWWorld::Ptr& subject = tab == 0 ? owner : filters[tab - 1];
                if (!holds(entry.mTabs[tab], subject, nullptr))
                    return false;
            }
            return true;
        };
        FalloutPerk::ValueInputs inputs;
        inputs.mActorValue = [&](int code) { return FalloutActorValues::getCurrent(owner, code); };
        inputs.mRandom = [this](float low, float high) {
            if (high <= low)
                return low;
            return std::uniform_real_distribution<float>(low, high)(mRandom);
        };
        const float result = FalloutPerk::evaluateValueEntryPoint(entryPoint, entries, value, tabsHold, inputs, trace);
        ++mStats.mEvaluations;
        mStats.mMicroseconds
            += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
        return result;
    }

    float FalloutPerks::getMaxCarryWeight(const MWWorld::Ptr& actor)
    {
        return applyEntryPoint(FalloutPerk::EntryPoint::GetMaxCarryWeight, actor,
            FalloutActorValues::getCurrent(actor, FalloutAV::CarryWeight));
    }

    void FalloutPerks::readTagSkills()
    {
        build();
        if (mTagsRead)
            return;
        mTagsRead = true;
        const MWWorld::ESMStore* current = store();
        if (current == nullptr)
            return;
        // The player's class's tag skills are where the game keeps the player's.
        const ESM4::Npc* record = nullptr;
        for (const ESM4::Npc& npc : current->get<ESM4::Npc>())
            if (npc.mId.mIndex == sPlayerRecord
                && (record == nullptr || npc.mId.mContentFile < record->mId.mContentFile))
                record = &npc;
        const ESM4::Class* actorClass
            = record == nullptr ? nullptr : current->get<ESM4::Class>().search(record->mClass);
        if (actorClass == nullptr)
            return;
        std::array<int, FalloutPerk::TagSkills::sSlots> slots{};
        for (std::size_t i = 0; i < slots.size(); ++i)
            slots[i] = actorClass->mFo3Data.mTagSkills[i];
        mTags = FalloutPerk::TagSkills(slots);
    }

    void FalloutPerks::pushTagSkills()
    {
        FalloutAV::Sheet& sheet = FalloutActorValues::getPlayerSheet();
        for (int code = FalloutAV::sFirstSkill; code < FalloutAV::sFirstSkill + FalloutAV::sSkillCount; ++code)
            sheet.setTagSkill(code, mTags.isTagged(code));
    }

    bool FalloutPerks::isTagSkill(int code)
    {
        readTagSkills();
        return mTags.isTagged(code);
    }

    bool FalloutPerks::setTagSkillSlot(int slot, int code)
    {
        readTagSkills();
        if (!mTags.setSlot(slot, code))
            return false;
        pushTagSkills();
        Log(Debug::Info) << "Fallout perks: tag slot " << slot << " is now " << skillName(code) << "; "
                         << (code < 0 ? std::string()
                                      : skillName(code) + " is "
                                        + formatNumber(FalloutActorValues::getPlayerSheet().getCurrent(code)));
        return true;
    }

    bool FalloutPerks::setTagSkill(int code, bool tagged)
    {
        readTagSkills();
        if (!mTags.setTagged(code, tagged))
            return false;
        pushTagSkills();
        Log(Debug::Info) << "Fallout perks: " << skillName(code) << (tagged ? " tagged" : " untagged") << ", now "
                         << formatNumber(FalloutActorValues::getPlayerSheet().getCurrent(code));
        return true;
    }

    int FalloutPerks::getTagSkillCount()
    {
        readTagSkills();
        return mTags.count();
    }

    std::array<int, FalloutPerk::TagSkills::sSlots> FalloutPerks::getTagSkills()
    {
        readTagSkills();
        return mTags.getSlots();
    }

    int FalloutPerks::rewardedExperience(int amount, int currentExperience, int level)
    {
        const FalloutAV::Settings& av = FalloutActorValues::getSettings();
        const MWWorld::Ptr pc = player();
        return FalloutPerk::rewardedExperience(amount, currentExperience, level, av.mMaxCharacterLevel,
            FalloutAV::requiredExperience(av.mMaxCharacterLevel, av),
            [&](float value) { return applyEntryPoint(FalloutPerk::EntryPoint::AdjustExperiencePoints, pc, value); });
    }

    void FalloutPerks::onPlayerLevelUp(int level)
    {
        build();
        mPendingLevels.push_back(level);
        if (const std::optional<PendingLevelUp> pending = getPendingLevelUp())
            Log(Debug::Info) << "Fallout perks: level " << level << " pending (" << mPendingLevels.size()
                             << " waiting); the oldest, level " << pending->mLevelUp.mLevel << ", gives "
                             << pending->mLevelUp.mSkillPoints << " skill points"
                             << (pending->mLevelUp.mPerkDue ? " and a perk" : ", no perk");
    }

    std::optional<FalloutPerks::PendingLevelUp> FalloutPerks::getPendingLevelUp()
    {
        build();
        if (mPendingLevels.empty())
            return std::nullopt;
        const MWWorld::Ptr pc = player();
        const int intelligence = static_cast<int>(FalloutAV::clampValue(
            FalloutAV::Intelligence, FalloutActorValues::getPermanent(pc, FalloutAV::Intelligence)));
        PendingLevelUp pending;
        pending.mQueued = mPendingLevels.size();
        pending.mLevelUp = FalloutPerk::makeLevelUp(mPendingLevels.front(), intelligence, mSettings, [&](float points) {
            return applyEntryPoint(FalloutPerk::EntryPoint::AdjustGainedSkillPoints, pc, points);
        });
        return pending;
    }

    bool FalloutPerks::completeLevelUp(const LevelUpChoices& choices, std::string& error)
    {
        const std::optional<PendingLevelUp> pending = getPendingLevelUp();
        if (!pending)
        {
            error = "no level-up is pending";
            return false;
        }
        int spent = 0;
        for (const auto& [code, points] : choices.mSkillPoints)
        {
            if (!FalloutAV::isSkill(code) || points < 0)
            {
                error = "not a skill, or negative points: " + std::to_string(code);
                return false;
            }
            spent += points;
        }
        if (spent > pending->mLevelUp.mSkillPoints)
        {
            error = std::to_string(spent) + " skill points spent of " + std::to_string(pending->mLevelUp.mSkillPoints);
            return false;
        }
        const MWWorld::Ptr pc = player();
        if (!choices.mPerk.empty())
        {
            if (!pending->mLevelUp.mPerkDue)
            {
                error = "no perk is due at level " + std::to_string(pending->mLevelUp.mLevel);
                return false;
            }
            const std::vector<PerkChoice> offered = listLevelUpPerks();
            const auto found = std::find_if(offered.begin(), offered.end(),
                [&](const PerkChoice& choice) { return choice.mPerk == choices.mPerk; });
            if (found == offered.end() || !found->mStatus.mAvailable)
            {
                error = nameOf(findPerk(choices.mPerk)) + " cannot be taken now"
                    + (found == offered.end() ? std::string(" (not listed)") : ": " + found->mStatus.mWhyNot);
                return false;
            }
        }

        FalloutAV::Sheet& sheet = FalloutActorValues::getPlayerSheet();
        for (const auto& [code, points] : choices.mSkillPoints)
        {
            if (points == 0)
                continue;
            // Not above 100, as the menu holds a skill (not traced in the
            // menu's code; the level-up menu is the menus' feature).
            const float base = sheet.getBase(code);
            sheet.setBase(code, std::min(base + static_cast<float>(points), 100.f));
        }
        if (!choices.mPerk.empty())
            setRank(pc, choices.mPerk, getRank(pc, choices.mPerk) + 1);
        Log(Debug::Info) << "Fallout perks: level " << pending->mLevelUp.mLevel << " completed, " << spent << " of "
                         << pending->mLevelUp.mSkillPoints << " skill points spent"
                         << (choices.mPerk.empty() ? std::string() : ", " + nameOf(findPerk(choices.mPerk)) + " taken");
        mPendingLevels.pop_front();
        return true;
    }

    void FalloutPerks::requestCharGenMenu(const CharGenRequest& request)
    {
        mRequests.push_back(request);
        Log(Debug::Info) << "Fallout perks: "
                         << (request.mKind == CharGenRequest::Kind::Special ? "AddSPECIALPoints " : "AddTagSkills ")
                         << request.mPoints << ": the character menu is asked for (" << mRequests.size()
                         << " waiting for the menus)";
    }

    std::optional<FalloutPerks::CharGenRequest> FalloutPerks::takeCharGenRequest()
    {
        if (mRequests.empty())
            return std::nullopt;
        CharGenRequest request = mRequests.front();
        mRequests.pop_front();
        return request;
    }

    std::string FalloutPerks::describe(const MWWorld::Ptr& actor)
    {
        build();
        if (!isPlayer(actor))
            return "not the player: in the original only the player holds perks";
        std::ostringstream out;
        auto list = [&](const char* title, const FalloutPerk::PerkSet& set) {
            out << title << " (" << set.getHeld().size() << "):";
            for (const FalloutPerk::PerkSet::Held& held : set.getHeld())
                out << "\n  " << nameOf(held.mPerk) << " rank " << held.mRank << " of " << int(held.mPerk->mRanks)
                    << (held.mPerk->mTrait ? " (trait)" : "");
        };
        list("perks", mPlayer);
        out << "\n";
        list("companion perks", mCompanion);
        out << "\nentry points in effect:";
        for (int ep = 0; ep < FalloutPerk::sEntryPointCount; ++ep)
            for (const FalloutPerk::ActiveEntry& active : mPlayer.getEntries(ep))
                out << "\n  " << ep << " " << FalloutPerk::getEntryPoint(ep)->mName << ": " << nameOf(active.mPerk)
                    << " " << FalloutPerk::getFunctionName(active.mEntry->mFunction) << " "
                    << formatNumber(active.mEntry->mValue1);
        out << "\nabilities recorded (" << mAbilities.size() << "):";
        for (const ESM::FormId& ability : mAbilities)
            out << " " << ESM::RefId::formIdRefId(ability).toDebugString();
        out << "\ntag skills:";
        for (int code : getTagSkills())
            out << " " << skillName(code);
        out << " (" << getTagSkillCount() << ")";
        if (const std::optional<PendingLevelUp> pending = getPendingLevelUp())
            out << "\npending level-up: level " << pending->mLevelUp.mLevel << ", " << pending->mLevelUp.mSkillPoints
                << " skill points, " << (pending->mLevelUp.mPerkDue ? "a perk due" : "no perk") << " ("
                << pending->mQueued << " waiting)";
        else
            out << "\nno level-up pending";
        out << "\ncharacter menu requests: " << mRequests.size();
        out << "\nmax carry weight " << formatNumber(getMaxCarryWeight(actor));
        return out.str();
    }

    std::string FalloutPerks::describeChoices(bool traits)
    {
        const std::vector<PerkChoice> choices = traits ? listTraits(true) : listLevelUpPerks(true);
        std::ostringstream out;
        std::size_t listed = 0, available = 0;
        for (const PerkChoice& choice : choices)
        {
            listed += choice.mStatus.mListed;
            available += choice.mStatus.mAvailable;
        }
        out << (traits ? "traits" : "level-up perks") << " at level " << FalloutActorValues::getPlayerLevel() << ": "
            << listed << " listed, " << available << " available"
            << (traits ? ", up to " + std::to_string(getMaxTraits()) + " traits" : std::string());
        for (const PerkChoice& choice : choices)
        {
            out << "\n  " << (choice.mStatus.mAvailable ? "+ " : (choice.mStatus.mListed ? "- " : "x "))
                << nameOf(choice.mRecord) << " level " << int(choice.mRecord->mLevel) << " rank " << choice.mRank << "/"
                << int(choice.mRecord->mRanks);
            if (!choice.mStatus.mWhyNot.empty())
                out << ": " << choice.mStatus.mWhyNot;
        }
        return out.str();
    }

    std::string FalloutPerks::describeEntryPoint(int entryPoint, const MWWorld::Ptr& owner, float value)
    {
        const FalloutPerk::EntryPointInfo* info = FalloutPerk::getEntryPoint(entryPoint);
        if (info == nullptr)
            return "no entry point " + std::to_string(entryPoint);
        std::vector<FalloutPerk::EntryTrace> trace;
        const float result = applyEntryPoint(entryPoint, owner, value, {}, &trace);
        std::ostringstream out;
        out << entryPoint << " " << info->mName << " (tabs";
        for (std::string_view tab : info->mTabs)
            out << " " << tab;
        out << "): " << formatNumber(value) << " -> " << formatNumber(result);
        if (info->mTabs.size() > 1)
            out << " (only the perk owner's tab can be filled from the console: entries with more tabs are left out)";
        for (const FalloutPerk::EntryTrace& step : trace)
            out << "\n  " << nameOf(step.mEntry.mPerk) << " "
                << FalloutPerk::getFunctionName(step.mEntry.mEntry->mFunction) << " "
                << formatNumber(step.mEntry.mEntry->mValue1) << ": "
                << (step.mPassed ? (step.mApplied ? "applied" : "not a value function that fits") : "tabs false")
                << ", " << formatNumber(step.mBefore) << " -> " << formatNumber(step.mAfter);
        return out.str();
    }
}
