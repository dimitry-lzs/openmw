#ifndef GAME_SCRIPT_FALLOUTDIALOGUE_H
#define GAME_SCRIPT_FALLOUTDIALOGUE_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <components/esm/formid.hpp>
#include <components/esm4/loaddial.hpp>

#include "../mwworld/ptr.hpp"

namespace ESM4
{
    struct DialogInfo;
    struct Quest;
}

namespace MWScript
{
    /// The game's topics and INFOs, arranged the way it says them: per topic,
    /// per quest (in the order of the topic's QSTI), the INFOs in the order of
    /// the topic's group, with the INFOs other topics link in (INFC/INFX) put
    /// at their index. Read-only once built.
    class FalloutDialogueIndex
    {
    public:
        struct QuestInfos
        {
            ESM::FormId mQuest;
            /// The INFOs this quest has in the topic, own ones first, then the
            /// linked ones at their index.
            std::vector<const ESM4::DialogInfo*> mInfos;
        };

        struct Topic
        {
            const ESM4::Dialogue* mRecord = nullptr;
            std::vector<QuestInfos> mQuests;
        };

        /// \a infos in any order; they are put in file order here.
        void build(std::span<const ESM4::Dialogue* const> topics, std::span<const ESM4::DialogInfo* const> infos);
        void clear();

        const Topic* findTopic(const ESM::FormId& id) const;
        /// By editor id, case-insensitively.
        const Topic* findTopic(std::string_view editorId) const;
        const ESM4::DialogInfo* findInfo(const ESM::FormId& id) const;
        /// The topic whose group holds \a info.
        const Topic* topicOf(const ESM4::DialogInfo& info) const;

        /// Topics the player knows from the start (DIAL flag 0x2), by
        /// priority.
        const std::vector<ESM::FormId>& getTopLevelTopics() const { return mTopLevel; }

        std::size_t getTopicCount() const { return mTopics.size(); }
        std::size_t getInfoCount() const { return mInfos.size(); }
        std::size_t getLinkCount() const { return mLinks; }

    private:
        std::unordered_map<ESM::FormId, Topic> mTopics;
        std::unordered_map<std::string, ESM::FormId> mTopicNames;
        std::unordered_map<ESM::FormId, const ESM4::DialogInfo*> mInfos;
        std::vector<ESM::FormId> mTopLevel;
        std::size_t mLinks = 0;
    };

    /// Does topic \a a come before topic \a b in a list of topics: higher
    /// priority first, then by name.
    bool falloutTopicBefore(const ESM4::Dialogue& a, const ESM4::Dialogue& b);

    /// The text shown for a prompt: the game drops anything in braces (the
    /// writers' notes, "{laughs}").
    std::string removeBracedText(std::string_view text);

    /// GetSpeechChallengeChance: the chance in percent a speech challenge
    /// succeeds.
    int getSpeechChallengeChance(float speech, float disposition, int difficulty, float multiplier, float speechBase,
        float dispositionMultiplier, float dispositionBase, float autoSuccess);

    /// The voice file of one line: Sound\Voice\<plugin>\<voice type>\<quest>_<topic>_<INFO>_<line>.ogg,
    /// with the quest and topic editor ids cut to fit 25 characters together.
    std::string makeFalloutVoicePath(std::string_view plugin, std::string_view voiceType, std::string_view quest,
        std::string_view topic, std::uint32_t infoFormId, unsigned lineNumber);

    struct FalloutDialogueMatchOptions
    {
        /// The game's "is conversation" switch: link-from applies whatever
        /// the previous topic was, and a deferred INFO is not returned.
        /// Say/SayTo set it.
        bool mFilter = false;
        /// The topic said before; INFOs linked from a topic (TCLF) only
        /// follow it.
        const ESM4::Dialogue* mPreviousTopic = nullptr;
    };

    /// Fallout 3/New Vegas dialogue: which INFO of a topic an actor says,
    /// the conversation with the player (greeting, what the player is
    /// offered, choices, follow-ups, goodbye), what is remembered (said once,
    /// said today, talked to the player, the topics the player knows), and
    /// when the result scripts run.
    ///
    /// The rules follow the original game (the fnv-dialogue report lists the
    /// function each comes from); the code is this engine's own. It holds no
    /// GUI: the conversation is state another layer shows, and the world is
    /// reached through the callbacks below so the rules are testable alone.
    class FalloutDialogue
    {
    public:
        /// What the world answers for the dialogue rules.
        struct World
        {
            std::function<bool(const ESM::FormId& quest)> mQuestRunning;
            /// The quest's own conditions, of the speaker with the listener.
            std::function<bool(const ESM::FormId& quest, const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener)>
                mQuestConditions;
            struct ConditionResult
            {
                bool mValue = true;
                bool mDispositionFailure = false;
            };
            std::function<ConditionResult(
                const ESM4::DialogInfo& info, const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener)>
                mInfoConditions;
            /// An actor value (FalloutAV code) of an actor; nullopt-like -1
            /// when \a actor is not one.
            std::function<float(const MWWorld::Ptr& actor, int code)> mActorValue;
            std::function<bool(const MWWorld::Ptr& actor)> mIsActor;
            std::function<bool(const MWWorld::Ptr& actor)> mIsPlayer;
            std::function<MWWorld::Ptr()> mPlayer;
            /// A number in [0, n).
            std::function<unsigned(unsigned n)> mRandom;
            /// Run the begin (false) or end (true) result script on the
            /// speaker.
            std::function<void(const ESM4::DialogInfo& info, bool end, const MWWorld::Ptr& speaker)> mRunResultScript;
            /// Whole days passed, for "say once a day".
            std::function<int()> mToday;
            /// A key for an actor that outlives the Ptr: its FormId.
            std::function<std::uint32_t(const MWWorld::Ptr& actor)> mActorKey;
            /// "Speech", "Black Widow": the name of a skill check's AVIF or
            /// PERK. Empty when the record is neither.
            std::function<std::string(const ESM::FormId& skillOrPerk)> mCheckName;
            /// A game setting, with its default when the files give none.
            std::function<float(std::string_view name, float fallback)> mSetting;
        };

        /// Why an INFO was or was not picked, for the log and the console.
        struct Trace
        {
            const ESM4::DialogInfo* mInfo = nullptr;
            ESM::FormId mQuest;
            std::string mVerdict;
        };

        struct Match
        {
            const ESM4::DialogInfo* mInfo = nullptr;
            /// Only a disposition failure kept the INFO out (an info refusal).
            bool mDeferred = false;
        };

        using MatchOptions = FalloutDialogueMatchOptions;

        /// One line in the conversation's history.
        struct Line
        {
            /// Empty for the NPC's lines; the prompt the player chose.
            std::string mPrompt;
            std::string mText;
            const ESM4::DialogInfo* mInfo = nullptr;
            unsigned mNumber = 0;
        };

        /// One thing the player can say next.
        struct Choice
        {
            /// As shown: "[Speech 50] Prompt", "[Speech 25/50] Prompt".
            std::string mText;
            std::string mPrompt;
            const ESM4::DialogInfo* mInfo = nullptr;
            ESM::FormId mTopic;
            /// The INFO has not been said yet (shown bright).
            bool mUnread = true;
            /// A skill check the player does not pass (shown disabled).
            bool mFailedCheck = false;
        };

        enum class Goodbye
        {
            InDialogue,
            /// The player picked the GOODBYE topic.
            Natural,
            /// A goodbye INFO was said.
            Forced,
            /// No topic is left to offer.
            InvalidChoiceList,
        };

        explicit FalloutDialogue(const FalloutDialogueIndex& index);

        void setWorld(World world) { mWorld = std::move(world); }

        /// A new game: forget everything said and known; the player knows the
        /// top-level topics.
        void clear();

        // --- Picking an INFO. ---
        /// The INFO \a speaker says on \a topic to \a listener (GetMatchingInfo).
        Match findInfo(const FalloutDialogueIndex::Topic& topic, const MWWorld::Ptr& speaker,
            const MWWorld::Ptr& listener, const MatchOptions& options = {}, std::vector<Trace>* trace = nullptr);
        /// The follow-up of \a info (TCFU) said next (GetMatchingFollowUpInfo).
        Match findFollowUp(const ESM4::DialogInfo& info, const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener,
            bool filter, std::vector<Trace>* trace = nullptr);
        /// The checks of one INFO in a topic, outside its quest's: why it
        /// would not be said. Empty when it would be.
        std::string whyNot(
            const ESM4::DialogInfo& info, const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener, bool& deferred);

        // --- What is remembered. ---
        bool hasBeenSaid(const ESM4::DialogInfo& info) const;
        void markSaid(const ESM4::DialogInfo& info, const MWWorld::Ptr& speaker);
        bool hasTalkedToPlayer(const MWWorld::Ptr& actor) const;
        void setTalkedToPlayer(const MWWorld::Ptr& actor);
        /// AddTopic. \return was it new?
        bool addTopic(const ESM::FormId& topic);
        const std::vector<ESM::FormId>& getKnownTopics() const;

        /// Run one result script of \a info as the game does: the script, then
        /// the INFO counts as said.
        void runResult(const ESM4::DialogInfo& info, bool end, const MWWorld::Ptr& speaker);

        // --- The conversation with the player (the dialogue menu). ---
        /// Start talking: the greeting (\a greeting, or GREETING) and what
        /// follows it. \return false when the speaker has no greeting.
        bool startConversation(const MWWorld::Ptr& speaker, const ESM::FormId& greeting = {});
        /// The player picks \a index of getChoices().
        bool choose(std::size_t index);
        /// The player leaves (the goodbye button).
        void endConversation();

        bool isInConversation() const { return mOpen; }
        const MWWorld::Ptr& getSpeaker() const { return mSpeaker; }
        const std::vector<Line>& getLines() const { return mLines; }
        std::vector<Choice> getChoices() const;
        Goodbye getGoodbye() const { return mGoodbye; }
        /// Changes whenever the conversation does, so a view knows to redraw.
        std::size_t getSerial() const { return mSerial; }

        /// The conversation opened or closed.
        void setConversationListener(std::function<void(bool open, const MWWorld::Ptr& speaker)> listener)
        {
            mConversationListener = std::move(listener);
        }
        /// A line was said, in a conversation or by Say/SayTo.
        void setLineListener(std::function<void(const Line& line, const MWWorld::Ptr& speaker)> listener)
        {
            mLineListener = std::move(listener);
        }

        /// The INFO the conversation's speaker said last; Say/SayTo's last.
        const ESM4::DialogInfo* getLastInfo() const { return mLastInfo; }

        const FalloutDialogueIndex& getIndex() const { return mIndex; }

        struct Stats
        {
            std::size_t mMatches = 0;
            std::size_t mInfosTested = 0;
            std::size_t mConversations = 0;
            std::size_t mResultScripts = 0;
            std::size_t mMicroseconds = 0;
        };
        const Stats& getStats() const { return mStats; }

        /// iDialogueDummySpeakThisIntOrBelow
        static constexpr float sDummySpeakIntelligenceDefault = 4.f;

    private:
        struct Entry
        {
            const FalloutDialogueIndex::Topic* mTopic = nullptr;
            const ESM4::DialogInfo* mInfo = nullptr;
            std::string mPrompt;
            bool mIsChoice = false;
            bool mUnread = true;
            bool mRefusal = false;
        };

        Match pick(std::span<const ESM4::DialogInfo* const> infos, const ESM::FormId& quest,
            const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener, const MatchOptions& options, bool links,
            std::vector<const ESM4::DialogInfo*>& randoms, const ESM4::DialogInfo*& deferred, bool& finished,
            std::vector<Trace>* trace);
        bool hasLowIntelligence(const MWWorld::Ptr& actor) const;
        bool saidToday(const ESM4::DialogInfo& info, const MWWorld::Ptr& speaker) const;
        bool questAvailable(const ESM::FormId& quest, const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener);
        Entry makeEntry(const FalloutDialogueIndex::Topic& topic, const ESM4::DialogInfo& info, bool refusal) const;
        void say(const Entry& entry, bool withPrompt);
        void advance();
        void loadNextTopicList();
        void buildTopicList(
            const std::vector<ESM::FormId>& topics, bool isChoiceList, const FalloutDialogueIndex::Topic* previous);
        void setGoodbyeState(const Entry& entry);
        void close();
        void changed() { ++mSerial; }
        std::string choiceText(const Entry& entry, bool& failedCheck) const;
        MWWorld::Ptr player() const;

        const FalloutDialogueIndex& mIndex;
        World mWorld;

        std::set<ESM::FormId> mSaidOnce;
        /// Speaker key -> INFO -> the day it was said.
        std::map<std::uint32_t, std::map<ESM::FormId, int>> mSaidOn;
        std::set<std::uint32_t> mTalkedToPlayer;
        std::vector<ESM::FormId> mKnownTopics;
        bool mKnownTopicsSet = false;

        bool mOpen = false;
        MWWorld::Ptr mSpeaker;
        std::vector<std::vector<Entry>> mLists;
        std::size_t mSelected = 0;
        const ESM4::DialogInfo* mLastInfo = nullptr;
        Goodbye mGoodbye = Goodbye::InDialogue;
        bool mPoppable = false;
        std::vector<Line> mLines;
        std::size_t mSerial = 0;
        int mDepth = 0;

        std::function<void(bool, const MWWorld::Ptr&)> mConversationListener;
        std::function<void(const Line&, const MWWorld::Ptr&)> mLineListener;
        Stats mStats;
    };
}

#endif
