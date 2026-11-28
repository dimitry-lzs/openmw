#include "falloutdialogue.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadinfo.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>

namespace MWScript
{
    namespace
    {
        // Topics and settings the executable defines rather than any file:
        // ANY (0xd3) stands for every previous topic in a link-from list, and
        // GOODBYE (0xd4) is the menu's own.
        constexpr std::uint32_t sAnyTopic = 0xd3;
        constexpr std::uint32_t sGoodbyeTopic = 0xd4;
        // The two persuasion topics are never listed in the menu.
        constexpr std::uint32_t sPersuasionTopics[] = { 0xfd, 0x118 };
        // Topic DATA flags with the INFO-like intelligence gates.
        constexpr std::uint8_t sTopicLowIntelligence = 0x10;
        constexpr std::uint8_t sTopicHighIntelligence = 0x20;

        constexpr std::uint8_t sTypeTopic = 0;
        constexpr std::uint8_t sTypeConversation = 1;
        constexpr std::uint32_t sRecordDeleted = 0x20;

        bool isDefinedTopic(const ESM::FormId& id, std::uint32_t index)
        {
            return id.mIndex == index && id.mIndex < 0x800;
        }

        /// The game creates an INFO's conversation data for a conversation
        /// INFO or once it has a choice, link-from or follow-up; link-from
        /// rules only look at INFOs that have it.
        bool hasConversationData(const ESM4::DialogInfo& info)
        {
            return info.mDialType == sTypeConversation || !info.mChoices.empty() || !info.mLinkFrom.empty()
                || !info.mFollowUps.empty();
        }

        bool hasResponseText(const ESM4::DialogInfo& info)
        {
            return std::any_of(info.mResponses.begin(), info.mResponses.end(),
                [](const ESM4::DialogResponse& response) { return !response.mText.empty(); });
        }

        std::string describeInfo(const ESM4::DialogInfo& info)
        {
            char buffer[16];
            std::snprintf(buffer, sizeof(buffer), "%08x", info.mId.toUint32());
            std::string text = buffer;
            if (!info.mResponses.empty())
            {
                std::string_view line = info.mResponses.front().mText;
                text += " \"" + std::string(line.substr(0, 60)) + (line.size() > 60 ? "...\"" : "\"");
            }
            return text;
        }
    }

    // --- FalloutDialogueIndex ---

    void FalloutDialogueIndex::clear()
    {
        mTopics.clear();
        mTopicNames.clear();
        mInfos.clear();
        mTopLevel.clear();
        mLinks = 0;
    }

    void FalloutDialogueIndex::build(
        std::span<const ESM4::Dialogue* const> topics, std::span<const ESM4::DialogInfo* const> infos)
    {
        clear();
        for (const ESM4::Dialogue* dial : topics)
        {
            Topic& topic = mTopics[dial->mId];
            topic.mRecord = dial;
            for (const ESM4::DialogueQuest& quest : dial->mQuestInfos)
                topic.mQuests.push_back({ quest.mQuest, {} });
            if (!dial->mEditorId.empty())
                mTopicNames[Misc::StringUtils::lowerCase(dial->mEditorId)] = dial->mId;
            if (dial->mDialFlags & ESM4::Dialogue::Flag_TopLevel)
                mTopLevel.push_back(dial->mId);
        }

        // An INFO goes after the last one of its quest in its topic (the
        // game's insert with no previous INFO), so file order is the order.
        std::vector<const ESM4::DialogInfo*> ordered(infos.begin(), infos.end());
        std::stable_sort(ordered.begin(), ordered.end(), [](const ESM4::DialogInfo* a, const ESM4::DialogInfo* b) {
            if (a->mId.mContentFile != b->mId.mContentFile)
                return a->mId.mContentFile < b->mId.mContentFile;
            return a->mFileOffset < b->mFileOffset;
        });
        for (const ESM4::DialogInfo* info : ordered)
        {
            mInfos[info->mId] = info;
            if ((info->mFlags & sRecordDeleted) != 0)
                continue;
            auto found = mTopics.find(info->mTopic);
            if (found == mTopics.end() || info->mQuest.isZeroOrUnset())
                continue;
            std::vector<QuestInfos>& quests = found->second.mQuests;
            auto quest = std::find_if(
                quests.begin(), quests.end(), [&](const QuestInfos& entry) { return entry.mQuest == info->mQuest; });
            // An INFO of a quest the topic does not name gets an entry of its
            // own after the named ones, as the game creates one.
            if (quest == quests.end())
                quest = quests.insert(quests.end(), { info->mQuest, {} });
            quest->mInfos.push_back(info);
        }

        // INFC/INFX: INFOs of other topics said in this one. A link to an INFO
        // the quest already has, or to one that does not exist, is dropped.
        for (const ESM4::Dialogue* dial : topics)
        {
            Topic& topic = mTopics[dial->mId];
            for (const ESM4::DialogueQuest& questLinks : dial->mQuestInfos)
            {
                auto quest = std::find_if(topic.mQuests.begin(), topic.mQuests.end(),
                    [&](const QuestInfos& entry) { return entry.mQuest == questLinks.mQuest; });
                if (quest == topic.mQuests.end())
                    continue;
                // Linked INFOs go among the quest's own ones; a link to one of
                // those is dropped.
                const std::vector<const ESM4::DialogInfo*> own = quest->mInfos;
                for (const ESM4::DialogueInfoLink& link : questLinks.mLinks)
                {
                    auto info = mInfos.find(link.mInfo);
                    if (info == mInfos.end())
                        continue;
                    if (std::find(own.begin(), own.end(), info->second) != own.end()
                        || std::find(quest->mInfos.begin(), quest->mInfos.end(), info->second) != quest->mInfos.end())
                        continue;
                    std::size_t at = quest->mInfos.size();
                    if (link.mIndex >= 0 && static_cast<std::size_t>(link.mIndex) <= quest->mInfos.size())
                        at = static_cast<std::size_t>(link.mIndex);
                    quest->mInfos.insert(quest->mInfos.begin() + at, info->second);
                    ++mLinks;
                }
            }
        }

        std::stable_sort(mTopLevel.begin(), mTopLevel.end(), [this](const ESM::FormId& a, const ESM::FormId& b) {
            return falloutTopicBefore(*mTopics.at(a).mRecord, *mTopics.at(b).mRecord);
        });
    }

    const FalloutDialogueIndex::Topic* FalloutDialogueIndex::findTopic(const ESM::FormId& id) const
    {
        auto found = mTopics.find(id);
        return found == mTopics.end() ? nullptr : &found->second;
    }

    const FalloutDialogueIndex::Topic* FalloutDialogueIndex::findTopic(std::string_view editorId) const
    {
        auto found = mTopicNames.find(Misc::StringUtils::lowerCase(editorId));
        return found == mTopicNames.end() ? nullptr : findTopic(found->second);
    }

    const ESM4::DialogInfo* FalloutDialogueIndex::findInfo(const ESM::FormId& id) const
    {
        auto found = mInfos.find(id);
        return found == mInfos.end() ? nullptr : found->second;
    }

    const FalloutDialogueIndex::Topic* FalloutDialogueIndex::topicOf(const ESM4::DialogInfo& info) const
    {
        return findTopic(info.mTopic);
    }

    bool falloutTopicBefore(const ESM4::Dialogue& a, const ESM4::Dialogue& b)
    {
        // Priorities closer than 0.001 are equal; then by name. (The game's
        // name test compares first letters and then the names the other way
        // round, which orders some names backwards; this is plain
        // alphabetical.)
        const float difference = b.mPriority - a.mPriority;
        if (difference > 0.001f)
            return false;
        if (difference < -0.001f)
            return true;
        return Misc::StringUtils::ciLess(a.mTopicName, b.mTopicName);
    }

    std::string removeBracedText(std::string_view text)
    {
        std::string out;
        int depth = 0;
        for (char c : text)
        {
            if (c == '{')
                ++depth;
            else if (c == '}' && depth > 0)
                --depth;
            else if (depth == 0)
                out += c;
        }
        // "{laughs} Sure." leaves a space at the front.
        const auto first = out.find_first_not_of(' ');
        if (first == std::string::npos)
            return {};
        const auto last = out.find_last_not_of(' ');
        return out.substr(first, last - first + 1);
    }

    int getSpeechChallengeChance(float speech, float disposition, int difficulty, float multiplier, float speechBase,
        float dispositionMultiplier, float dispositionBase, float autoSuccess)
    {
        const float speechFactor = 1.f + multiplier * (speech - speechBase) / 100.f;
        const float dispositionFactor = 1.f + dispositionMultiplier * (disposition - dispositionBase) / 100.f;
        const float difficultyFactor = static_cast<float>(100 - difficulty) / 100.f;
        const float chance = speechFactor * dispositionFactor * difficultyFactor;
        if (chance > autoSuccess)
            return 100;
        return static_cast<int>(chance * 100.f + 0.5f);
    }

    std::string makeFalloutVoicePath(std::string_view plugin, std::string_view voiceType, std::string_view quest,
        std::string_view topic, std::uint32_t infoFormId, unsigned lineNumber)
    {
        // The quest and topic editor ids together fit 25 characters: the
        // quest gets 10, and the topic 15 plus what a shorter quest leaves.
        if (quest.size() + topic.size() > 25)
        {
            std::size_t topicMax = 15;
            if (quest.size() > 10)
                quest = quest.substr(0, 10);
            else
                topicMax += 10 - quest.size();
            topic = topic.substr(0, std::min(topic.size(), topicMax));
        }
        char id[16];
        std::snprintf(id, sizeof(id), "%08X", infoFormId & 0x00ffffff);
        std::string path = "sound\\voice\\";
        path += plugin;
        path += '\\';
        path += voiceType;
        path += '\\';
        path += quest;
        path += '_';
        path += topic;
        path += '_';
        path += id;
        path += '_';
        path += std::to_string(lineNumber);
        path += ".ogg";
        return Misc::StringUtils::lowerCase(path);
    }

    // --- FalloutDialogue: picking an INFO ---

    FalloutDialogue::FalloutDialogue(const FalloutDialogueIndex& index)
        : mIndex(index)
    {
    }

    void FalloutDialogue::clear()
    {
        if (mOpen)
        {
            mOpen = false;
            if (mConversationListener)
                mConversationListener(false, mSpeaker);
        }
        mSaidOnce.clear();
        mSaidOn.clear();
        mTalkedToPlayer.clear();
        mKnownTopics.clear();
        mKnownTopicsSet = false;
        mSpeaker = {};
        mLists.clear();
        mLines.clear();
        mLastInfo = nullptr;
        mGoodbye = Goodbye::InDialogue;
        changed();
    }

    MWWorld::Ptr FalloutDialogue::player() const
    {
        return mWorld.mPlayer ? mWorld.mPlayer() : MWWorld::Ptr();
    }

    bool FalloutDialogue::hasLowIntelligence(const MWWorld::Ptr& actor) const
    {
        if (!mWorld.mActorValue || (mWorld.mIsActor && !mWorld.mIsActor(actor)))
            return false;
        const float threshold = mWorld.mSetting
            ? mWorld.mSetting("iDialogueDummySpeakThisIntOrBelow", sDummySpeakIntelligenceDefault)
            : sDummySpeakIntelligenceDefault;
        return mWorld.mActorValue(actor, 9 /* Intelligence */) <= threshold;
    }

    bool FalloutDialogue::saidToday(const ESM4::DialogInfo& info, const MWWorld::Ptr& speaker) const
    {
        const std::uint32_t key = mWorld.mActorKey ? mWorld.mActorKey(speaker) : 0;
        auto actor = mSaidOn.find(key);
        if (actor == mSaidOn.end())
            return false;
        auto said = actor->second.find(info.mId);
        return said != actor->second.end() && mWorld.mToday && said->second == mWorld.mToday();
    }

    bool FalloutDialogue::questAvailable(
        const ESM::FormId& quest, const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener)
    {
        if (mWorld.mQuestRunning && !mWorld.mQuestRunning(quest))
            return false;
        return !mWorld.mQuestConditions || mWorld.mQuestConditions(quest, speaker, listener);
    }

    std::string FalloutDialogue::whyNot(
        const ESM4::DialogInfo& info, const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener, bool& deferred)
    {
        deferred = false;
        if ((info.mFlags & sRecordDeleted) != 0)
            return "deleted";
        if (info.hasFlag(ESM4::INFO_SayOnceADay) && saidToday(info, speaker))
            return "said today (say once a day)";
        if (info.hasFlag(ESM4::INFO_SayOnce) && hasBeenSaid(info))
            return "said once";
        // An INFO for a dim listener is only said to one of intelligence
        // iDialogueDummySpeakThisIntOrBelow or below, and one for a bright
        // listener only to the others.
        if (hasLowIntelligence(listener))
        {
            if (info.hasFlag(ESM4::INFO_HighIntelligence))
                return "high intelligence only";
        }
        else if (info.hasFlag(ESM4::INFO_LowIntelligence))
            return "low intelligence only";
        ++mStats.mInfosTested;
        if (mWorld.mInfoConditions)
        {
            const World::ConditionResult result = mWorld.mInfoConditions(info, speaker, listener);
            deferred = result.mDispositionFailure;
            if (!result.mValue)
                return result.mDispositionFailure ? "conditions (disposition)" : "conditions";
        }
        return {};
    }

    FalloutDialogue::Match FalloutDialogue::pick(std::span<const ESM4::DialogInfo* const> infos,
        const ESM::FormId& quest, const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener,
        const MatchOptions& options, bool /*links*/, std::vector<const ESM4::DialogInfo*>& randoms,
        const ESM4::DialogInfo*& deferred, bool& finished, std::vector<Trace>* trace)
    {
        const ESM4::Dialogue* previous = options.mPreviousTopic;
        for (const ESM4::DialogInfo* info : infos)
        {
            bool infoDeferred = false;
            std::string why = whyNot(*info, speaker, listener, infoDeferred);
            bool select = why.empty();
            if (select && (options.mFilter || (previous != nullptr && previous->mDialType == sTypeTopic))
                && hasConversationData(*info))
            {
                if (previous != nullptr)
                {
                    // Said only after one of the topics it is linked from, or
                    // after anything when one of them is ANY.
                    select = std::any_of(info->mLinkFrom.begin(), info->mLinkFrom.end(), [&](const ESM::FormId& from) {
                        return from == previous->mId || isDefinedTopic(from, sAnyTopic);
                    });
                    if (!options.mFilter && info->mLinkFrom.empty())
                        select = true;
                }
                else if (!info->mLinkFrom.empty() && !(mWorld.mIsPlayer && mWorld.mIsPlayer(listener)))
                    select = false;
                if (!select)
                    why = "link-from";
            }
            if (select)
            {
                if (info->hasFlag(ESM4::INFO_RandomEnd))
                    finished = true;
                if (randoms.empty() && !info->hasFlag(ESM4::INFO_Random))
                {
                    if (trace)
                        trace->push_back({ info, quest, "picked" });
                    return { info, false };
                }
                if (!info->hasFlag(ESM4::INFO_Random))
                {
                    // A plain INFO after random ones ends the random group.
                    if (trace)
                        trace->push_back({ info, quest, "ends the random group" });
                    finished = true;
                    return {};
                }
                randoms.push_back(info);
                if (trace)
                    trace->push_back({ info, quest, finished ? "random candidate (random end)" : "random candidate" });
            }
            else if (trace)
                trace->push_back({ info, quest, why });
            if (!options.mFilter && infoDeferred)
                deferred = info;
            if (finished)
                return {};
        }
        return {};
    }

    FalloutDialogue::Match FalloutDialogue::findInfo(const FalloutDialogueIndex::Topic& topic,
        const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener, const MatchOptions& options,
        std::vector<Trace>* trace)
    {
        const auto start = std::chrono::steady_clock::now();
        ++mStats.mMatches;
        Match result;
        if (topic.mRecord == nullptr || (topic.mRecord->mFlags & sRecordDeleted) != 0)
            return result;

        std::vector<const ESM4::DialogInfo*> randoms;
        const ESM4::DialogInfo* deferred = nullptr;
        bool finished = false;
        for (const FalloutDialogueIndex::QuestInfos& quest : topic.mQuests)
        {
            if (finished)
                break;
            if (!questAvailable(quest.mQuest, speaker, listener))
            {
                if (trace && !quest.mInfos.empty())
                    trace->push_back({ nullptr, quest.mQuest, "quest not running or its conditions false" });
                continue;
            }
            const Match match = pick(
                quest.mInfos, quest.mQuest, speaker, listener, options, true, randoms, deferred, finished, trace);
            if (match.mInfo != nullptr)
            {
                result = match;
                break;
            }
        }
        if (result.mInfo == nullptr)
        {
            if (!randoms.empty())
            {
                const unsigned pickIndex = mWorld.mRandom ? mWorld.mRandom(static_cast<unsigned>(randoms.size())) : 0;
                result.mInfo = randoms[std::min<std::size_t>(pickIndex, randoms.size() - 1)];
                if (trace)
                    trace->push_back({ result.mInfo, result.mInfo->mQuest,
                        "picked at random from " + std::to_string(randoms.size()) });
            }
            else if (!options.mFilter && deferred != nullptr)
            {
                result.mInfo = deferred;
                result.mDeferred = true;
                if (trace)
                    trace->push_back({ deferred, deferred->mQuest, "picked: only disposition kept it out" });
            }
        }
        mStats.mMicroseconds += static_cast<std::size_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count());
        return result;
    }

    FalloutDialogue::Match FalloutDialogue::findFollowUp(const ESM4::DialogInfo& from, const MWWorld::Ptr& speaker,
        const MWWorld::Ptr& listener, bool filter, std::vector<Trace>* trace)
    {
        std::vector<const ESM4::DialogInfo*> randoms;
        const ESM4::DialogInfo* deferred = nullptr;
        bool finished = false;
        // Each follow-up is tested with its own quest; link-from does not
        // apply to them.
        for (const ESM::FormId& id : from.mFollowUps)
        {
            if (finished)
                break;
            const ESM4::DialogInfo* info = mIndex.findInfo(id);
            if (info == nullptr || !questAvailable(info->mQuest, speaker, listener))
            {
                if (trace && info != nullptr)
                    trace->push_back({ info, info->mQuest, "quest not running or its conditions false" });
                continue;
            }
            MatchOptions options;
            options.mFilter = filter;
            const ESM4::DialogInfo* one[] = { info };
            const Match match
                = pick(one, info->mQuest, speaker, listener, options, false, randoms, deferred, finished, trace);
            if (match.mInfo != nullptr)
                return match;
        }
        if (!randoms.empty())
        {
            const unsigned index = mWorld.mRandom ? mWorld.mRandom(static_cast<unsigned>(randoms.size())) : 0;
            return { randoms[std::min<std::size_t>(index, randoms.size() - 1)], false };
        }
        if (!filter && deferred != nullptr)
            return { deferred, true };
        return {};
    }

    // --- What is remembered ---

    bool FalloutDialogue::hasBeenSaid(const ESM4::DialogInfo& info) const
    {
        return mSaidOnce.count(info.mId) != 0;
    }

    void FalloutDialogue::markSaid(const ESM4::DialogInfo& info, const MWWorld::Ptr& speaker)
    {
        mSaidOnce.insert(info.mId);
        if (info.hasFlag(ESM4::INFO_SayOnceADay) && mWorld.mToday)
            mSaidOn[mWorld.mActorKey ? mWorld.mActorKey(speaker) : 0][info.mId] = mWorld.mToday();
    }

    bool FalloutDialogue::hasTalkedToPlayer(const MWWorld::Ptr& actor) const
    {
        return mTalkedToPlayer.count(mWorld.mActorKey ? mWorld.mActorKey(actor) : 0) != 0;
    }

    void FalloutDialogue::setTalkedToPlayer(const MWWorld::Ptr& actor)
    {
        mTalkedToPlayer.insert(mWorld.mActorKey ? mWorld.mActorKey(actor) : 0);
    }

    const std::vector<ESM::FormId>& FalloutDialogue::getKnownTopics() const
    {
        if (!mKnownTopicsSet)
        {
            auto& self = const_cast<FalloutDialogue&>(*this);
            self.mKnownTopics = mIndex.getTopLevelTopics();
            self.mKnownTopicsSet = true;
        }
        return mKnownTopics;
    }

    bool FalloutDialogue::addTopic(const ESM::FormId& id)
    {
        const FalloutDialogueIndex::Topic* topic = mIndex.findTopic(id);
        if (topic == nullptr)
            return false;
        getKnownTopics();
        if (std::find(mKnownTopics.begin(), mKnownTopics.end(), id) != mKnownTopics.end())
            return false;
        // Added at the front, then the list is sorted by priority again.
        mKnownTopics.insert(mKnownTopics.begin(), id);
        std::stable_sort(mKnownTopics.begin(), mKnownTopics.end(), [this](const ESM::FormId& a, const ESM::FormId& b) {
            return falloutTopicBefore(*mIndex.findTopic(a)->mRecord, *mIndex.findTopic(b)->mRecord);
        });
        Log(Debug::Verbose) << "Fallout dialogue: the player learns topic " << topic->mRecord->mEditorId;
        return true;
    }

    void FalloutDialogue::runResult(const ESM4::DialogInfo& info, bool end, const MWWorld::Ptr& speaker)
    {
        if (++mDepth <= 16)
        {
            const ESM4::ScriptDefinition& script = end ? info.mEndScript : info.mScript;
            if (!script.scriptSource.empty() && mWorld.mRunResultScript)
            {
                ++mStats.mResultScripts;
                mWorld.mRunResultScript(info, end, speaker);
            }
        }
        else
            Log(Debug::Warning) << "Fallout dialogue: result scripts nested too deep at INFO " << describeInfo(info);
        --mDepth;
        markSaid(info, speaker);
    }

    // --- The conversation ---

    FalloutDialogue::Entry FalloutDialogue::makeEntry(
        const FalloutDialogueIndex::Topic& topic, const ESM4::DialogInfo& info, bool refusal) const
    {
        Entry entry;
        entry.mTopic = &topic;
        entry.mInfo = &info;
        entry.mRefusal = refusal || info.hasFlag(ESM4::INFO_InfoRefusal);
        entry.mUnread = !hasBeenSaid(info);
        entry.mIsChoice = !info.mChoices.empty();
        // A dim player says the topic's dumb text when it has one; otherwise
        // the INFO's prompt, else the topic's name.
        if (!topic.mRecord->mTextDumb.empty() && hasLowIntelligence(player()))
            entry.mPrompt = topic.mRecord->mTextDumb;
        else if (!info.mPrompt.empty())
            entry.mPrompt = info.mPrompt;
        else
            entry.mPrompt = topic.mRecord->mTopicName;
        entry.mPrompt = removeBracedText(entry.mPrompt);
        return entry;
    }

    void FalloutDialogue::say(const Entry& entry, bool withPrompt)
    {
        const ESM4::DialogInfo& info = *entry.mInfo;
        bool first = true;
        for (const ESM4::DialogResponse& response : info.mResponses)
        {
            if (response.mText.empty())
                continue;
            Line line;
            if (first && withPrompt)
                line.mPrompt = entry.mPrompt;
            first = false;
            line.mText = response.mText;
            line.mInfo = &info;
            line.mNumber = response.mNumber;
            mLines.push_back(line);
            if (mLineListener)
                mLineListener(line, mSpeaker);
        }
        // The lines are shown at once, so they are over now: the end result
        // script runs, which the game runs when the speech stops.
        runResult(info, true, mSpeaker);
        changed();
    }

    void FalloutDialogue::setGoodbyeState(const Entry& entry)
    {
        if (entry.mInfo->hasFlag(ESM4::INFO_Goodbye))
            mGoodbye = Goodbye::Forced;
        else if (isDefinedTopic(entry.mTopic->mRecord->mId, sGoodbyeTopic))
            mGoodbye = Goodbye::Natural;
    }

    bool FalloutDialogue::startConversation(const MWWorld::Ptr& speaker, const ESM::FormId& greetingId)
    {
        if (mOpen)
            close();

        const FalloutDialogueIndex::Topic* greeting = nullptr;
        if (greetingId.isSet())
            greeting = mIndex.findTopic(greetingId);
        if (greeting == nullptr)
            greeting = mIndex.findTopic("GREETING");
        if (greeting == nullptr)
        {
            Log(Debug::Warning) << "Fallout dialogue: no GREETING topic in the files";
            return false;
        }

        const MWWorld::Ptr listener = player();
        std::vector<Trace> trace;
        const Match match = findInfo(*greeting, speaker, listener, {}, &trace);
        for (const Trace& step : trace)
            Log(step.mVerdict.starts_with("picked") ? Debug::Info : Debug::Verbose)
                << "Fallout dialogue: " << greeting->mRecord->mEditorId << " "
                << (step.mInfo ? describeInfo(*step.mInfo) : std::string("(quest)")) << ": " << step.mVerdict;
        if (match.mInfo == nullptr)
        {
            Log(Debug::Info) << "Fallout dialogue: no " << greeting->mRecord->mEditorId << " INFO for this speaker";
            return false;
        }

        ++mStats.mConversations;
        mOpen = true;
        mSpeaker = speaker;
        mLines.clear();
        mLists.clear();
        mGoodbye = Goodbye::InDialogue;
        mPoppable = false;
        setTalkedToPlayer(speaker);

        const FalloutDialogueIndex::Topic* owner = mIndex.topicOf(*match.mInfo);
        Entry entry = makeEntry(owner != nullptr ? *owner : *greeting, *match.mInfo, match.mDeferred);
        entry.mTopic = greeting;
        mLists.push_back({ entry });
        mSelected = 0;
        if (mConversationListener)
            mConversationListener(true, speaker);

        for (const ESM::FormId& topic : match.mInfo->mAddTopics)
            addTopic(topic);
        runResult(*match.mInfo, false, speaker);
        if (match.mInfo->hasFlag(ESM4::INFO_Goodbye))
            mGoodbye = Goodbye::Forced;
        mLastInfo = match.mInfo;
        if (mOpen)
        {
            say(entry, false);
            if (mOpen)
                advance();
        }
        changed();
        return true;
    }

    void FalloutDialogue::advance()
    {
        // What follows a said INFO: its follow-ups, one after another, then
        // the player's next choices.
        int guard = 0;
        while (mOpen && mLastInfo != nullptr && mGoodbye != Goodbye::Forced && !mLastInfo->hasFlag(ESM4::INFO_Goodbye)
            && ++guard < 64)
        {
            std::vector<Trace> trace;
            const Match follow = findFollowUp(*mLastInfo, mSpeaker, player(), false, &trace);
            if (follow.mInfo == nullptr)
            {
                mLastInfo = nullptr;
                break;
            }
            Log(Debug::Info) << "Fallout dialogue: follow-up " << describeInfo(*follow.mInfo);
            const FalloutDialogueIndex::Topic* topic = mLists.back()[mSelected].mTopic;
            Entry entry = makeEntry(*topic, *follow.mInfo, false);
            mLists.push_back({ mLists.back().front(), entry });
            mSelected = 1;
            setGoodbyeState(entry);
            if (!follow.mInfo->hasFlag(ESM4::INFO_RunForRumors))
                runResult(*follow.mInfo, false, mSpeaker);
            mLastInfo = follow.mInfo;
            if (!mOpen)
                return;
            say(entry, false);
        }
        if (!mOpen)
            return;

        // After a goodbye nobody sees the next list: only its topics are
        // learned. (The game builds it anyway and then closes.)
        if (mGoodbye != Goodbye::InDialogue)
        {
            const Entry& selected = mLists.back()[std::min(mSelected, mLists.back().size() - 1)];
            for (const ESM::FormId& topic : selected.mInfo->mAddTopics)
                addTopic(topic);
            close();
            changed();
            return;
        }
        const auto start = std::chrono::steady_clock::now();
        const std::size_t tested = mStats.mInfosTested;
        loadNextTopicList();
        Log(Debug::Info)
            << "Fallout dialogue: " << (mLists.back().size() - 1) << " choices offered, "
            << (mStats.mInfosTested - tested) << " INFOs tested in "
            << std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count()
            << " us";
        if (mLists.back().size() <= 1 && mGoodbye == Goodbye::InDialogue)
            mGoodbye = Goodbye::InvalidChoiceList;
        if (mGoodbye != Goodbye::InDialogue)
            close();
        changed();
    }

    void FalloutDialogue::loadNextTopicList()
    {
        std::vector<Entry>& list = mLists.back();
        const Entry selected = list[std::min(mSelected, list.size() - 1)];
        for (const ESM::FormId& topic : selected.mInfo->mAddTopics)
            addTopic(topic);

        if (mPoppable && !selected.mIsChoice && mLists.size() > 1)
        {
            mLists.pop_back();
            mPoppable = false;
            return;
        }
        const std::vector<ESM::FormId> topics = selected.mIsChoice ? selected.mInfo->mChoices : getKnownTopics();
        // The first entry (the greeting) stays; everything else is rebuilt.
        list.resize(1);
        buildTopicList(topics, selected.mIsChoice, selected.mTopic);
        mPoppable = false;
    }

    void FalloutDialogue::buildTopicList(
        const std::vector<ESM::FormId>& topics, bool isChoiceList, const FalloutDialogueIndex::Topic* previous)
    {
        std::vector<Entry>& list = mLists.back();
        const MWWorld::Ptr listener = player();
        const bool dim = hasLowIntelligence(listener);
        MatchOptions options;
        options.mPreviousTopic = previous != nullptr ? previous->mRecord : nullptr;
        for (const ESM::FormId& id : topics)
        {
            const FalloutDialogueIndex::Topic* topic = mIndex.findTopic(id);
            if (topic == nullptr)
                continue;
            if (std::any_of(std::begin(sPersuasionTopics), std::end(sPersuasionTopics),
                    [&](std::uint32_t persuasion) { return isDefinedTopic(id, persuasion); }))
                continue;
            const std::uint8_t flags = topic->mRecord->mDialFlags;
            if (dim ? (flags & sTopicHighIntelligence) != 0 : (flags & sTopicLowIntelligence) != 0)
                continue;
            const Match match = findInfo(*topic, mSpeaker, listener, options);
            if (match.mInfo == nullptr || !hasResponseText(*match.mInfo))
                continue;
            if (std::any_of(list.begin() + 1, list.end(), [&](const Entry& e) { return e.mInfo == match.mInfo; }))
                continue;
            list.push_back(makeEntry(*topic, *match.mInfo, match.mDeferred));
        }
        // The top-level list is in priority order; a choice list in the order
        // the INFO gives. (The game sorts the whole list, greeting included,
        // and then skips its first entry; a topic of higher priority than the
        // greeting would take the greeting's place. Here the greeting stays
        // first.)
        if (!isChoiceList)
            std::stable_sort(list.begin() + 1, list.end(), [](const Entry& a, const Entry& b) {
                return a.mTopic->mRecord->mPriority > b.mTopic->mRecord->mPriority;
            });
    }

    std::string FalloutDialogue::choiceText(const Entry& entry, bool& failedCheck) const
    {
        failedCheck = false;
        const ESM4::DialogInfo& info = *entry.mInfo;
        if (info.mSkillOrPerk.isZeroOrUnset() || !mWorld.mCheckName)
            return entry.mPrompt;
        const std::string name = mWorld.mCheckName(info.mSkillOrPerk);
        if (name.empty())
            return entry.mPrompt;
        std::string text = "[" + name;
        if (info.hasFlag(ESM4::INFO_SpeechChallenge))
        {
            // Only three INFOs of FalloutNV.esm are speech challenges: the
            // chance is shown.
            static const char* difficulties[] = { "", "iSpeechChallengeDifficultyVeryEasy",
                "iSpeechChallengeDifficultyEasy", "iSpeechChallengeDifficultyAverage", "iSpeechChallengeDifficultyHard",
                "iSpeechChallengeDifficultyVeryHard" };
            static const float fallback[] = { -1.f, 0.f, 25.f, 50.f, 75.f, 100.f };
            const std::uint32_t level = std::min<std::uint32_t>(info.mDifficulty == 0 ? 1 : info.mDifficulty, 5);
            const auto setting = [&](std::string_view key, float value) {
                return mWorld.mSetting ? mWorld.mSetting(key, value) : value;
            };
            const int chance = getSpeechChallengeChance(mWorld.mActorValue ? mWorld.mActorValue(player(), 43) : 0.f,
                setting("fSpeechChallengeDispositionBase", 50.f),
                static_cast<int>(setting(difficulties[level], fallback[level])),
                setting("fSpeechChallengeMultiplier", 1.f), setting("fSpeechChallengeSpeechBase", 50.f),
                setting("fSpeechChallengeDispositionMultiplier", 2.f), setting("fSpeechChallengeDispositionBase", 50.f),
                setting("fSpeechAutoSuccessThreshold", 0.8f));
            text += ", " + std::to_string(chance) + "%";
        }
        else
        {
            // A skill check shows the first GetActorValue condition's number,
            // and the player's own when it is short of it.
            for (const ESM4::Condition& condition : info.mConditions)
            {
                if (condition.mFunction != 14)
                    continue;
                const int required = static_cast<int>(condition.mValue);
                const int current
                    = mWorld.mActorValue ? static_cast<int>(mWorld.mActorValue(player(), condition.getInt(0))) : 0;
                if (current < required)
                {
                    text += " " + std::to_string(current) + "/" + std::to_string(required);
                    failedCheck = true;
                }
                else
                    text += " " + std::to_string(required);
                break;
            }
        }
        return text + "] " + entry.mPrompt;
    }

    std::vector<FalloutDialogue::Choice> FalloutDialogue::getChoices() const
    {
        std::vector<Choice> choices;
        if (!mOpen || mLists.empty())
            return choices;
        const std::vector<Entry>& list = mLists.back();
        for (std::size_t i = 1; i < list.size(); ++i)
        {
            Choice choice;
            choice.mPrompt = list[i].mPrompt;
            choice.mText = choiceText(list[i], choice.mFailedCheck);
            choice.mInfo = list[i].mInfo;
            choice.mTopic = list[i].mTopic->mRecord->mId;
            choice.mUnread = list[i].mUnread && !list[i].mInfo->hasFlag(ESM4::INFO_AlwaysDarken);
            choices.push_back(std::move(choice));
        }
        return choices;
    }

    bool FalloutDialogue::choose(std::size_t index)
    {
        if (!mOpen || mLists.empty() || index + 1 >= mLists.back().size())
            return false;
        mSelected = index + 1;
        Entry& entry = mLists.back()[mSelected];
        entry.mUnread = false;
        Log(Debug::Info) << "Fallout dialogue: the player says \"" << entry.mPrompt << "\" ("
                         << entry.mTopic->mRecord->mEditorId << ", INFO " << describeInfo(*entry.mInfo) << ")";
        if (entry.mInfo->hasFlag(ESM4::INFO_SpeechChallenge))
            Log(Debug::Warning) << "Fallout dialogue: speech challenge INFO said as a plain choice; the challenge "
                                   "roll is not implemented";
        const Entry chosen = entry;
        setGoodbyeState(chosen);
        if (!chosen.mInfo->hasFlag(ESM4::INFO_RunForRumors))
            runResult(*chosen.mInfo, false, mSpeaker);
        mLastInfo = chosen.mInfo;
        if (!mOpen)
            return true;
        say(chosen, true);
        if (mOpen)
            advance();
        changed();
        return true;
    }

    void FalloutDialogue::endConversation()
    {
        if (mOpen)
            close();
    }

    void FalloutDialogue::close()
    {
        if (!mOpen)
            return;
        // A conversation cut short by a goodbye INFO or an empty list still
        // teaches the last INFO's topics.
        if ((mGoodbye == Goodbye::Forced || mGoodbye == Goodbye::InvalidChoiceList) && mLastInfo != nullptr
            && !mLastInfo->hasFlag(ESM4::INFO_Goodbye))
        {
            for (const ESM::FormId& topic : mLastInfo->mAddTopics)
                addTopic(topic);
        }
        if (mGoodbye == Goodbye::InvalidChoiceList)
            Log(Debug::Info) << "Fallout dialogue: nothing left to say; the conversation ends";
        mOpen = false;
        changed();
        if (mConversationListener)
            mConversationListener(false, mSpeaker);
    }
}
