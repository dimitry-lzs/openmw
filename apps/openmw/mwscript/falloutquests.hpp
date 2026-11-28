#ifndef GAME_SCRIPT_FALLOUTQUESTS_H
#define GAME_SCRIPT_FALLOUTQUESTS_H

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <components/esm/refid.hpp>

namespace ESM4
{
    struct Quest;
    struct QuestLogEntry;
    struct TargetCondition;
}

namespace MWScript
{
    /// The four states an objective is in, as the game numbers them.
    enum class QuestObjectiveState
    {
        Dormant = 0,
        Displayed = 1,
        Completed = 2,
        CompletedDisplayed = 3,
    };

    /// What the player is told about. The FNV HUD does not exist yet, so
    /// these are logged and shown in the engine's message box.
    enum class QuestNotice
    {
        QuestStarted, // the first objective of a quest was displayed
        QuestCompleted,
        QuestFailed,
        ObjectiveDisplayed,
        ObjectiveCompleted,
        LogEntryAdded,
    };

    /// The state of every Fallout 3/New Vegas quest: running, completed,
    /// failed, the stages that are done, the objectives' states, and when the
    /// quest's script runs next. Owned by FalloutScripts.
    ///
    /// The behaviour follows the original game (see the fnv-quests report for
    /// which function each rule comes from); the code is this engine's own.
    /// The record side -- what the stages and objectives are -- is
    /// ESM4::Quest, and this class only holds what changes during play.
    class FalloutQuests
    {
    public:
        /// The game's default time between two runs of a quest script, in
        /// seconds, for a quest whose DATA gives none (357 of 436 in
        /// FalloutNV.esm): fQuestScriptDelayTime.
        static constexpr float sDefaultScriptDelay = 5.f;

        /// Runs a stage's log entry result script. \a entry is a log entry of
        /// \a quest's stage \a stageIndex (the index in ESM4::Quest::mStages,
        /// not the stage number).
        using ResultScriptRunner = std::function<void(const ESM4::Quest& quest, std::size_t stageIndex,
            std::size_t entryIndex, const ESM4::QuestLogEntry& entry)>;
        /// Do \a conditions hold for the player? Supplied by the conditions
        /// evaluator once it is integrated; until then a log entry that has
        /// conditions does not happen, and the log says so.
        using ConditionEvaluator
            = std::function<bool(const ESM4::Quest& quest, const std::vector<ESM4::TargetCondition>& conditions)>;
        using Notifier = std::function<void(QuestNotice notice, const ESM4::Quest& quest, std::string_view text)>;

        FalloutQuests();
        ~FalloutQuests();

        /// Forget every quest's state. The next start() starts a new game.
        void clear();

        /// A new game: every quest gets its initial state, those flagged
        /// start-game-enabled are running, and the quest scripts' first runs
        /// are spread over the default delay, as the game spreads them.
        /// \a quests in load order.
        void start(const std::vector<const ESM4::Quest*>& quests);
        bool isStarted() const { return mStarted; }

        void setResultScriptRunner(ResultScriptRunner runner) { mRunResultScript = std::move(runner); }
        void setConditionEvaluator(ConditionEvaluator evaluator) { mEvaluateConditions = std::move(evaluator); }
        void setNotifier(Notifier notifier) { mNotify = std::move(notifier); }

        // --- Queries: the interface the conditions evaluator and the rest of
        // the engine use. An id that is not a quest answers 0/false. ---

        /// GetStage: the highest stage set since the quest was last reset. 0
        /// for a quest that never ran.
        int getCurrentStage(const ESM::RefId& quest) const;
        /// GetStageDone
        bool isStageDone(const ESM::RefId& quest, int stage) const;
        /// GetQuestRunning
        bool isRunning(const ESM::RefId& quest) const;
        /// GetQuestCompleted. A failed quest is completed too.
        bool isCompleted(const ESM::RefId& quest) const;
        bool isFailed(const ESM::RefId& quest) const;
        /// GetObjectiveDisplayed: displayed, or completed after being displayed.
        bool isObjectiveDisplayed(const ESM::RefId& quest, int objective) const;
        /// GetObjectiveCompleted
        bool isObjectiveCompleted(const ESM::RefId& quest, int objective) const;
        QuestObjectiveState getObjectiveState(const ESM::RefId& quest, int objective) const;
        /// Seconds between two runs of the quest's script.
        float getScriptDelay(const ESM::RefId& quest) const;
        ESM::RefId getActiveQuest() const { return mActiveQuest; }

        // --- What scripts do to quests. ---

        /// SetStage. \return does the quest have that stage?
        bool setStage(const ESM::RefId& quest, int stage);
        void startQuest(const ESM::RefId& quest);
        void stopQuest(const ESM::RefId& quest);
        /// CompleteQuest. The quest keeps running until something stops it.
        void completeQuest(const ESM::RefId& quest);
        void failQuest(const ESM::RefId& quest);
        void setObjectiveDisplayed(const ESM::RefId& quest, int objective, bool displayed);
        void setObjectiveCompleted(const ESM::RefId& quest, int objective, bool completed);
        void completeAllObjectives(const ESM::RefId& quest);
        /// ResetQuest. \return was it a quest? The caller resets the quest
        /// script's variables.
        bool resetQuest(const ESM::RefId& quest);
        void setScriptDelay(const ESM::RefId& quest, float seconds);
        void forceActiveQuest(const ESM::RefId& quest);

        // --- Quest script scheduling. ---

        /// The running quests, in load order, whose script is due this frame
        /// after \a duration seconds. Advances their timers.
        void collectDueScripts(float duration, std::vector<const ESM4::Quest*>& due);
        /// The script of \a quest has just run: schedule the next run.
        void scriptRan(const ESM::RefId& quest);
        /// GetSecondsPassed in a quest script: the time since the script last
        /// ran, or 0 when that is not known yet (the caller then answers the
        /// frame time, as the game does).
        float getSecondsSinceScriptRan(const ESM::RefId& quest) const;

        /// The journal: every log entry with text that happened, oldest first.
        struct JournalEntry
        {
            ESM::RefId mQuest;
            int mStage;
            std::string mText;
        };
        const std::vector<JournalEntry>& getJournal() const { return mJournal; }

        /// A line per quest: for the console and the log.
        std::string describe(const ESM::RefId& quest) const;
        const ESM4::Quest* getRecord(const ESM::RefId& quest) const;
        /// Every quest that is running, in load order.
        std::vector<const ESM4::Quest*> getRunningQuests() const;

        struct Stats
        {
            std::size_t mQuests = 0;
            std::size_t mStartedRunning = 0;
            std::size_t mStagesSet = 0;
            std::size_t mResultScriptsRun = 0;
            std::size_t mEntriesSkippedForConditions = 0;
        };
        const Stats& getStats() const { return mStats; }

    private:
        struct State;

        State* find(const ESM::RefId& quest);
        const State* find(const ESM::RefId& quest) const;
        void setObjectiveState(State& state, std::size_t objective, QuestObjectiveState newState);
        void setCompleted(State& state);
        void setFailed(State& state);
        void showQuestName(State& state);
        void runLogEntry(State& state, std::size_t stageIndex, std::size_t entryIndex);
        void notify(QuestNotice notice, const State& state, std::string_view text);

        std::vector<State> mStates;
        std::unordered_map<ESM::RefId, std::size_t> mIndex;
        std::vector<JournalEntry> mJournal;
        ESM::RefId mActiveQuest;
        ResultScriptRunner mRunResultScript;
        ConditionEvaluator mEvaluateConditions;
        Notifier mNotify;
        /// SetStage from a result script that sets a stage... A quest that
        /// allows repeated stages can loop through its own result scripts.
        int mDepth = 0;
        /// Game seconds since start(), advanced by collectDueScripts: the log
        /// says when each stage was set, which is what a timing claim needs.
        double mClock = 0.0;
        bool mStarted = false;
        Stats mStats;
    };
}

#endif
