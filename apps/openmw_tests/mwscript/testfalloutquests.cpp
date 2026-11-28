#include <gtest/gtest.h>

#include <components/esm4/loadqust.hpp>

#include "apps/openmw/mwscript/falloutqueries.hpp"
#include "apps/openmw/mwscript/falloutquests.hpp"

#include <string>
#include <utility>
#include <vector>

namespace
{
    using namespace MWScript;

    ESM4::QuestLogEntry entry(std::uint8_t flags = 0, std::string log = {}, bool script = false)
    {
        ESM4::QuestLogEntry result;
        result.mFlags = flags;
        result.mHasLogText = !log.empty();
        result.mLogText = std::move(log);
        if (script)
        {
            result.mScript.scriptSource = "; something";
            result.mScript.compiledScript.assign(8, 0x1c);
        }
        return result;
    }

    ESM4::Quest makeQuest(std::uint32_t formId, std::uint8_t flags = 0, float delay = 0.f, bool scripted = true)
    {
        ESM4::Quest quest;
        quest.mId = ESM::FormId::fromUint32(formId);
        quest.mEditorId = "Quest" + std::to_string(formId);
        quest.mQuestName = "Quest Name";
        quest.mData = {};
        quest.mData.flags = flags;
        quest.mData.questDelay = delay;
        if (scripted)
            quest.mQuestScript = ESM::FormId::fromUint32(formId + 0x1000);
        return quest;
    }

    ESM::RefId idOf(const ESM4::Quest& quest)
    {
        return ESM::RefId::formIdRefId(quest.mId);
    }

    struct FalloutQuestsTest : public ::testing::Test
    {
        FalloutQuests mQuests;
        std::vector<ESM4::Quest> mRecords;
        std::vector<std::pair<std::size_t, std::size_t>> mScriptsRun;
        std::vector<std::pair<QuestNotice, std::string>> mNotices;

        void start()
        {
            std::vector<const ESM4::Quest*> pointers;
            for (const ESM4::Quest& quest : mRecords)
                pointers.push_back(&quest);
            mQuests.setResultScriptRunner([this](const ESM4::Quest&, std::size_t stage, std::size_t item,
                                              const ESM4::QuestLogEntry&) { mScriptsRun.emplace_back(stage, item); });
            mQuests.setNotifier([this](QuestNotice notice, const ESM4::Quest&, std::string_view text) {
                mNotices.emplace_back(notice, std::string(text));
            });
            mQuests.start(pointers);
        }

        // MQ-like: stage 10 runs a script and writes the journal, stage 20 has
        // two entries, stage 100 completes the quest; objectives 10 and 20.
        ESM4::Quest& addTypical(std::uint32_t formId = 0x100, std::uint8_t flags = 0)
        {
            ESM4::Quest quest = makeQuest(formId, flags);
            quest.mStages.push_back({ 10, { entry(0, "Met someone.", true) } });
            quest.mStages.push_back({ 20, { entry(0, {}, true), entry(0, {}, true) } });
            quest.mStages.push_back({ 100, { entry(ESM4::QuestLogEntry::Flag_CompleteQuest, "Done.", true) } });
            quest.mStages.push_back({ 200, { entry(ESM4::QuestLogEntry::Flag_FailQuest, "Failed.") } });
            ESM4::QuestObjective first;
            first.mIndex = 10;
            first.mDisplayText = "Talk to someone";
            ESM4::QuestObjective second;
            second.mIndex = 20;
            second.mDisplayText = "Go somewhere";
            quest.mObjectives = { first, second };
            mRecords.push_back(std::move(quest));
            return mRecords.back();
        }
    };

    TEST_F(FalloutQuestsTest, startGameEnabledQuestsRunFromTheStart)
    {
        addTypical(0x100, ESM4::Quest::Flag_StartGameEnabled);
        addTypical(0x200);
        start();

        EXPECT_TRUE(mQuests.isRunning(idOf(mRecords[0])));
        EXPECT_FALSE(mQuests.isRunning(idOf(mRecords[1])));
        EXPECT_EQ(mQuests.getStats().mStartedRunning, 1u);
    }

    TEST_F(FalloutQuestsTest, aQuestThatNeverRanIsAtStageZero)
    {
        addTypical();
        start();

        EXPECT_EQ(mQuests.getCurrentStage(idOf(mRecords[0])), 0);
        EXPECT_FALSE(mQuests.isStageDone(idOf(mRecords[0]), 10));
        EXPECT_FALSE(mQuests.isCompleted(idOf(mRecords[0])));
        // Not a quest at all: zero and false, like the game's null quest.
        EXPECT_EQ(mQuests.getCurrentStage(ESM::RefId::formIdRefId(ESM::FormId::fromUint32(0x999))), 0);
        EXPECT_FALSE(mQuests.isRunning(ESM::RefId::formIdRefId(ESM::FormId::fromUint32(0x999))));
    }

    TEST_F(FalloutQuestsTest, setStageStartsTheQuestRunsItsEntriesAndWritesTheJournal)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        EXPECT_TRUE(mQuests.setStage(quest, 10));

        EXPECT_TRUE(mQuests.isRunning(quest));
        EXPECT_EQ(mQuests.getCurrentStage(quest), 10);
        EXPECT_TRUE(mQuests.isStageDone(quest, 10));
        ASSERT_EQ(mScriptsRun.size(), 1u);
        EXPECT_EQ(mScriptsRun[0], std::make_pair(std::size_t(0), std::size_t(0)));
        ASSERT_EQ(mQuests.getJournal().size(), 1u);
        EXPECT_EQ(mQuests.getJournal()[0].mText, "Met someone.");
        EXPECT_EQ(mQuests.getJournal()[0].mStage, 10);
    }

    TEST_F(FalloutQuestsTest, everyEntryOfAStageRunsInOrder)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setStage(quest, 20);

        ASSERT_EQ(mScriptsRun.size(), 2u);
        EXPECT_EQ(mScriptsRun[0], std::make_pair(std::size_t(1), std::size_t(0)));
        EXPECT_EQ(mScriptsRun[1], std::make_pair(std::size_t(1), std::size_t(1)));
    }

    TEST_F(FalloutQuestsTest, theCurrentStageOnlyGoesUp)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setStage(quest, 20);
        mQuests.setStage(quest, 10);

        EXPECT_EQ(mQuests.getCurrentStage(quest), 20);
        EXPECT_TRUE(mQuests.isStageDone(quest, 10));
        EXPECT_TRUE(mQuests.isStageDone(quest, 20));
    }

    TEST_F(FalloutQuestsTest, aStageTheQuestDoesNotHaveChangesNothing)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        EXPECT_FALSE(mQuests.setStage(quest, 15));
        EXPECT_FALSE(mQuests.setStage(quest, 300));
        EXPECT_FALSE(mQuests.setStage(quest, -1));

        EXPECT_FALSE(mQuests.isRunning(quest));
        EXPECT_EQ(mQuests.getCurrentStage(quest), 0);
        EXPECT_TRUE(mScriptsRun.empty());
    }

    TEST_F(FalloutQuestsTest, aStageSetTwiceRunsItsScriptsOnce)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setStage(quest, 10);
        mQuests.setStage(quest, 10);

        EXPECT_EQ(mScriptsRun.size(), 1u);
        EXPECT_EQ(mQuests.getJournal().size(), 1u);
    }

    TEST_F(FalloutQuestsTest, aQuestThatAllowsRepeatedStagesRunsThemAgain)
    {
        const ESM::RefId quest = idOf(addTypical(0x100, ESM4::Quest::Flag_AllowRepeatStages));
        start();

        mQuests.setStage(quest, 10);
        mQuests.setStage(quest, 10);

        EXPECT_EQ(mScriptsRun.size(), 2u);
        EXPECT_EQ(mQuests.getJournal().size(), 2u);
    }

    TEST_F(FalloutQuestsTest, aCompletingEntryCompletesButDoesNotStopTheQuest)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setStage(quest, 100);

        EXPECT_TRUE(mQuests.isCompleted(quest));
        EXPECT_FALSE(mQuests.isFailed(quest));
        EXPECT_TRUE(mQuests.isRunning(quest));
        ASSERT_FALSE(mNotices.empty());
        EXPECT_EQ(mNotices.front().first, QuestNotice::QuestCompleted);
        // The quest is marked complete before its result script runs.
        EXPECT_EQ(mScriptsRun.size(), 1u);
    }

    TEST_F(FalloutQuestsTest, aFailingEntryFailsAndCompletesTheQuest)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setStage(quest, 200);

        EXPECT_TRUE(mQuests.isFailed(quest));
        EXPECT_TRUE(mQuests.isCompleted(quest));
        EXPECT_EQ(mNotices.front().first, QuestNotice::QuestFailed);
    }

    TEST_F(FalloutQuestsTest, aCompletedQuestCannotFailAnyMore)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setStage(quest, 100);
        mQuests.setStage(quest, 200);

        EXPECT_TRUE(mQuests.isCompleted(quest));
        EXPECT_FALSE(mQuests.isFailed(quest));
    }

    TEST_F(FalloutQuestsTest, aStageOfAStoppedCompletedQuestDoesNotRestartIt)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setStage(quest, 100);
        mQuests.stopQuest(quest);
        mQuests.setStage(quest, 20);

        EXPECT_FALSE(mQuests.isRunning(quest));
        EXPECT_TRUE(mQuests.isStageDone(quest, 20));
        EXPECT_EQ(mQuests.getCurrentStage(quest), 100);
    }

    TEST_F(FalloutQuestsTest, anEntryWithConditionsWaitsForTheEvaluator)
    {
        ESM4::Quest& record = addTypical();
        ESM4::TargetCondition condition{};
        condition.functionIndex = ESM4::FUN_GetIsID;
        record.mStages[0].mLogEntries[0].mConditions.push_back(condition);
        const ESM::RefId quest = idOf(record);
        start();

        mQuests.setStage(quest, 10);

        // The stage is set; the entry did not happen.
        EXPECT_TRUE(mQuests.isStageDone(quest, 10));
        EXPECT_TRUE(mScriptsRun.empty());
        EXPECT_TRUE(mQuests.getJournal().empty());
        EXPECT_EQ(mQuests.getStats().mEntriesSkippedForConditions, 1u);
    }

    TEST_F(FalloutQuestsTest, anEntryWhoseConditionsHoldHappens)
    {
        ESM4::Quest& record = addTypical();
        ESM4::TargetCondition condition{};
        record.mStages[1].mLogEntries[0].mConditions.push_back(condition);
        record.mStages[1].mLogEntries[1].mConditions.push_back(condition);
        record.mStages[1].mLogEntries[1].mConditions.push_back(condition);
        const ESM::RefId quest = idOf(record);
        start();
        // Only the entry with two conditions holds.
        mQuests.setConditionEvaluator([](const ESM4::Quest&, const std::vector<ESM4::TargetCondition>& conditions) {
            return conditions.size() == 2;
        });

        mQuests.setStage(quest, 20);

        ASSERT_EQ(mScriptsRun.size(), 1u);
        EXPECT_EQ(mScriptsRun[0].second, 1u);
    }

    TEST_F(FalloutQuestsTest, anEntryWithNoCompiledScriptRunsNothing)
    {
        ESM4::Quest& record = addTypical();
        record.mStages[0].mLogEntries[0].mScript.compiledScript.clear();
        const ESM::RefId quest = idOf(record);
        start();

        mQuests.setStage(quest, 10);

        EXPECT_TRUE(mScriptsRun.empty());
        EXPECT_EQ(mQuests.getJournal().size(), 1u);
    }

    TEST_F(FalloutQuestsTest, displayingAnObjectiveStartsTheQuestAndAnnouncesIt)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setObjectiveDisplayed(quest, 10, true);

        EXPECT_TRUE(mQuests.isRunning(quest));
        EXPECT_TRUE(mQuests.isObjectiveDisplayed(quest, 10));
        EXPECT_FALSE(mQuests.isObjectiveCompleted(quest, 10));
        EXPECT_EQ(mQuests.getActiveQuest(), quest);
        ASSERT_EQ(mNotices.size(), 2u);
        EXPECT_EQ(mNotices[0], std::make_pair(QuestNotice::ObjectiveDisplayed, std::string("Talk to someone")));
        EXPECT_EQ(mNotices[1].first, QuestNotice::QuestStarted);

        // The quest is announced once, not with every objective.
        mQuests.setObjectiveDisplayed(quest, 20, true);
        EXPECT_EQ(mNotices.size(), 3u);
        // Displaying it again says nothing.
        mQuests.setObjectiveDisplayed(quest, 20, true);
        EXPECT_EQ(mNotices.size(), 3u);
    }

    TEST_F(FalloutQuestsTest, completingADisplayedObjectiveKeepsItDisplayed)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setObjectiveDisplayed(quest, 10, true);
        mQuests.setObjectiveCompleted(quest, 10, true);

        EXPECT_EQ(mQuests.getObjectiveState(quest, 10), QuestObjectiveState::CompletedDisplayed);
        EXPECT_TRUE(mQuests.isObjectiveDisplayed(quest, 10));
        EXPECT_TRUE(mQuests.isObjectiveCompleted(quest, 10));
        EXPECT_EQ(mNotices.back(), std::make_pair(QuestNotice::ObjectiveCompleted, std::string("Talk to someone")));
    }

    TEST_F(FalloutQuestsTest, completingAHiddenObjectiveLeavesItHidden)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setObjectiveCompleted(quest, 20, true);

        EXPECT_EQ(mQuests.getObjectiveState(quest, 20), QuestObjectiveState::Completed);
        EXPECT_FALSE(mQuests.isObjectiveDisplayed(quest, 20));
        EXPECT_TRUE(mNotices.empty());
        // Completing an objective does not start the quest; displaying one does.
        EXPECT_FALSE(mQuests.isRunning(quest));
    }

    TEST_F(FalloutQuestsTest, clearingAnObjectiveFlagMakesItDormant)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setObjectiveDisplayed(quest, 10, true);
        mQuests.setObjectiveCompleted(quest, 10, true);
        mQuests.setObjectiveCompleted(quest, 10, false);
        EXPECT_EQ(mQuests.getObjectiveState(quest, 10), QuestObjectiveState::Dormant);

        mQuests.setObjectiveDisplayed(quest, 20, true);
        mQuests.setObjectiveDisplayed(quest, 20, false);
        EXPECT_EQ(mQuests.getObjectiveState(quest, 20), QuestObjectiveState::Dormant);
    }

    TEST_F(FalloutQuestsTest, theObjectivesOfACompletedQuestStayAsTheyAre)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setObjectiveDisplayed(quest, 10, true);
        mQuests.completeQuest(quest);
        mQuests.setObjectiveCompleted(quest, 10, true);
        mQuests.setObjectiveDisplayed(quest, 20, true);

        EXPECT_EQ(mQuests.getObjectiveState(quest, 10), QuestObjectiveState::Displayed);
        EXPECT_EQ(mQuests.getObjectiveState(quest, 20), QuestObjectiveState::Dormant);
    }

    TEST_F(FalloutQuestsTest, completeAllObjectivesKeepsWhatWasShown)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setObjectiveDisplayed(quest, 10, true);
        mQuests.completeAllObjectives(quest);

        EXPECT_EQ(mQuests.getObjectiveState(quest, 10), QuestObjectiveState::CompletedDisplayed);
        EXPECT_EQ(mQuests.getObjectiveState(quest, 20), QuestObjectiveState::Completed);
    }

    TEST_F(FalloutQuestsTest, anObjectiveTheQuestDoesNotHaveIsNeitherShownNorDone)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.setObjectiveDisplayed(quest, 99, true);

        EXPECT_FALSE(mQuests.isObjectiveDisplayed(quest, 99));
        EXPECT_FALSE(mQuests.isRunning(quest));
    }

    TEST_F(FalloutQuestsTest, startStopAndCompleteAreIndependent)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();

        mQuests.startQuest(quest);
        EXPECT_TRUE(mQuests.isRunning(quest));
        mQuests.completeQuest(quest);
        EXPECT_TRUE(mQuests.isRunning(quest));
        EXPECT_TRUE(mQuests.isCompleted(quest));
        mQuests.stopQuest(quest);
        EXPECT_FALSE(mQuests.isRunning(quest));
        EXPECT_TRUE(mQuests.isCompleted(quest));
        // StartQuest on a finished quest still sets it running.
        mQuests.startQuest(quest);
        EXPECT_TRUE(mQuests.isRunning(quest));
    }

    TEST_F(FalloutQuestsTest, resetQuestStartsItOver)
    {
        const ESM::RefId quest = idOf(addTypical(0x100, ESM4::Quest::Flag_StartGameEnabled));
        start();

        mQuests.setStage(quest, 10);
        mQuests.setObjectiveDisplayed(quest, 10, true);
        mQuests.setStage(quest, 100);
        mQuests.stopQuest(quest);
        EXPECT_TRUE(mQuests.resetQuest(quest));

        EXPECT_EQ(mQuests.getCurrentStage(quest), 0);
        EXPECT_FALSE(mQuests.isStageDone(quest, 10));
        EXPECT_FALSE(mQuests.isCompleted(quest));
        EXPECT_FALSE(mQuests.isObjectiveDisplayed(quest, 10));
        // Running again, because it starts the game running.
        EXPECT_TRUE(mQuests.isRunning(quest));
        EXPECT_TRUE(mQuests.getJournal().empty());

        // And its stages happen again.
        mScriptsRun.clear();
        mQuests.setStage(quest, 10);
        EXPECT_EQ(mScriptsRun.size(), 1u);
    }

    TEST_F(FalloutQuestsTest, questScriptsRunOnlyWhileRunningAtTheirDelay)
    {
        mRecords.push_back(makeQuest(0x100, ESM4::Quest::Flag_StartGameEnabled, 0.5f));
        mRecords.push_back(makeQuest(0x200, 0, 0.5f));
        start();
        const ESM::RefId running = idOf(mRecords[0]);
        const ESM::RefId stopped = idOf(mRecords[1]);

        std::vector<const ESM4::Quest*> due;
        int runs = 0;
        // Ten seconds at 60 frames a second.
        for (int frame = 0; frame < 600; ++frame)
        {
            mQuests.collectDueScripts(1.f / 60.f, due);
            for (const ESM4::Quest* quest : due)
            {
                EXPECT_NE(ESM::RefId::formIdRefId(quest->mId), stopped);
                ++runs;
                mQuests.scriptRan(ESM::RefId::formIdRefId(quest->mId));
            }
        }
        // A quest with a delay of its own runs on its first frame, then every
        // half second: 1 + 10 / 0.5.
        EXPECT_NEAR(runs, 21, 1);
        EXPECT_FLOAT_EQ(mQuests.getScriptDelay(running), 0.5f);
    }

    TEST_F(FalloutQuestsTest, questScriptsWithNoDelayOfTheirOwnAreSpreadOverTheDefault)
    {
        for (std::uint32_t i = 0; i < 4; ++i)
            mRecords.push_back(makeQuest(0x100 + i * 0x10, ESM4::Quest::Flag_StartGameEnabled));
        // Not scripted: takes no place in the spread.
        mRecords.push_back(makeQuest(0x900, ESM4::Quest::Flag_StartGameEnabled, 0.f, false));
        start();

        std::vector<float> firstRun(mRecords.size(), -1.f);
        std::vector<const ESM4::Quest*> due;
        const float step = 1.f / 100.f;
        for (int frame = 1; frame <= 600; ++frame)
        {
            mQuests.collectDueScripts(step, due);
            for (const ESM4::Quest* quest : due)
            {
                for (std::size_t i = 0; i < mRecords.size(); ++i)
                    if (mRecords[i].mId == quest->mId && firstRun[i] < 0.f)
                        firstRun[i] = frame * step;
                mQuests.scriptRan(ESM::RefId::formIdRefId(quest->mId));
            }
        }
        // 5 s, then 5/2, 5/4 and 5/2 + 5/4.
        EXPECT_NEAR(firstRun[0], 5.f, 0.02f);
        EXPECT_NEAR(firstRun[1], 2.5f, 0.02f);
        EXPECT_NEAR(firstRun[2], 1.25f, 0.02f);
        EXPECT_NEAR(firstRun[3], 3.75f, 0.02f);
        EXPECT_LT(firstRun[4], 0.f);
    }

    TEST_F(FalloutQuestsTest, theTimeSinceTheScriptRanIsWhatItWaited)
    {
        mRecords.push_back(makeQuest(0x100, ESM4::Quest::Flag_StartGameEnabled, 1.f));
        start();
        const ESM::RefId quest = idOf(mRecords[0]);
        std::vector<const ESM4::Quest*> due;

        mQuests.collectDueScripts(0.1f, due);
        ASSERT_EQ(due.size(), 1u); // its first run, on the first frame
        EXPECT_FLOAT_EQ(mQuests.getSecondsSinceScriptRan(quest), 0.f);
        mQuests.scriptRan(quest);

        float waited = 0.f;
        for (int frame = 0; frame < 20; ++frame)
        {
            mQuests.collectDueScripts(0.1f, due);
            if (!due.empty())
            {
                waited = mQuests.getSecondsSinceScriptRan(quest);
                break;
            }
        }
        EXPECT_NEAR(waited, 1.f, 0.01f);
    }

    TEST_F(FalloutQuestsTest, aStoppedQuestsTimerStandsStill)
    {
        mRecords.push_back(makeQuest(0x100, ESM4::Quest::Flag_StartGameEnabled, 1.f));
        start();
        const ESM::RefId quest = idOf(mRecords[0]);
        std::vector<const ESM4::Quest*> due;
        mQuests.collectDueScripts(0.1f, due);
        mQuests.scriptRan(quest);

        mQuests.stopQuest(quest);
        for (int frame = 0; frame < 100; ++frame)
        {
            mQuests.collectDueScripts(0.1f, due);
            EXPECT_TRUE(due.empty());
        }
        mQuests.startQuest(quest);
        mQuests.collectDueScripts(0.5f, due);
        EXPECT_TRUE(due.empty()); // half of its second still to wait
        mQuests.collectDueScripts(0.5f, due);
        EXPECT_EQ(due.size(), 1u);
    }

    TEST_F(FalloutQuestsTest, setQuestDelayChangesTheNextInterval)
    {
        mRecords.push_back(makeQuest(0x100, ESM4::Quest::Flag_StartGameEnabled, 1.f));
        start();
        const ESM::RefId quest = idOf(mRecords[0]);
        std::vector<const ESM4::Quest*> due;
        mQuests.collectDueScripts(0.f, due);
        ASSERT_EQ(due.size(), 1u);
        mQuests.setScriptDelay(quest, 0.25f); // from inside its own run
        mQuests.scriptRan(quest);

        mQuests.collectDueScripts(0.2f, due);
        EXPECT_TRUE(due.empty());
        mQuests.collectDueScripts(0.05f, due);
        EXPECT_EQ(due.size(), 1u);
        // 0 asks for the default.
        mQuests.setScriptDelay(quest, 0.f);
        EXPECT_FLOAT_EQ(mQuests.getScriptDelay(quest), FalloutQuests::sDefaultScriptDelay);
    }

    TEST_F(FalloutQuestsTest, aResultScriptLoopIsCut)
    {
        ESM4::Quest& record = addTypical(0x100, ESM4::Quest::Flag_AllowRepeatStages);
        const ESM::RefId quest = idOf(record);
        start();
        int depth = 0;
        mQuests.setResultScriptRunner([&](const ESM4::Quest&, std::size_t, std::size_t, const ESM4::QuestLogEntry&) {
            ++depth;
            mQuests.setStage(quest, 10);
        });

        mQuests.setStage(quest, 10);

        EXPECT_GT(depth, 1);
        EXPECT_LE(depth, 64);
    }

    TEST_F(FalloutQuestsTest, clearForgetsEverything)
    {
        const ESM::RefId quest = idOf(addTypical());
        start();
        mQuests.setStage(quest, 10);

        mQuests.clear();

        EXPECT_FALSE(mQuests.isStarted());
        EXPECT_EQ(mQuests.getCurrentStage(quest), 0);
        EXPECT_TRUE(mQuests.getJournal().empty());
    }

    TEST(FalloutQueriesTest, theCalendarGlobalsAreTheEnginesClock)
    {
        using namespace MWScript::FalloutQueries;
        EXPECT_EQ(engineCalendarGlobal("GameHour"), std::optional<std::string_view>("gamehour"));
        EXPECT_EQ(engineCalendarGlobal("gamedayspassed"), std::optional<std::string_view>("dayspassed"));
        EXPECT_EQ(engineCalendarGlobal("GameDay"), std::optional<std::string_view>("day"));
        EXPECT_EQ(engineCalendarGlobal("GameMonth"), std::optional<std::string_view>("month"));
        EXPECT_EQ(engineCalendarGlobal("GameYear"), std::optional<std::string_view>("year"));
        EXPECT_EQ(engineCalendarGlobal("TimeScale"), std::optional<std::string_view>("timescale"));
        EXPECT_FALSE(engineCalendarGlobal("VStoryState").has_value());
        EXPECT_FALSE(engineCalendarGlobal("").has_value());
    }

    TEST(FalloutQueriesTest, daysPassedCountsThePartOfTodayGone)
    {
        using namespace MWScript::FalloutQueries;
        EXPECT_FLOAT_EQ(gameDaysPassed(5, 12.f), 5.5f);
        EXPECT_FLOAT_EQ(gameDaysPassed(0, 0.f), 0.f);
        EXPECT_FLOAT_EQ(gameDaysPassed(1, 18.f), 1.75f);
    }

    TEST(FalloutQueriesTest, theDayOfTheWeekIsTheWholeDaysModuloSeven)
    {
        using namespace MWScript::FalloutQueries;
        EXPECT_EQ(dayOfWeek(0.f), 0);
        EXPECT_EQ(dayOfWeek(5.5f), 5);
        EXPECT_EQ(dayOfWeek(6.99f), 6);
        EXPECT_EQ(dayOfWeek(7.f), 0);
        EXPECT_EQ(dayOfWeek(15.2f), 1);
        EXPECT_EQ(dayOfWeek(-3.f), 0);
    }
}
