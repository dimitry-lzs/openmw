#include <components/esm4/loadqust.hpp>
#include <components/esm4/reader.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ESM4
{
    namespace
    {
        // The shapes below are the ones FalloutNV.esm uses (workspace
        // tools/fnv-quests-census.py --orders): EDID SCRI FULL DATA, quest
        // conditions, then every stage (INDX, then per log entry QSDT, its
        // conditions, CNAM, the result script, NAM0), then every objective
        // (QOBJ NNAM, then per target QSTA and its conditions).
        struct Sub
        {
            std::string mType;
            std::string mData;
        };

        template <class T>
        std::string bytes(T value)
        {
            return std::string(reinterpret_cast<const char*>(&value), sizeof(T));
        }

        std::string zstring(const std::string& value)
        {
            return value + std::string(1, '\0');
        }

        std::string condition(std::uint32_t function, float comparison = 1.f)
        {
            TargetCondition cond{};
            cond.condition = CTF_EqualTo;
            cond.comparison = comparison;
            cond.functionIndex = function;
            cond.param1 = 0x0010f1a3;
            return bytes(cond);
        }

        std::string scriptHeader(std::uint32_t refs, std::uint32_t compiled)
        {
            ScriptHeader header{};
            header.refCount = refs;
            header.compiledSize = compiled;
            return bytes(header);
        }

        std::string target(std::uint32_t reference, std::uint8_t flags)
        {
            std::string out = bytes(reference);
            out.push_back(static_cast<char>(flags));
            out.append(3, '\0');
            return out;
        }

        std::string makeEsm(const std::vector<Sub>& subs)
        {
            std::string out;
            auto append = [&out](const std::string& data) { out += data; };
            auto recordHeader = [&](const char* type, std::uint32_t size) {
                append(std::string(type, 4));
                append(bytes(size));
                append(bytes(std::uint32_t(0))); // flags
                append(bytes(std::uint32_t(0x0010f1a2))); // FormId
                append(bytes(std::uint32_t(0))); // revision
                append(bytes(std::uint16_t(15))); // version
                append(bytes(std::uint16_t(0)));
            };
            auto subRecord = [&](const std::string& type, const std::string& data) {
                append(type);
                append(bytes(static_cast<std::uint16_t>(data.size())));
                append(data);
            };

            struct
            {
                float mVersion = 1.34f;
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            recordHeader("TES4", 6 + sizeof(hedr));
            subRecord("HEDR", bytes(hedr));

            std::uint32_t size = 0;
            for (const Sub& sub : subs)
                size += 6 + static_cast<std::uint32_t>(sub.mData.size());
            recordHeader("QUST", size);
            for (const Sub& sub : subs)
                subRecord(sub.mType, sub.mData);
            return out;
        }

        Quest loadQuest(const std::vector<Sub>& subs)
        {
            Reader reader(std::make_unique<std::istringstream>(makeEsm(subs)), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            EXPECT_EQ(reader.hdr().record.typeId, REC_QUST);
            reader.getRecordData();
            Quest quest;
            quest.load(reader);
            return quest;
        }

        std::string questData(std::uint8_t flags, float delay)
        {
            QuestData data{};
            data.flags = flags;
            data.priority = 55;
            data.questDelay = delay;
            return bytes(data);
        }

        // GoodspringsQuest-like: two stages, the second completing the quest,
        // and one objective with two targets, the second conditioned.
        std::vector<Sub> makeTypical()
        {
            return {
                { "EDID", zstring("TestQuest") },
                { "SCRI", bytes(std::uint32_t(0x00104abc)) },
                { "FULL", zstring("Test Quest") },
                { "DATA", questData(Quest::Flag_StartGameEnabled, 0.5f) },
                { "CTDA", condition(FUN_GetIsID) },
                { "INDX", bytes(std::int16_t(10)) },
                { "QSDT", std::string(1, '\0') },
                { "CNAM", zstring("I met someone.") },
                { "SCHR", scriptHeader(1, 12) },
                { "SCDA", std::string(12, '\x1c') },
                { "SCTX", "SetObjectiveDisplayed TestQuest 10 1" },
                { "SCRO", bytes(std::uint32_t(0x0010f1a2)) },
                { "INDX", bytes(std::int16_t(100)) },
                { "QSDT", std::string(1, '\x01') },
                { "CTDA", condition(FUN_GetStageDone) },
                { "CNAM", zstring("It is done.") },
                { "SCHR", scriptHeader(0, 0) },
                { "NAM0", bytes(std::uint32_t(0x00104def)) },
                { "QOBJ", bytes(std::int32_t(10)) },
                { "NNAM", zstring("Talk to someone") },
                { "QSTA", target(0x00104111, 0) },
                { "QSTA", target(0x00104222, QuestTarget::Flag_CompassMarkerIgnoresLocks) },
                { "CTDA", condition(FUN_GetDead, 0.f) },
                { "CTDA", condition(FUN_GetDisabled, 0.f) },
            };
        }

        TEST(Esm4QuestTest, shouldReadTheQuestFields)
        {
            const Quest quest = loadQuest(makeTypical());

            EXPECT_EQ(quest.mEditorId, "TestQuest");
            EXPECT_EQ(quest.mQuestName, "Test Quest");
            EXPECT_EQ(quest.mQuestScript, ESM::FormId::fromUint32(0x00104abc));
            EXPECT_EQ(quest.mData.flags, Quest::Flag_StartGameEnabled);
            EXPECT_FLOAT_EQ(quest.mData.questDelay, 0.5f);
            ASSERT_EQ(quest.mTargetConditions.size(), 1u);
            EXPECT_EQ(quest.mTargetConditions[0].functionIndex, static_cast<std::uint32_t>(FUN_GetIsID));
        }

        TEST(Esm4QuestTest, shouldReadEveryStageWithItsLogEntries)
        {
            const Quest quest = loadQuest(makeTypical());

            ASSERT_EQ(quest.mStages.size(), 2u);
            EXPECT_EQ(quest.mStages[0].mIndex, 10);
            EXPECT_EQ(quest.mStages[1].mIndex, 100);
            ASSERT_EQ(quest.mStages[0].mLogEntries.size(), 1u);
            ASSERT_EQ(quest.mStages[1].mLogEntries.size(), 1u);

            const QuestLogEntry& first = quest.mStages[0].mLogEntries[0];
            EXPECT_EQ(first.mFlags, 0);
            EXPECT_TRUE(first.mHasLogText);
            EXPECT_EQ(first.mLogText, "I met someone.");
            EXPECT_TRUE(first.mConditions.empty());
            EXPECT_EQ(first.mScript.scriptSource, "SetObjectiveDisplayed TestQuest 10 1");
            EXPECT_EQ(first.mScript.compiledScript.size(), 12u);
            EXPECT_EQ(first.mScript.scriptHeader.compiledSize, 12u);
            ASSERT_EQ(first.mScript.references.size(), 1u);

            const QuestLogEntry& last = quest.mStages[1].mLogEntries[0];
            EXPECT_EQ(last.mFlags, QuestLogEntry::Flag_CompleteQuest);
            EXPECT_EQ(last.mLogText, "It is done.");
            ASSERT_EQ(last.mConditions.size(), 1u);
            EXPECT_EQ(last.mConditions[0].functionIndex, static_cast<std::uint32_t>(FUN_GetStageDone));
            EXPECT_TRUE(last.mScript.scriptSource.empty());
            EXPECT_EQ(last.mNextQuest, ESM::FormId::fromUint32(0x00104def));
        }

        TEST(Esm4QuestTest, shouldReadObjectivesAndGiveEachTargetItsOwnConditions)
        {
            const Quest quest = loadQuest(makeTypical());

            ASSERT_EQ(quest.mObjectives.size(), 1u);
            const QuestObjective& objective = quest.mObjectives[0];
            EXPECT_EQ(objective.mIndex, 10);
            EXPECT_EQ(objective.mDisplayText, "Talk to someone");
            ASSERT_EQ(objective.mTargets.size(), 2u);
            EXPECT_EQ(objective.mTargets[0].mReference, ESM::FormId::fromUint32(0x00104111));
            EXPECT_EQ(objective.mTargets[0].mFlags, 0);
            EXPECT_TRUE(objective.mTargets[0].mConditions.empty());
            EXPECT_EQ(objective.mTargets[1].mFlags, QuestTarget::Flag_CompassMarkerIgnoresLocks);
            ASSERT_EQ(objective.mTargets[1].mConditions.size(), 2u);
            EXPECT_EQ(objective.mTargets[1].mConditions[1].functionIndex, static_cast<std::uint32_t>(FUN_GetDisabled));
            // None of the target conditions leaked into the quest's own.
            EXPECT_EQ(quest.mTargetConditions.size(), 1u);
        }

        TEST(Esm4QuestTest, shouldFindStagesAndObjectivesByIndex)
        {
            const Quest quest = loadQuest(makeTypical());

            ASSERT_NE(quest.findStage(100), nullptr);
            EXPECT_EQ(quest.findStage(100)->mLogEntries[0].mLogText, "It is done.");
            EXPECT_EQ(quest.findStage(20), nullptr);
            ASSERT_NE(quest.findObjective(10), nullptr);
            EXPECT_EQ(quest.findObjective(11), nullptr);
        }

        TEST(Esm4QuestTest, shouldKeepSeveralLogEntriesOfOneStageApart)
        {
            // VMS20 stage 100 has five, each with its own condition and script.
            const Quest quest = loadQuest({
                { "EDID", zstring("Several") },
                { "DATA", questData(0, 0.f) },
                { "INDX", bytes(std::int16_t(100)) },
                { "QSDT", std::string(1, '\0') },
                { "CTDA", condition(FUN_GetIsID) },
                { "CNAM", zstring("one") },
                { "SCHR", scriptHeader(0, 4) },
                { "SCTX", "set a to 1" },
                { "QSDT", std::string(1, '\x02') },
                { "CTDA", condition(FUN_GetDead) },
                { "CTDA", condition(FUN_GetDisabled) },
                { "CNAM", zstring("two") },
                { "SCHR", scriptHeader(0, 4) },
                { "SCTX", "set a to 2" },
            });

            ASSERT_EQ(quest.mStages.size(), 1u);
            ASSERT_EQ(quest.mStages[0].mLogEntries.size(), 2u);
            EXPECT_EQ(quest.mStages[0].mLogEntries[0].mScript.scriptSource, "set a to 1");
            EXPECT_EQ(quest.mStages[0].mLogEntries[0].mConditions.size(), 1u);
            EXPECT_EQ(quest.mStages[0].mLogEntries[1].mFlags, QuestLogEntry::Flag_FailQuest);
            EXPECT_EQ(quest.mStages[0].mLogEntries[1].mScript.scriptSource, "set a to 2");
            EXPECT_EQ(quest.mStages[0].mLogEntries[1].mConditions.size(), 2u);
            EXPECT_TRUE(quest.mTargetConditions.empty());
        }

        TEST(Esm4QuestTest, shouldKeepAStageWithNoLogEntry)
        {
            // 74 stages in FalloutNV.esm are a bare INDX.
            const Quest quest = loadQuest({
                { "EDID", zstring("Bare") },
                { "INDX", bytes(std::int16_t(5)) },
                { "INDX", bytes(std::int16_t(255)) },
                { "QSDT", std::string(1, '\0') },
            });

            ASSERT_EQ(quest.mStages.size(), 2u);
            EXPECT_TRUE(quest.mStages[0].mLogEntries.empty());
            EXPECT_EQ(quest.mStages[1].mIndex, 255);
            EXPECT_EQ(quest.mStages[1].mLogEntries.size(), 1u);
            EXPECT_FALSE(quest.mStages[1].mLogEntries[0].mHasLogText);
        }

        TEST(Esm4QuestTest, shouldGiveATargetWithNoObjectiveOneOfItsOwn)
        {
            const Quest quest = loadQuest({
                { "EDID", zstring("Orphan") },
                { "QSTA", target(0x00104111, 0) },
                { "CTDA", condition(FUN_GetDead) },
            });

            ASSERT_EQ(quest.mObjectives.size(), 1u);
            EXPECT_EQ(quest.mObjectives[0].mIndex, 0);
            ASSERT_EQ(quest.mObjectives[0].mTargets.size(), 1u);
            EXPECT_EQ(quest.mObjectives[0].mTargets[0].mConditions.size(), 1u);
            EXPECT_TRUE(quest.mTargetConditions.empty());
        }

        TEST(Esm4QuestTest, shouldIgnoreEntryPartsWithNoEntryToBelongTo)
        {
            const Quest quest = loadQuest({
                { "EDID", zstring("Stray") },
                { "QSDT", std::string(1, '\x01') }, // before any stage
                { "CNAM", zstring("lost") },
                { "SCHR", scriptHeader(0, 4) },
                { "SCTX", "set a to 1" },
                { "INDX", bytes(std::int16_t(10)) },
                { "QOBJ", bytes(std::int32_t(1)) },
                { "CTDA", condition(FUN_GetDead) }, // after an objective, before any target
                { "FULL", zstring("Still read") },
            });

            ASSERT_EQ(quest.mStages.size(), 1u);
            EXPECT_TRUE(quest.mStages[0].mLogEntries.empty());
            EXPECT_TRUE(quest.mTargetConditions.empty());
            ASSERT_EQ(quest.mObjectives.size(), 1u);
            EXPECT_TRUE(quest.mObjectives[0].mTargets.empty());
            EXPECT_EQ(quest.mQuestName, "Still read");
        }

        TEST(Esm4QuestTest, shouldSkipTruncatedSubrecordsAndStayInStep)
        {
            const Quest quest = loadQuest({
                { "EDID", zstring("Truncated") },
                { "DATA", std::string(5, '\0') },
                { "INDX", std::string(1, '\x0a') },
                { "QSDT", std::string() },
                { "QOBJ", std::string(2, '\0') },
                { "QSTA", std::string(4, '\0') },
                { "CTDA", std::string(20, '\0') }, // the one 20-byte condition in the game
                { "NAM0", std::string(2, '\0') },
                { "INDX", bytes(std::int16_t(20)) },
                { "QSDT", std::string(1, '\x01') },
                { "CNAM", std::string() },
                { "FULL", zstring("After") },
            });

            EXPECT_EQ(quest.mData.flags, 0);
            ASSERT_EQ(quest.mStages.size(), 1u);
            EXPECT_EQ(quest.mStages[0].mIndex, 20);
            ASSERT_EQ(quest.mStages[0].mLogEntries.size(), 1u);
            EXPECT_EQ(quest.mStages[0].mLogEntries[0].mFlags, QuestLogEntry::Flag_CompleteQuest);
            EXPECT_TRUE(quest.mStages[0].mLogEntries[0].mHasLogText);
            EXPECT_TRUE(quest.mStages[0].mLogEntries[0].mLogText.empty());
            EXPECT_TRUE(quest.mObjectives.empty());
            EXPECT_TRUE(quest.mTargetConditions.empty());
            EXPECT_EQ(quest.mQuestName, "After");
        }

        TEST(Esm4QuestTest, shouldReadAQuestWithNothingButAnEditorId)
        {
            const Quest quest = loadQuest({ { "EDID", zstring("Empty") } });

            EXPECT_EQ(quest.mEditorId, "Empty");
            EXPECT_TRUE(quest.mStages.empty());
            EXPECT_TRUE(quest.mObjectives.empty());
            EXPECT_EQ(quest.mData.flags, 0);
            EXPECT_EQ(quest.findStage(0), nullptr);
        }
    }
}
