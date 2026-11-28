#include <components/esm4/loaddial.hpp>
#include <components/esm4/loadinfo.hpp>
#include <components/esm4/reader.hpp>
#include <components/esm4/readerutils.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace ESM4
{
    namespace
    {
        // The shapes are the ones FalloutNV.esm uses (workspace
        // tools/fnv-dialogue-census.py --orders and --dialorders). The most
        // common INFO: DATA QSTI, a response (TRDT NAM1 NAM2 NAM3), conditions,
        // the begin script's SCHR, NEXT, the end script's SCHR. DIAL: EDID,
        // QSTI with its INFC/INFX links, FULL, PNAM, DATA.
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

        std::string subRecords(const std::vector<Sub>& subs)
        {
            std::string out;
            for (const Sub& sub : subs)
            {
                out += sub.mType;
                out += bytes(static_cast<std::uint16_t>(sub.mData.size()));
                out += sub.mData;
            }
            return out;
        }

        std::string record(const char* type, std::uint32_t formId, const std::vector<Sub>& subs)
        {
            const std::string data = subRecords(subs);
            std::string out(type, 4);
            out += bytes(static_cast<std::uint32_t>(data.size()));
            out += bytes(std::uint32_t(0)); // flags
            out += bytes(formId);
            out += bytes(std::uint32_t(0)); // revision
            out += bytes(std::uint16_t(15)); // version
            out += bytes(std::uint16_t(0));
            return out + data;
        }

        std::string group(std::uint32_t label, std::int32_t type, const std::string& contents)
        {
            std::string out = "GRUP";
            out += bytes(static_cast<std::uint32_t>(24 + contents.size()));
            out += bytes(label);
            out += bytes(type);
            out += bytes(std::uint32_t(0)); // stamp, unknown
            out += bytes(std::uint32_t(0)); // version, unknown
            return out + contents;
        }

        std::string makeEsm(const std::string& body)
        {
            struct
            {
                float mVersion = 1.34f;
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            return record("TES4", 0, { { "HEDR", bytes(hedr) } }) + body;
        }

        std::string responseData(std::uint32_t emotion, std::int32_t value, std::uint8_t number)
        {
            std::string out = bytes(emotion) + bytes(value) + bytes(std::uint32_t(0));
            out += bytes(static_cast<std::uint32_t>(number));
            out += bytes(std::uint32_t(0)); // sound
            out += bytes(std::uint32_t(1)); // use emotion animation
            return out;
        }

        std::string infoData(std::uint8_t type, std::uint8_t nextSpeaker, std::uint16_t flags)
        {
            return bytes(type) + bytes(nextSpeaker) + bytes(flags);
        }

        std::string scriptHeader(std::uint32_t refs, std::uint32_t compiled)
        {
            ScriptHeader header{};
            header.refCount = refs;
            header.compiledSize = compiled;
            return bytes(header);
        }

        struct Loaded
        {
            std::vector<Dialogue> mTopics;
            std::vector<DialogInfo> mInfos;
        };

        Loaded load(const std::string& body)
        {
            Reader reader(std::make_unique<std::istringstream>(makeEsm(body)), "test.esm", nullptr, nullptr, false);
            Loaded loaded;
            ReaderUtils::readAll(
                reader,
                [&](Reader& r) {
                    const std::uint32_t type = r.hdr().record.typeId;
                    if (type == REC_DIAL)
                    {
                        r.getRecordData();
                        loaded.mTopics.emplace_back().load(r);
                        return true;
                    }
                    if (type == REC_INFO)
                    {
                        r.getRecordData();
                        loaded.mInfos.emplace_back().load(r);
                        return true;
                    }
                    return false;
                },
                [](Reader&) {});
            return loaded;
        }

        std::string topic(std::uint32_t formId, const std::vector<Sub>& subs, const std::string& infos)
        {
            // A record with no subrecords at all ends the reader's walk, so a
            // topic always has its editor id here.
            std::vector<Sub> all = subs;
            if (all.empty())
                all.push_back({ "EDID", zstring("Topic") });
            return record("DIAL", formId, all) + group(formId, 7, infos);
        }

        std::vector<Sub> typicalInfo()
        {
            return {
                { "DATA", infoData(0, 0, INFO_SayOnce | INFO_LowIntelligence) },
                { "QSTI", bytes(std::uint32_t(0x00104c1c)) },
                { "TRDT", responseData(EMO_Happy, 50, 1) },
                { "NAM1", zstring("Well, howdy.") },
                { "NAM2", zstring("friendly") },
                { "NAM3", zstring("") },
                { "TRDT", responseData(EMO_Neutral, 0, 2) },
                { "NAM1", zstring("What can I do for you?") },
                { "NAM2", zstring("") },
                { "NAM3", zstring("") },
                { "CTDA", std::string(28, '\0') },
                { "TCLT", bytes(std::uint32_t(0x0010a001)) },
                { "TCLT", bytes(std::uint32_t(0x0010a002)) },
                { "NAME", bytes(std::uint32_t(0x0010a003)) },
                { "ANAM", bytes(std::uint32_t(0x00104e85)) },
                { "KNAM", bytes(std::uint32_t(0x0000036f)) },
                { "RNAM", zstring("Hello there.") },
                { "SCHR", scriptHeader(0, 8) },
                { "SCDA", std::string(8, '\x10') },
                { "SCTX", "SetStage VMS01 10" },
                { "SCRO", bytes(std::uint32_t(0x00104c1c)) },
                { "NEXT", "" },
                { "SCHR", scriptHeader(0, 4) },
                { "SCDA", std::string(4, '\x11') },
                { "SCTX", "StartCombat player" },
            };
        }

        TEST(Esm4DialogueLoaderTest, shouldReadEveryPartOfAnInfo)
        {
            const Loaded loaded = load(
                topic(0x00100001, { { "EDID", zstring("GREETING") } }, record("INFO", 0x00100002, typicalInfo())));
            ASSERT_EQ(loaded.mInfos.size(), 1u);
            const DialogInfo& info = loaded.mInfos[0];
            EXPECT_EQ(info.mTopic, ESM::FormId::fromUint32(0x00100001));
            EXPECT_EQ(info.mQuest, ESM::FormId::fromUint32(0x00104c1c));
            EXPECT_TRUE(info.hasFlag(INFO_SayOnce));
            EXPECT_TRUE(info.hasFlag(INFO_LowIntelligence));
            EXPECT_FALSE(info.hasFlag(INFO_Goodbye));
            ASSERT_EQ(info.mResponses.size(), 2u);
            EXPECT_EQ(info.mResponses[0].mText, "Well, howdy.");
            EXPECT_EQ(info.mResponses[0].mNotes, "friendly");
            EXPECT_EQ(info.mResponses[0].mEmotion, static_cast<std::uint32_t>(EMO_Happy));
            EXPECT_EQ(info.mResponses[0].mEmotionValue, 50);
            EXPECT_EQ(info.mResponses[0].mNumber, 1);
            EXPECT_TRUE(info.mResponses[0].mUseEmotionAnimation);
            EXPECT_EQ(info.mResponses[1].mText, "What can I do for you?");
            EXPECT_EQ(info.mResponses[1].mNumber, 2);
            EXPECT_EQ(info.mConditions.size(), 1u);
            ASSERT_EQ(info.mChoices.size(), 2u);
            EXPECT_EQ(info.mChoices[1], ESM::FormId::fromUint32(0x0010a002));
            ASSERT_EQ(info.mAddTopics.size(), 1u);
            EXPECT_EQ(info.mSpeaker, ESM::FormId::fromUint32(0x00104e85));
            EXPECT_EQ(info.mSkillOrPerk, ESM::FormId::fromUint32(0x0000036f));
            EXPECT_EQ(info.mPrompt, "Hello there.");
            EXPECT_EQ(info.mScript.scriptSource, "SetStage VMS01 10");
            EXPECT_EQ(info.mScript.compiledScript.size(), 8u);
            ASSERT_EQ(info.mScript.references.size(), 1u);
            EXPECT_EQ(info.mEndScript.scriptSource, "StartCombat player");
            EXPECT_EQ(info.mEndScript.compiledScript.size(), 4u);
            EXPECT_TRUE(info.mEndScript.references.empty());
        }

        TEST(Esm4DialogueLoaderTest, shouldKeepTheOrderOfTheTopicGroupAndLinkEachInfoToItsTopic)
        {
            const std::string body
                = topic(0x00100010, { { "EDID", zstring("TopicA") } },
                      record("INFO", 0x00100011, { { "QSTI", bytes(std::uint32_t(0x00104c1c)) } })
                          + record("INFO", 0x00100012, { { "QSTI", bytes(std::uint32_t(0x00104c1c)) } }))
                + topic(0x00100020, { { "EDID", zstring("TopicB") } },
                    record("INFO", 0x00100021, { { "QSTI", bytes(std::uint32_t(0x00104c1c)) } }));
            const Loaded loaded = load(body);
            ASSERT_EQ(loaded.mTopics.size(), 2u);
            ASSERT_EQ(loaded.mInfos.size(), 3u);
            EXPECT_EQ(loaded.mInfos[0].mId, ESM::FormId::fromUint32(0x00100011));
            EXPECT_EQ(loaded.mInfos[1].mId, ESM::FormId::fromUint32(0x00100012));
            EXPECT_EQ(loaded.mInfos[0].mTopic, ESM::FormId::fromUint32(0x00100010));
            EXPECT_EQ(loaded.mInfos[1].mTopic, ESM::FormId::fromUint32(0x00100010));
            EXPECT_EQ(loaded.mInfos[2].mTopic, ESM::FormId::fromUint32(0x00100020));
        }

        TEST(Esm4DialogueLoaderTest, shouldReadTheConversationLinksAndFollowUps)
        {
            const Loaded loaded = load(topic(0x00100001, {},
                record("INFO", 0x00100002,
                    { { "DATA", infoData(1, 0, INFO_Random | INFO_RandomEnd) }, { "TCLF", bytes(std::uint32_t(0xd3)) },
                        { "TCLF", bytes(std::uint32_t(0x0010a005)) }, { "TCFU", bytes(std::uint32_t(0x0010a006)) },
                        { "DNAM", bytes(std::uint32_t(4)) } })));
            ASSERT_EQ(loaded.mInfos.size(), 1u);
            const DialogInfo& info = loaded.mInfos[0];
            EXPECT_EQ(info.mDialType, 1);
            EXPECT_TRUE(info.hasFlag(INFO_Random));
            EXPECT_TRUE(info.hasFlag(INFO_RandomEnd));
            ASSERT_EQ(info.mLinkFrom.size(), 2u);
            EXPECT_EQ(info.mLinkFrom[0], ESM::FormId::fromUint32(0xd3));
            ASSERT_EQ(info.mFollowUps.size(), 1u);
            EXPECT_EQ(info.mFollowUps[0], ESM::FormId::fromUint32(0x0010a006));
            EXPECT_EQ(info.mDifficulty, 4u);
            EXPECT_TRUE(info.mResponses.empty());
        }

        TEST(Esm4DialogueLoaderTest, shouldSkipTruncatedPartsAndKeepReading)
        {
            const Loaded loaded = load(topic(0x00100001, {},
                record("INFO", 0x00100002,
                    { { "NAM1", zstring("a line with no TRDT is dropped") }, { "QSTI", std::string(2, '\x01') },
                        { "TRDT", std::string(8, '\0') }, { "TCLT", std::string(3, '\x01') },
                        { "TRDT", responseData(0, 0, 3) }, { "NAM1", zstring("kept") },
                        { "TCLT", bytes(std::uint32_t(0)) }, { "DNAM", std::string(2, '\0') },
                        { "DATA", infoData(0, 0, INFO_Goodbye) } })));
            ASSERT_EQ(loaded.mInfos.size(), 1u);
            const DialogInfo& info = loaded.mInfos[0];
            EXPECT_TRUE(info.mQuest.isZeroOrUnset());
            // The short TRDT still opens a line; it just carries nothing.
            ASSERT_EQ(info.mResponses.size(), 2u);
            EXPECT_EQ(info.mResponses[0].mText, "");
            EXPECT_EQ(info.mResponses[1].mText, "kept");
            EXPECT_EQ(info.mResponses[1].mNumber, 3);
            EXPECT_TRUE(info.mChoices.empty());
            EXPECT_EQ(info.mDifficulty, 0u);
            EXPECT_TRUE(info.hasFlag(INFO_Goodbye));
        }

        TEST(Esm4DialogueLoaderTest, shouldReadAnEmptyInfo)
        {
            const Loaded loaded
                = load(topic(0x00100001, {}, record("INFO", 0x00100002, { { "QSTI", bytes(std::uint32_t(0)) } })));
            ASSERT_EQ(loaded.mInfos.size(), 1u);
            EXPECT_TRUE(loaded.mInfos[0].mResponses.empty());
            EXPECT_TRUE(loaded.mInfos[0].mScript.scriptSource.empty());
            EXPECT_TRUE(loaded.mInfos[0].mEndScript.scriptSource.empty());
            EXPECT_EQ(loaded.mInfos[0].mInfoFlags, 0);
        }

        TEST(Esm4DialogueLoaderTest, shouldReadATopicWithItsQuestsAndInfoLinks)
        {
            const Loaded loaded = load(record("DIAL", 0x00100001,
                { { "EDID", zstring("VMS01Topic") }, { "QSTI", bytes(std::uint32_t(0x00104c1c)) },
                    { "INFC", bytes(std::uint32_t(0x00100100)) }, { "INFX", bytes(std::int32_t(2)) },
                    { "INFC", bytes(std::uint32_t(0x00100101)) }, { "INFX", bytes(std::int32_t(5)) },
                    // the same INFO again moves the first link
                    { "INFC", bytes(std::uint32_t(0x00100100)) }, { "INFX", bytes(std::int32_t(7)) },
                    { "QSTI", bytes(std::uint32_t(0x00104c1d)) }, { "INFC", bytes(std::uint32_t(0x00100102)) },
                    { "FULL", zstring("Tell me about the town.") }, { "PNAM", bytes(75.f) },
                    { "TDUM", zstring("Town?") }, { "DATA", std::string("\x00\x02", 2) } }));
            ASSERT_EQ(loaded.mTopics.size(), 1u);
            const Dialogue& dial = loaded.mTopics[0];
            EXPECT_EQ(dial.mEditorId, "VMS01Topic");
            EXPECT_EQ(dial.mTopicName, "Tell me about the town.");
            EXPECT_EQ(dial.mTextDumb, "Town?");
            EXPECT_FLOAT_EQ(dial.mPriority, 75.f);
            EXPECT_EQ(dial.mDialType, 0);
            EXPECT_EQ(dial.mDialFlags, Dialogue::Flag_TopLevel);
            ASSERT_EQ(dial.mQuestInfos.size(), 2u);
            ASSERT_EQ(dial.mQuestInfos[0].mLinks.size(), 2u);
            EXPECT_EQ(dial.mQuestInfos[0].mLinks[0].mInfo, ESM::FormId::fromUint32(0x00100100));
            EXPECT_EQ(dial.mQuestInfos[0].mLinks[0].mIndex, 7);
            EXPECT_EQ(dial.mQuestInfos[0].mLinks[1].mIndex, 5);
            ASSERT_EQ(dial.mQuestInfos[1].mLinks.size(), 1u);
            EXPECT_EQ(dial.mQuestInfos[1].mLinks[0].mIndex, -1);
        }

        TEST(Esm4DialogueLoaderTest, shouldDefaultThePriorityAndIgnoreLinksBeforeAnyQuest)
        {
            const Loaded loaded = load(record("DIAL", 0x00100001,
                { { "INFC", bytes(std::uint32_t(0x00100100)) }, { "INFX", bytes(std::int32_t(2)) },
                    { "PNAM", std::string(2, '\0') }, { "DATA", std::string(1, '\x01') } }));
            ASSERT_EQ(loaded.mTopics.size(), 1u);
            EXPECT_FLOAT_EQ(loaded.mTopics[0].mPriority, 50.f);
            EXPECT_TRUE(loaded.mTopics[0].mQuestInfos.empty());
            EXPECT_EQ(loaded.mTopics[0].mDialType, 1);
        }
    }
}

#include <components/files/openfile.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace ESM4
{
    namespace
    {
        // The real file, when OPENFALLOUT_DATA_DIR names a directory holding
        // it, against the counts workspace tools/fnv-dialogue-census.py reads.
        TEST(Esm4DialogueCorpusTest, shouldReadEveryTopicAndInfoOfTheBaseGame)
        {
            const char* dir = std::getenv("OPENFALLOUT_DATA_DIR");
            const std::filesystem::path path
                = dir == nullptr ? std::filesystem::path() : std::filesystem::path(dir) / "FalloutNV.esm";
            if (dir == nullptr || !std::filesystem::exists(path))
                GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

            std::size_t topics = 0, topLevel = 0, links = 0;
            std::size_t infos = 0, withTopic = 0, responses = 0, choices = 0, linkFrom = 0, followUps = 0,
                        addTopics = 0, speakers = 0, prompts = 0, checks = 0, conditions = 0, begin = 0, end = 0;
            Reader reader(Files::openBinaryInputFileStream(path), path, nullptr, nullptr);
            ReaderUtils::readAll(
                reader,
                [&](Reader& r) {
                    const std::uint32_t type = r.hdr().record.typeId;
                    if (type == REC_DIAL)
                    {
                        r.getRecordData();
                        Dialogue dial;
                        dial.load(r);
                        ++topics;
                        topLevel += (dial.mDialFlags & Dialogue::Flag_TopLevel) != 0;
                        for (const DialogueQuest& quest : dial.mQuestInfos)
                            links += quest.mLinks.size();
                        return true;
                    }
                    if (type != REC_INFO)
                        return false;
                    r.getRecordData();
                    DialogInfo info;
                    info.load(r);
                    ++infos;
                    withTopic += !info.mTopic.isZeroOrUnset();
                    responses += info.mResponses.size();
                    choices += info.mChoices.size();
                    linkFrom += !info.mLinkFrom.empty();
                    followUps += !info.mFollowUps.empty();
                    addTopics += !info.mAddTopics.empty();
                    speakers += !info.mSpeaker.isZeroOrUnset();
                    prompts += !info.mPrompt.empty();
                    checks += !info.mSkillOrPerk.isZeroOrUnset();
                    conditions += info.mConditions.size();
                    begin += !info.mScript.scriptSource.empty();
                    end += !info.mEndScript.scriptSource.empty();
                    return true;
                },
                [](Reader&) {});

            EXPECT_EQ(topics, 18215u);
            EXPECT_EQ(topLevel, 2283u);
            EXPECT_GT(links, 2400u);
            EXPECT_EQ(infos, 23247u);
            EXPECT_EQ(withTopic, infos);
            EXPECT_EQ(responses, 29674u);
            EXPECT_EQ(choices, 21757u);
            EXPECT_EQ(linkFrom, 645u);
            EXPECT_EQ(followUps, 1107u);
            EXPECT_EQ(addTopics, 420u);
            EXPECT_EQ(speakers, 11355u);
            EXPECT_EQ(prompts, 1411u);
            EXPECT_EQ(checks, 1097u);
            EXPECT_EQ(conditions, 59664u);
            // SCTX present, whitespace or not (the census counts non-blank ones).
            EXPECT_GE(begin, 2814u);
            EXPECT_GE(end, 4499u);
        }
    }
}
