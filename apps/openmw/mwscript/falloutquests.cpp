#include "falloutquests.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadqust.hpp>

namespace MWScript
{
    namespace
    {
        // Nested SetStage calls: a result script setting a stage whose result
        // script sets a stage... Finite for every quest that does not allow
        // repeated stages (a stage is set once), but one that does can loop.
        // The game has no guard; this one stops the loop and says so.
        constexpr int sMaxDepth = 32;

        std::string_view noticeName(QuestNotice notice)
        {
            switch (notice)
            {
                case QuestNotice::QuestStarted:
                    return "quest started";
                case QuestNotice::QuestCompleted:
                    return "quest completed";
                case QuestNotice::QuestFailed:
                    return "quest failed";
                case QuestNotice::ObjectiveDisplayed:
                    return "new objective";
                case QuestNotice::ObjectiveCompleted:
                    return "objective completed";
                case QuestNotice::LogEntryAdded:
                    return "journal";
            }
            return "notice";
        }

        std::string_view objectiveStateName(QuestObjectiveState state)
        {
            switch (state)
            {
                case QuestObjectiveState::Dormant:
                    return "dormant";
                case QuestObjectiveState::Displayed:
                    return "displayed";
                case QuestObjectiveState::Completed:
                    return "completed";
                case QuestObjectiveState::CompletedDisplayed:
                    return "completed-displayed";
            }
            return "?";
        }

        bool isDisplayed(QuestObjectiveState state)
        {
            return state == QuestObjectiveState::Displayed || state == QuestObjectiveState::CompletedDisplayed;
        }

        bool isCompleted(QuestObjectiveState state)
        {
            return state == QuestObjectiveState::Completed || state == QuestObjectiveState::CompletedDisplayed;
        }

        /// The first run of every quest script that has no delay of its own
        /// is put at a different point of the default delay, so that 200-odd
        /// quest scripts do not all run on the same frame every five seconds.
        /// The game spreads them by the bits of a counter: the n-th script
        /// starts after the sum of delay/2^(k+1) over the bits k set in the
        /// low byte of n -- a bit-reversed order that halves the gaps as more
        /// scripts arrive -- and the first after the whole delay.
        float staggeredFirstDelay(std::size_t counter, float delay)
        {
            const unsigned bits = static_cast<unsigned>(counter & 0xff);
            if (bits == 0)
                return delay;
            float result = 0.f;
            float part = delay;
            for (unsigned bit = 0; bit < 8; ++bit)
            {
                part /= 2.f;
                if (bits & (1u << bit))
                    result += part;
            }
            return result;
        }
    }

    struct FalloutQuests::State
    {
        const ESM4::Quest* mRecord = nullptr;
        ESM::RefId mId;
        bool mRunning = false;
        bool mCompleted = false;
        bool mFailed = false;
        bool mStartsEnabled = false;
        /// Has the quest's name been announced since it last started?
        bool mDisplayedInHud = false;
        int mCurrentStage = 0;
        /// Parallel to the record's mStages, and to each stage's log entries:
        /// done, and "happened" (the game keeps a log date on an entry that
        /// did, which is also what stops it happening twice).
        std::vector<bool> mStageDone;
        std::vector<std::vector<bool>> mEntryDone;
        std::vector<QuestObjectiveState> mObjectives;
        float mDelay = 0.f;
        float mDelayRemaining = 0.f;
        float mSecondsSinceRun = 0.f;

        bool allowsRepeatedStages() const { return (mRecord->mData.flags & ESM4::Quest::Flag_AllowRepeatStages) != 0; }
        bool hasScript() const { return !mRecord->mQuestScript.isZeroOrUnset(); }

        int findStage(int stage) const
        {
            for (std::size_t i = 0; i < mRecord->mStages.size(); ++i)
                if (mRecord->mStages[i].mIndex == stage)
                    return static_cast<int>(i);
            return -1;
        }

        int findObjective(int objective) const
        {
            for (std::size_t i = 0; i < mRecord->mObjectives.size(); ++i)
                if (mRecord->mObjectives[i].mIndex == objective)
                    return static_cast<int>(i);
            return -1;
        }

        void resetProgress()
        {
            mStageDone.assign(mRecord->mStages.size(), false);
            mEntryDone.clear();
            for (const ESM4::QuestStage& stage : mRecord->mStages)
                mEntryDone.emplace_back(stage.mLogEntries.size(), false);
            mCurrentStage = 0;
        }
    };

    FalloutQuests::FalloutQuests() = default;
    FalloutQuests::~FalloutQuests() = default;

    void FalloutQuests::clear()
    {
        mStates.clear();
        mIndex.clear();
        mJournal.clear();
        mActiveQuest = ESM::RefId();
        mDepth = 0;
        mClock = 0.0;
        mStarted = false;
        mStats = Stats();
    }

    void FalloutQuests::start(const std::vector<const ESM4::Quest*>& quests)
    {
        clear();
        mStarted = true;
        mStates.reserve(quests.size());

        std::size_t scripted = 0;
        for (const ESM4::Quest* record : quests)
        {
            if (record == nullptr)
                continue;
            const ESM::RefId id = ESM::RefId::formIdRefId(record->mId);
            if (mIndex.contains(id))
                continue;

            State& state = mStates.emplace_back();
            state.mRecord = record;
            state.mId = id;
            // DATA's first flag is the quest's running flag itself: a quest
            // flagged start-game-enabled is simply running when the game
            // begins.
            state.mRunning = (record->mData.flags & ESM4::Quest::Flag_StartGameEnabled) != 0;
            state.mStartsEnabled = state.mRunning;
            state.mDelay = record->mData.questDelay;
            state.resetProgress();
            state.mObjectives.assign(record->mObjectives.size(), QuestObjectiveState::Dormant);

            if (state.hasScript())
            {
                // A quest with a delay of its own runs its script on the first
                // frame; one without waits its turn in the spread.
                state.mDelayRemaining = state.mDelay > 0.f ? 0.f : staggeredFirstDelay(scripted, sDefaultScriptDelay);
                ++scripted;
            }

            mIndex.emplace(id, mStates.size() - 1);
            mStats.mStartedRunning += state.mRunning;
        }
        mStats.mQuests = mStates.size();

        Log(Debug::Info) << "Fallout quests: " << mStats.mQuests << " quests, " << mStats.mStartedRunning
                         << " running at the start, " << scripted << " with a script";
    }

    FalloutQuests::State* FalloutQuests::find(const ESM::RefId& quest)
    {
        const auto found = mIndex.find(quest);
        return found == mIndex.end() ? nullptr : &mStates[found->second];
    }

    const FalloutQuests::State* FalloutQuests::find(const ESM::RefId& quest) const
    {
        const auto found = mIndex.find(quest);
        return found == mIndex.end() ? nullptr : &mStates[found->second];
    }

    const ESM4::Quest* FalloutQuests::getRecord(const ESM::RefId& quest) const
    {
        const State* state = find(quest);
        return state == nullptr ? nullptr : state->mRecord;
    }

    int FalloutQuests::getCurrentStage(const ESM::RefId& quest) const
    {
        const State* state = find(quest);
        return state == nullptr ? 0 : state->mCurrentStage;
    }

    bool FalloutQuests::isStageDone(const ESM::RefId& quest, int stage) const
    {
        const State* state = find(quest);
        if (state == nullptr)
            return false;
        const int index = state->findStage(stage);
        return index >= 0 && state->mStageDone[index];
    }

    bool FalloutQuests::isRunning(const ESM::RefId& quest) const
    {
        const State* state = find(quest);
        return state != nullptr && state->mRunning;
    }

    bool FalloutQuests::isCompleted(const ESM::RefId& quest) const
    {
        const State* state = find(quest);
        return state != nullptr && state->mCompleted;
    }

    bool FalloutQuests::isFailed(const ESM::RefId& quest) const
    {
        const State* state = find(quest);
        return state != nullptr && state->mFailed;
    }

    QuestObjectiveState FalloutQuests::getObjectiveState(const ESM::RefId& quest, int objective) const
    {
        const State* state = find(quest);
        if (state == nullptr)
            return QuestObjectiveState::Dormant;
        const int index = state->findObjective(objective);
        return index < 0 ? QuestObjectiveState::Dormant : state->mObjectives[index];
    }

    bool FalloutQuests::isObjectiveDisplayed(const ESM::RefId& quest, int objective) const
    {
        return isDisplayed(getObjectiveState(quest, objective));
    }

    bool FalloutQuests::isObjectiveCompleted(const ESM::RefId& quest, int objective) const
    {
        return MWScript::isCompleted(getObjectiveState(quest, objective));
    }

    float FalloutQuests::getScriptDelay(const ESM::RefId& quest) const
    {
        const State* state = find(quest);
        if (state == nullptr)
            return sDefaultScriptDelay;
        return state->mDelay > 0.f ? state->mDelay : sDefaultScriptDelay;
    }

    bool FalloutQuests::setStage(const ESM::RefId& quest, int stage)
    {
        State* state = find(quest);
        if (state == nullptr)
        {
            Log(Debug::Warning) << "Fallout quest: SetStage on " << quest << ", which is not a quest";
            return false;
        }
        const std::string& name = state->mRecord->mEditorId;

        // The game keeps stage numbers in a byte and would wrap 256 onto 0;
        // no script in the game passes one out of range, and wrapping would
        // set a stage nobody asked for.
        if (stage < 0 || stage > 255)
        {
            Log(Debug::Warning) << "Fallout quest " << name << ": stage " << stage << " is out of range";
            return false;
        }

        const int stageIndex = state->findStage(stage);
        if (stageIndex < 0)
        {
            Log(Debug::Warning) << "Fallout quest " << name << " has no stage " << stage;
            return false;
        }

        if (mDepth >= sMaxDepth)
        {
            Log(Debug::Error) << "Fallout quest " << name << ": stage " << stage << " set " << sMaxDepth
                              << " calls deep; a result script loop, not running it";
            return true;
        }

        // Setting a stage starts the quest, unless it is over and does not
        // allow its stages to be repeated; the current stage only ever goes up.
        if (!state->mCompleted || state->allowsRepeatedStages())
        {
            if (!state->mRunning)
                Log(Debug::Info) << "Fallout quest " << name << ": running (stage " << stage << ")";
            state->mRunning = true;
        }
        state->mCurrentStage = std::max(state->mCurrentStage, stage);
        ++mStats.mStagesSet;

        const bool alreadyDone = state->mStageDone[stageIndex];
        Log(Debug::Info) << "Fallout quest " << name << ": stage " << stage << " set" << (alreadyDone ? " again" : "")
                         << ", current stage " << state->mCurrentStage << " (t " << std::fixed << std::setprecision(3)
                         << mClock << " s)";

        if (alreadyDone && !state->allowsRepeatedStages())
            return true;

        state->mStageDone[stageIndex] = true;
        ++mDepth;
        const std::size_t entries = state->mRecord->mStages[stageIndex].mLogEntries.size();
        // Every log entry whose conditions hold happens, in file order -- not
        // only the first. The index is re-found each time round: a result
        // script may run anything, but it cannot add or remove a quest.
        for (std::size_t entry = 0; entry < entries; ++entry)
            runLogEntry(*find(quest), static_cast<std::size_t>(stageIndex), entry);
        --mDepth;
        return true;
    }

    void FalloutQuests::runLogEntry(State& state, std::size_t stageIndex, std::size_t entryIndex)
    {
        const ESM4::QuestStage& stage = state.mRecord->mStages[stageIndex];
        const ESM4::QuestLogEntry& entry = stage.mLogEntries[entryIndex];
        const std::string& name = state.mRecord->mEditorId;

        if (state.mEntryDone[stageIndex][entryIndex] && !state.allowsRepeatedStages())
        {
            Log(Debug::Verbose) << "Fallout quest " << name << ": stage " << stage.mIndex << " log entry " << entryIndex
                                << " already happened";
            return;
        }

        if (!entry.mConditions.empty())
        {
            if (!mEvaluateConditions)
            {
                ++mStats.mEntriesSkippedForConditions;
                Log(Debug::Info) << "Fallout quest " << name << ": stage " << stage.mIndex << " log entry "
                                 << entryIndex << " not run: its " << entry.mConditions.size()
                                 << " conditions need the conditions evaluator";
                return;
            }
            if (!mEvaluateConditions(*state.mRecord, entry.mConditions))
            {
                Log(Debug::Verbose) << "Fallout quest " << name << ": stage " << stage.mIndex << " log entry "
                                    << entryIndex << " not run: its conditions do not hold";
                return;
            }
            Log(Debug::Verbose) << "Fallout quest " << name << ": stage " << stage.mIndex << " log entry " << entryIndex
                                << ": its conditions hold";
        }

        state.mEntryDone[stageIndex][entryIndex] = true;

        if (entry.mFlags & ESM4::QuestLogEntry::Flag_CompleteQuest)
            setCompleted(state);
        if (entry.mFlags & ESM4::QuestLogEntry::Flag_FailQuest)
            setFailed(state);

        if (entry.mHasLogText)
        {
            mJournal.push_back(JournalEntry{ state.mId, stage.mIndex, entry.mLogText });
            notify(QuestNotice::LogEntryAdded, state, entry.mLogText);
        }

        // The game runs the compiled script, so an entry whose source the
        // GECK compiled to nothing -- 41 in FalloutNV.esm, every one of them
        // only comments -- runs nothing.
        if (entry.mScript.compiledScript.empty() || !mRunResultScript)
            return;
        ++mStats.mResultScriptsRun;
        Log(Debug::Verbose) << "Fallout quest " << name << ": stage " << stage.mIndex << " result script "
                            << entryIndex;
        // The script may set stages of this quest; state is not used after.
        mRunResultScript(*state.mRecord, stageIndex, entryIndex, entry);
    }

    void FalloutQuests::notify(QuestNotice notice, const State& state, std::string_view text)
    {
        const std::string& title
            = state.mRecord->mQuestName.empty() ? state.mRecord->mEditorId : state.mRecord->mQuestName;
        Log(Debug::Info) << "Fallout quest " << state.mRecord->mEditorId << ": " << noticeName(notice) << ": "
                         << (text.empty() ? std::string_view(title) : text);
        if (mNotify)
            mNotify(notice, *state.mRecord, text.empty() ? std::string_view(title) : text);
    }

    void FalloutQuests::showQuestName(State& state)
    {
        // The game's HUD names the quest, and the quest the player follows
        // moves with it: a finished quest stops being followed, a new one is
        // followed if nothing else is.
        if (state.mFailed)
        {
            notify(QuestNotice::QuestFailed, state, {});
            if (mActiveQuest == state.mId)
                mActiveQuest = ESM::RefId();
        }
        else if (state.mCompleted)
        {
            notify(QuestNotice::QuestCompleted, state, {});
            if (mActiveQuest == state.mId)
                mActiveQuest = ESM::RefId();
        }
        else
        {
            notify(QuestNotice::QuestStarted, state, {});
            if (mActiveQuest.empty())
                mActiveQuest = state.mId;
        }
    }

    void FalloutQuests::setCompleted(State& state)
    {
        if (state.mCompleted)
            return;
        state.mCompleted = true;
        showQuestName(state);
    }

    void FalloutQuests::setFailed(State& state)
    {
        // A quest that is over cannot fail any more.
        if (state.mCompleted || state.mFailed)
            return;
        state.mFailed = true;
        state.mCompleted = true;
        showQuestName(state);
    }

    void FalloutQuests::setObjectiveState(State& state, std::size_t objective, QuestObjectiveState newState)
    {
        const QuestObjectiveState oldState = state.mObjectives[objective];
        const std::string& text = state.mRecord->mObjectives[objective].mDisplayText;

        if (newState == QuestObjectiveState::Displayed)
        {
            // Showing an objective of a quest that is not over starts it.
            if (!state.mCompleted)
            {
                if (!state.mRunning)
                    Log(Debug::Info) << "Fallout quest " << state.mRecord->mEditorId
                                     << ": running (objective displayed)";
                state.mRunning = true;
                if (mActiveQuest.empty())
                    mActiveQuest = state.mId;
            }
            notify(QuestNotice::ObjectiveDisplayed, state, text);
            if (!state.mDisplayedInHud)
            {
                showQuestName(state);
                state.mDisplayedInHud = true;
            }
        }

        if (newState == QuestObjectiveState::CompletedDisplayed && oldState == QuestObjectiveState::Displayed
            && !state.mCompleted)
            notify(QuestNotice::ObjectiveCompleted, state, text);

        Log(Debug::Verbose) << "Fallout quest " << state.mRecord->mEditorId << ": objective "
                            << state.mRecord->mObjectives[objective].mIndex << " " << objectiveStateName(oldState)
                            << " -> " << objectiveStateName(newState);
        state.mObjectives[objective] = newState;
    }

    void FalloutQuests::setObjectiveDisplayed(const ESM::RefId& quest, int objective, bool displayed)
    {
        State* state = find(quest);
        if (state == nullptr)
        {
            Log(Debug::Warning) << "Fallout quest: SetObjectiveDisplayed on " << quest << ", which is not a quest";
            return;
        }
        const int index = state->findObjective(objective);
        if (index < 0)
        {
            Log(Debug::Warning) << "Fallout quest " << state->mRecord->mEditorId << " has no objective " << objective;
            return;
        }
        // The objectives of a quest that is over stay as they are.
        if (state->mCompleted)
            return;
        if (!displayed)
            setObjectiveState(*state, index, QuestObjectiveState::Dormant);
        else if (!isDisplayed(state->mObjectives[index]))
            setObjectiveState(*state, index, QuestObjectiveState::Displayed);
    }

    void FalloutQuests::setObjectiveCompleted(const ESM::RefId& quest, int objective, bool completed)
    {
        State* state = find(quest);
        if (state == nullptr)
        {
            Log(Debug::Warning) << "Fallout quest: SetObjectiveCompleted on " << quest << ", which is not a quest";
            return;
        }
        const int index = state->findObjective(objective);
        if (index < 0)
        {
            Log(Debug::Warning) << "Fallout quest " << state->mRecord->mEditorId << " has no objective " << objective;
            return;
        }
        if (state->mCompleted)
            return;
        if (!completed)
            setObjectiveState(*state, index, QuestObjectiveState::Dormant);
        else if (!MWScript::isCompleted(state->mObjectives[index]))
            setObjectiveState(*state, index,
                isDisplayed(state->mObjectives[index]) ? QuestObjectiveState::CompletedDisplayed
                                                       : QuestObjectiveState::Completed);
    }

    void FalloutQuests::completeAllObjectives(const ESM::RefId& quest)
    {
        State* state = find(quest);
        if (state == nullptr)
            return;
        for (std::size_t i = 0; i < state->mObjectives.size(); ++i)
            setObjectiveState(*state, i,
                isDisplayed(state->mObjectives[i]) ? QuestObjectiveState::CompletedDisplayed
                                                   : QuestObjectiveState::Completed);
    }

    void FalloutQuests::startQuest(const ESM::RefId& quest)
    {
        if (State* state = find(quest))
        {
            if (!state->mRunning)
                Log(Debug::Info) << "Fallout quest " << state->mRecord->mEditorId << ": running (StartQuest)";
            state->mRunning = true;
        }
    }

    void FalloutQuests::stopQuest(const ESM::RefId& quest)
    {
        if (State* state = find(quest))
        {
            if (state->mRunning)
                Log(Debug::Info) << "Fallout quest " << state->mRecord->mEditorId << ": stopped";
            state->mRunning = false;
        }
    }

    void FalloutQuests::completeQuest(const ESM::RefId& quest)
    {
        if (State* state = find(quest))
            setCompleted(*state);
    }

    void FalloutQuests::failQuest(const ESM::RefId& quest)
    {
        if (State* state = find(quest))
            setFailed(*state);
    }

    bool FalloutQuests::resetQuest(const ESM::RefId& quest)
    {
        State* state = find(quest);
        if (state == nullptr)
            return false;
        state->resetProgress();
        for (std::size_t i = 0; i < state->mObjectives.size(); ++i)
            setObjectiveState(*state, i, QuestObjectiveState::Dormant);
        state->mRunning = state->mStartsEnabled;
        state->mCompleted = false;
        state->mFailed = false;
        state->mDisplayedInHud = false;
        // The game drops the entries' log dates, which is what its journal
        // lists; so the quest's lines leave the journal.
        std::erase_if(mJournal, [&](const JournalEntry& line) { return line.mQuest == state->mId; });
        Log(Debug::Info) << "Fallout quest " << state->mRecord->mEditorId << ": reset";
        return true;
    }

    void FalloutQuests::setScriptDelay(const ESM::RefId& quest, float seconds)
    {
        if (State* state = find(quest))
            state->mDelay = seconds;
    }

    void FalloutQuests::forceActiveQuest(const ESM::RefId& quest)
    {
        if (find(quest) != nullptr)
            mActiveQuest = quest;
    }

    void FalloutQuests::collectDueScripts(float duration, std::vector<const ESM4::Quest*>& due)
    {
        due.clear();
        mClock += duration;
        for (State& state : mStates)
        {
            // A stopped quest's timer stands still: the game counts it down
            // only when it would run the script.
            if (!state.mRunning || !state.hasScript())
                continue;
            if (state.mDelayRemaining > 0.f)
            {
                state.mDelayRemaining -= duration;
                state.mSecondsSinceRun += duration;
                if (state.mDelayRemaining > 0.f)
                    continue;
            }
            due.push_back(state.mRecord);
        }
    }

    void FalloutQuests::scriptRan(const ESM::RefId& quest)
    {
        State* state = find(quest);
        if (state == nullptr)
            return;
        // Added, not set: what the timer overshot by this frame is not lost,
        // so a quest with a 0.5 s delay runs twice a second on average
        // whatever the frame rate.
        state->mDelayRemaining += state->mDelay > 0.f ? state->mDelay : sDefaultScriptDelay;
        state->mSecondsSinceRun = 0.f;
    }

    float FalloutQuests::getSecondsSinceScriptRan(const ESM::RefId& quest) const
    {
        const State* state = find(quest);
        return state == nullptr ? 0.f : state->mSecondsSinceRun;
    }

    std::vector<const ESM4::Quest*> FalloutQuests::getRunningQuests() const
    {
        std::vector<const ESM4::Quest*> running;
        for (const State& state : mStates)
            if (state.mRunning)
                running.push_back(state.mRecord);
        return running;
    }

    std::string FalloutQuests::describe(const ESM::RefId& quest) const
    {
        const State* state = find(quest);
        if (state == nullptr)
            return quest.toDebugString() + " is not a quest";

        std::ostringstream out;
        out << state->mRecord->mEditorId;
        if (!state->mRecord->mQuestName.empty())
            out << " '" << state->mRecord->mQuestName << "'";
        out << ": " << (state->mRunning ? "running" : "not running") << ", stage " << state->mCurrentStage;
        if (state->mFailed)
            out << ", failed";
        else if (state->mCompleted)
            out << ", completed";
        out << ", stages done [";
        bool first = true;
        for (std::size_t i = 0; i < state->mStageDone.size(); ++i)
        {
            if (!state->mStageDone[i])
                continue;
            out << (first ? "" : " ") << state->mRecord->mStages[i].mIndex;
            first = false;
        }
        out << "], objectives [";
        first = true;
        for (std::size_t i = 0; i < state->mObjectives.size(); ++i)
        {
            if (state->mObjectives[i] == QuestObjectiveState::Dormant)
                continue;
            out << (first ? "" : " ") << state->mRecord->mObjectives[i].mIndex << ":"
                << objectiveStateName(state->mObjectives[i]);
            first = false;
        }
        out << "]";
        if (state->hasScript())
            out << ", script every " << std::fixed << std::setprecision(2)
                << (state->mDelay > 0.f ? state->mDelay : sDefaultScriptDelay) << " s, next in "
                << std::max(0.f, state->mDelayRemaining) << " s";
        return out.str();
    }
}
