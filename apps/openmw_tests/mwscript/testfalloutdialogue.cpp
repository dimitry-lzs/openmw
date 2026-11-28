#include <gtest/gtest.h>

#include <components/esm4/loaddial.hpp>
#include <components/esm4/loadinfo.hpp>

#include "apps/openmw/mwscript/falloutconditions.hpp"
#include "apps/openmw/mwscript/falloutdialogue.hpp"

#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{
    using namespace MWScript;

    constexpr std::uint32_t sQuest = 0x100;
    constexpr std::uint32_t sOtherQuest = 0x101;

    ESM::FormId id(std::uint32_t value)
    {
        return ESM::FormId::fromUint32(value);
    }

    struct FalloutDialogueTest : public ::testing::Test
    {
        std::deque<ESM4::Dialogue> mTopics;
        std::deque<ESM4::DialogInfo> mInfos;
        FalloutDialogueIndex mIndex;
        FalloutDialogue mDialogue{ mIndex };

        std::set<std::uint32_t> mFalse; // INFOs whose conditions fail
        std::set<std::uint32_t> mDisposition; // ... fail on disposition only
        std::set<std::uint32_t> mStopped; // quests not running
        float mIntelligence = 5.f;
        float mSpeech = 30.f;
        unsigned mRandom = 0;
        std::vector<std::string> mScripts;
        std::size_t mOffset = 0;

        ESM4::Dialogue& topic(std::uint32_t formId, const std::string& editorId, float priority = 50.f,
            std::uint8_t flags = 0, std::uint8_t type = 0)
        {
            ESM4::Dialogue& dial = mTopics.emplace_back();
            dial.mId = id(formId);
            dial.mFlags = 0;
            dial.mEditorId = editorId;
            dial.mTopicName = editorId + " name";
            dial.mPriority = priority;
            dial.mDialFlags = flags;
            dial.mDialType = type;
            dial.mQuestInfos.push_back({ id(sQuest), {} });
            return dial;
        }

        ESM4::DialogInfo& info(std::uint32_t formId, const ESM4::Dialogue& dial, const std::string& text,
            std::uint16_t flags = 0, std::uint32_t quest = sQuest)
        {
            ESM4::DialogInfo& record = mInfos.emplace_back();
            record.mId = id(formId);
            record.mFlags = 0;
            record.mTopic = dial.mId;
            record.mQuest = id(quest);
            record.mInfoFlags = flags;
            record.mFileOffset = ++mOffset;
            ESM4::DialogResponse& line = record.mResponses.emplace_back();
            line.mText = text;
            line.mNumber = 1;
            return record;
        }

        void build()
        {
            std::vector<const ESM4::Dialogue*> topics;
            for (const ESM4::Dialogue& dial : mTopics)
                topics.push_back(&dial);
            std::vector<const ESM4::DialogInfo*> infos;
            for (const ESM4::DialogInfo& record : mInfos)
                infos.push_back(&record);
            mIndex.build(topics, infos);

            FalloutDialogue::World world;
            world.mQuestRunning = [this](const ESM::FormId& quest) { return mStopped.count(quest.mIndex) == 0; };
            world.mInfoConditions = [this](const ESM4::DialogInfo& record, const MWWorld::Ptr&, const MWWorld::Ptr&) {
                const bool disposition = mDisposition.count(record.mId.mIndex) != 0;
                return FalloutDialogue::World::ConditionResult{ mFalse.count(record.mId.mIndex) == 0 && !disposition,
                    disposition };
            };
            world.mActorValue = [this](const MWWorld::Ptr&, int code) { return code == 9 ? mIntelligence : mSpeech; };
            world.mIsPlayer = [](const MWWorld::Ptr&) { return true; };
            world.mRandom = [this](unsigned n) { return mRandom % n; };
            world.mRunResultScript = [this](const ESM4::DialogInfo& record, bool end, const MWWorld::Ptr&) {
                mScripts.push_back(
                    (end ? "end " : "begin ") + record.mScript.scriptSource + record.mEndScript.scriptSource);
            };
            world.mToday = []() { return 3; };
            world.mCheckName = [](const ESM::FormId& form) { return form.mIndex == 0x36f ? "Speech" : ""; };
            mDialogue.setWorld(world);
            mDialogue.clear();
        }

        const ESM4::DialogInfo* say(const ESM4::Dialogue& dial, FalloutDialogue::MatchOptions options = {})
        {
            return mDialogue.findInfo(*mIndex.findTopic(dial.mId), {}, {}, options).mInfo;
        }
    };

    TEST_F(FalloutDialogueTest, indexShouldKeepFileOrderPerQuestAndPutQuestsTheTopicDoesNotNameLast)
    {
        ESM4::Dialogue& dial = topic(0x10, "Hello");
        info(0x22, dial, "other quest", 0, sOtherQuest);
        info(0x21, dial, "second");
        mInfos.front().mFileOffset = 50; // read after the next one
        info(0x20, dial, "first").mFileOffset = 40;
        mInfos[1].mFileOffset = 45;
        build();
        const FalloutDialogueIndex::Topic* indexed = mIndex.findTopic(dial.mId);
        ASSERT_NE(indexed, nullptr);
        ASSERT_EQ(indexed->mQuests.size(), 2u);
        EXPECT_EQ(indexed->mQuests[0].mQuest, id(sQuest));
        ASSERT_EQ(indexed->mQuests[0].mInfos.size(), 2u);
        EXPECT_EQ(indexed->mQuests[0].mInfos[0]->mId, id(0x20));
        EXPECT_EQ(indexed->mQuests[0].mInfos[1]->mId, id(0x21));
        EXPECT_EQ(indexed->mQuests[1].mQuest, id(sOtherQuest));
    }

    TEST_F(FalloutDialogueTest, indexShouldInsertLinkedInfosAtTheirIndexAndDropLinksToOwnOnes)
    {
        ESM4::Dialogue& dial = topic(0x10, "Hello");
        ESM4::Dialogue& elsewhere = topic(0x11, "Elsewhere");
        info(0x20, dial, "a");
        info(0x21, dial, "b");
        info(0x30, elsewhere, "linked");
        dial.mQuestInfos[0].mLinks = { { id(0x30), 1 }, { id(0x21), 0 }, { id(0x99), -1 } };
        build();
        const auto& infos = mIndex.findTopic(dial.mId)->mQuests[0].mInfos;
        ASSERT_EQ(infos.size(), 3u);
        EXPECT_EQ(infos[0]->mId, id(0x20));
        EXPECT_EQ(infos[1]->mId, id(0x30));
        EXPECT_EQ(infos[2]->mId, id(0x21));
        EXPECT_EQ(mIndex.getLinkCount(), 1u);
        // The linked INFO's own topic is the one whose group holds it.
        EXPECT_EQ(mIndex.topicOf(*infos[1])->mRecord->mId, elsewhere.mId);
    }

    TEST_F(FalloutDialogueTest, shouldPickTheFirstInfoWhoseConditionsHoldOfARunningQuest)
    {
        ESM4::Dialogue& dial = topic(0x10, "Hello");
        info(0x20, dial, "of a stopped quest", 0, sOtherQuest);
        info(0x21, dial, "conditions false");
        info(0x22, dial, "this one");
        info(0x23, dial, "not reached");
        dial.mQuestInfos.insert(dial.mQuestInfos.begin(), { id(sOtherQuest), {} });
        mStopped = { sOtherQuest };
        mFalse = { 0x21 };
        build();
        ASSERT_NE(say(dial), nullptr);
        EXPECT_EQ(say(dial)->mId, id(0x22));
    }

    TEST_F(FalloutDialogueTest, shouldPickAtRandomWithinARandomGroupEndedByAPlainInfo)
    {
        ESM4::Dialogue& dial = topic(0x10, "Hello");
        info(0x20, dial, "r1", ESM4::INFO_Random);
        info(0x21, dial, "r2", ESM4::INFO_Random);
        info(0x22, dial, "plain ends the group");
        info(0x23, dial, "r3", ESM4::INFO_Random);
        build();
        std::set<std::uint32_t> seen;
        for (mRandom = 0; mRandom < 6; ++mRandom)
            seen.insert(say(dial)->mId.mIndex);
        EXPECT_EQ(seen, (std::set<std::uint32_t>{ 0x20, 0x21 }));
    }

    TEST_F(FalloutDialogueTest, aRandomEndInfoShouldCloseTheRandomGroup)
    {
        ESM4::Dialogue& dial = topic(0x10, "Hello");
        info(0x20, dial, "r1", ESM4::INFO_Random);
        info(0x21, dial, "r2", ESM4::INFO_Random | ESM4::INFO_RandomEnd);
        info(0x22, dial, "r3", ESM4::INFO_Random);
        build();
        std::set<std::uint32_t> seen;
        for (mRandom = 0; mRandom < 6; ++mRandom)
            seen.insert(say(dial)->mId.mIndex);
        EXPECT_EQ(seen, (std::set<std::uint32_t>{ 0x20, 0x21 }));
    }

    TEST_F(FalloutDialogueTest, aSayOnceInfoShouldNotBeSaidAgain)
    {
        ESM4::Dialogue& dial = topic(0x10, "Hello");
        info(0x20, dial, "once", ESM4::INFO_SayOnce);
        info(0x21, dial, "after");
        build();
        EXPECT_EQ(say(dial)->mId, id(0x20));
        mDialogue.runResult(*say(dial), false, {});
        EXPECT_EQ(say(dial)->mId, id(0x21));
        mDialogue.clear();
        EXPECT_EQ(say(dial)->mId, id(0x20));
    }

    TEST_F(FalloutDialogueTest, shouldGateInfosOnTheListenersIntelligence)
    {
        ESM4::Dialogue& dial = topic(0x10, "Hello");
        info(0x20, dial, "for the dim", ESM4::INFO_LowIntelligence);
        info(0x21, dial, "for the bright", ESM4::INFO_HighIntelligence);
        build();
        mIntelligence = 4.f; // iDialogueDummySpeakThisIntOrBelow
        EXPECT_EQ(say(dial)->mId, id(0x20));
        mIntelligence = 5.f;
        EXPECT_EQ(say(dial)->mId, id(0x21));
    }

    TEST_F(FalloutDialogueTest, aDispositionFailureShouldBeAReturnedRefusalUnlessFiltered)
    {
        ESM4::Dialogue& dial = topic(0x10, "Hello");
        info(0x20, dial, "only disposition fails");
        build();
        mDisposition = { 0x20 };
        const FalloutDialogue::Match match = mDialogue.findInfo(*mIndex.findTopic(dial.mId), {}, {});
        ASSERT_NE(match.mInfo, nullptr);
        EXPECT_TRUE(match.mDeferred);
        FalloutDialogue::MatchOptions filtered;
        filtered.mFilter = true;
        EXPECT_EQ(say(dial, filtered), nullptr);
    }

    TEST_F(FalloutDialogueTest, aLinkedFromInfoShouldOnlyFollowItsTopicOrAny)
    {
        ESM4::Dialogue& dial = topic(0x10, "Hello");
        ESM4::Dialogue& before = topic(0x11, "Before");
        ESM4::Dialogue& other = topic(0x12, "Other");
        ESM4::Dialogue& any = topic(0xd3, "ANY");
        info(0x20, dial, "after Before").mLinkFrom = { before.mId };
        info(0x21, dial, "after anything").mLinkFrom = { any.mId };
        info(0x22, dial, "plain");
        build();
        FalloutDialogue::MatchOptions options;
        options.mPreviousTopic = &before;
        EXPECT_EQ(say(dial, options)->mId, id(0x20));
        options.mPreviousTopic = &other;
        EXPECT_EQ(say(dial, options)->mId, id(0x21));
        // With no previous topic and not filtered, link-from does not apply.
        EXPECT_EQ(say(dial)->mId, id(0x20));
        // Filtered (Say/SayTo), an INFO with conversation data but no
        // link-from is not said after a topic.
        mInfos[0].mLinkFrom.clear();
        mInfos[1].mLinkFrom.clear();
        mInfos[0].mChoices = { other.mId };
        options.mFilter = true;
        EXPECT_EQ(say(dial, options)->mId, id(0x21));
    }

    TEST_F(FalloutDialogueTest, aConversationShouldGreetOfferTheTopLevelTopicsByPriorityAndRunScriptsInOrder)
    {
        ESM4::Dialogue& greeting = topic(0xc8, "GREETING", 90.f);
        ESM4::Dialogue& low = topic(0x11, "Low", 40.f, ESM4::Dialogue::Flag_TopLevel);
        ESM4::Dialogue& high = topic(0x12, "High", 60.f, ESM4::Dialogue::Flag_TopLevel);
        topic(0x13, "Unknown", 70.f);
        ESM4::DialogInfo& hello = info(0x20, greeting, "Well, howdy.");
        hello.mScript.scriptSource = "B";
        hello.mEndScript.scriptSource = "E";
        info(0x21, low, "low line");
        info(0x22, high, "high line").mPrompt = "{laughs} Ask about the high thing";
        info(0x23, mTopics[3], "never offered");
        build();

        ASSERT_TRUE(mDialogue.startConversation({}));
        EXPECT_TRUE(mDialogue.isInConversation());
        ASSERT_EQ(mDialogue.getLines().size(), 1u);
        EXPECT_EQ(mDialogue.getLines()[0].mText, "Well, howdy.");
        EXPECT_EQ(mScripts, (std::vector<std::string>{ "begin BE", "end BE" }));
        const std::vector<FalloutDialogue::Choice> choices = mDialogue.getChoices();
        ASSERT_EQ(choices.size(), 2u);
        EXPECT_EQ(choices[0].mText, "Ask about the high thing");
        EXPECT_EQ(choices[1].mText, "Low name");
        EXPECT_TRUE(choices[0].mUnread);

        ASSERT_TRUE(mDialogue.choose(1));
        EXPECT_EQ(mDialogue.getLines().back().mText, "low line");
        EXPECT_EQ(mDialogue.getLines().back().mPrompt, "Low name");
        // Said now, so shown dim.
        const std::vector<FalloutDialogue::Choice> after = mDialogue.getChoices();
        ASSERT_EQ(after.size(), 2u);
        EXPECT_FALSE(after[1].mUnread);
        EXPECT_TRUE(mDialogue.hasTalkedToPlayer({}));
    }

    TEST_F(FalloutDialogueTest, choicesShouldBeOfferedInTheirOwnOrderAndAddTopics)
    {
        ESM4::Dialogue& greeting = topic(0xc8, "GREETING");
        ESM4::Dialogue& a = topic(0x11, "A", 90.f);
        ESM4::Dialogue& b = topic(0x12, "B", 10.f);
        ESM4::Dialogue& learned = topic(0x13, "Learned");
        ESM4::DialogInfo& hello = info(0x20, greeting, "Choose.");
        hello.mChoices = { b.mId, a.mId };
        info(0x21, a, "a line").mAddTopics = { learned.mId };
        info(0x22, b, "b line");
        info(0x23, learned, "learned line");
        build();
        ASSERT_TRUE(mDialogue.startConversation({}));
        std::vector<FalloutDialogue::Choice> choices = mDialogue.getChoices();
        ASSERT_EQ(choices.size(), 2u);
        EXPECT_EQ(choices[0].mInfo->mId, id(0x22));
        EXPECT_EQ(choices[1].mInfo->mId, id(0x21));
        ASSERT_TRUE(mDialogue.choose(1));
        // "A" has no choices: back to the topics the player knows, which now
        // include the one it taught.
        choices = mDialogue.getChoices();
        ASSERT_EQ(choices.size(), 1u);
        EXPECT_EQ(choices[0].mInfo->mId, id(0x23));
    }

    TEST_F(FalloutDialogueTest, aGoodbyeInfoShouldEndTheConversationAfterItsLines)
    {
        ESM4::Dialogue& greeting = topic(0xc8, "GREETING");
        ESM4::Dialogue& a = topic(0x11, "A");
        info(0x20, greeting, "Hello.").mChoices = { a.mId };
        ESM4::DialogInfo& bye = info(0x21, a, "Get lost.", ESM4::INFO_Goodbye);
        bye.mEndScript.scriptSource = "StartCombat";
        build();
        ASSERT_TRUE(mDialogue.startConversation({}));
        ASSERT_TRUE(mDialogue.choose(0));
        EXPECT_FALSE(mDialogue.isInConversation());
        EXPECT_EQ(mDialogue.getGoodbye(), FalloutDialogue::Goodbye::Forced);
        EXPECT_EQ(mDialogue.getLines().back().mText, "Get lost.");
        EXPECT_EQ(mScripts.back(), "end StartCombat");
    }

    TEST_F(FalloutDialogueTest, nothingLeftToSayShouldEndTheConversation)
    {
        ESM4::Dialogue& greeting = topic(0xc8, "GREETING");
        info(0x20, greeting, "Hello.");
        build();
        ASSERT_TRUE(mDialogue.startConversation({}));
        EXPECT_FALSE(mDialogue.isInConversation());
        EXPECT_EQ(mDialogue.getGoodbye(), FalloutDialogue::Goodbye::InvalidChoiceList);
    }

    TEST_F(FalloutDialogueTest, noGreetingShouldStartNothing)
    {
        ESM4::Dialogue& greeting = topic(0xc8, "GREETING");
        info(0x20, greeting, "Hello.");
        mFalse = { 0x20 };
        build();
        EXPECT_FALSE(mDialogue.startConversation({}));
        EXPECT_FALSE(mDialogue.isInConversation());
        EXPECT_FALSE(mDialogue.hasTalkedToPlayer({}));
    }

    TEST_F(FalloutDialogueTest, followUpsShouldBeSaidOneAfterAnother)
    {
        ESM4::Dialogue& greeting = topic(0xc8, "GREETING");
        ESM4::Dialogue& a = topic(0x11, "A", 50.f, ESM4::Dialogue::Flag_TopLevel);
        ESM4::Dialogue& hidden = topic(0x12, "Hidden");
        info(0x20, greeting, "First.").mFollowUps = { id(0x30), id(0x31) };
        info(0x30, hidden, "skipped follow-up");
        info(0x31, hidden, "Second.").mFollowUps = { id(0x32) };
        info(0x32, hidden, "Third.");
        info(0x21, a, "a line");
        mFalse = { 0x30 };
        build();
        ASSERT_TRUE(mDialogue.startConversation({}));
        ASSERT_EQ(mDialogue.getLines().size(), 3u);
        EXPECT_EQ(mDialogue.getLines()[1].mText, "Second.");
        EXPECT_EQ(mDialogue.getLines()[2].mText, "Third.");
        ASSERT_EQ(mDialogue.getChoices().size(), 1u);
    }

    TEST_F(FalloutDialogueTest, aSkillCheckShouldShowItsNumberAndThePlayersWhenShort)
    {
        ESM4::Dialogue& greeting = topic(0xc8, "GREETING");
        ESM4::Dialogue& a = topic(0x11, "A");
        info(0x20, greeting, "Hello.").mChoices = { a.mId };
        ESM4::DialogInfo& check = info(0x21, a, "You convinced me.");
        check.mPrompt = "Come on, be reasonable.";
        check.mSkillOrPerk = id(0x36f);
        ESM4::Condition speech;
        speech.mFunction = 14;
        speech.mParams[0] = 43;
        speech.mValue = 50.f;
        check.mConditions.push_back(speech);
        build();
        ASSERT_TRUE(mDialogue.startConversation({}));
        std::vector<FalloutDialogue::Choice> choices = mDialogue.getChoices();
        ASSERT_EQ(choices.size(), 1u);
        EXPECT_EQ(choices[0].mText, "[Speech 30/50] Come on, be reasonable.");
        EXPECT_TRUE(choices[0].mFailedCheck);
        mSpeech = 60.f;
        choices = mDialogue.getChoices();
        EXPECT_EQ(choices[0].mText, "[Speech 50] Come on, be reasonable.");
        EXPECT_FALSE(choices[0].mFailedCheck);
    }

    TEST_F(FalloutDialogueTest, addTopicShouldKeepTheKnownTopicsByPriority)
    {
        ESM4::Dialogue& a = topic(0x11, "A", 50.f, ESM4::Dialogue::Flag_TopLevel);
        ESM4::Dialogue& b = topic(0x12, "B", 70.f);
        build();
        EXPECT_EQ(mDialogue.getKnownTopics(), (std::vector<ESM::FormId>{ a.mId }));
        EXPECT_TRUE(mDialogue.addTopic(b.mId));
        EXPECT_FALSE(mDialogue.addTopic(b.mId));
        EXPECT_FALSE(mDialogue.addTopic(id(0x999)));
        EXPECT_EQ(mDialogue.getKnownTopics(), (std::vector<ESM::FormId>{ b.mId, a.mId }));
    }

    TEST(FalloutDialogueHelpersTest, voicePathShouldCutTheQuestAndTopicNamesToFit)
    {
        EXPECT_EQ(makeFalloutVoicePath("FalloutNV.esm", "MaleAdult01", "VMS01", "GREETING", 0x0110abcd, 1),
            "sound\\voice\\falloutnv.esm\\maleadult01\\vms01_greeting_0010abcd_1.ogg");
        // 13 + 15 > 25: the quest keeps 10, the topic 15.
        EXPECT_EQ(makeFalloutVoicePath("FalloutNV.esm", "V", "GSDocMitchell", "GSDocMitchellTopic", 0x123, 2),
            "sound\\voice\\falloutnv.esm\\v\\gsdocmitch_gsdocmitchellto_00000123_2.ogg");
        // A short quest leaves its unused characters to the topic.
        EXPECT_EQ(makeFalloutVoicePath("FalloutNV.esm", "V", "VMS1", "ATopicNameThatIsVeryLong", 0x1, 3),
            "sound\\voice\\falloutnv.esm\\v\\vms1_atopicnamethatisveryl_00000001_3.ogg");
    }

    TEST(FalloutDialogueHelpersTest, promptsShouldLoseBracedNotes)
    {
        EXPECT_EQ(removeBracedText("{Laughs} Sure thing."), "Sure thing.");
        EXPECT_EQ(removeBracedText("Plain."), "Plain.");
        EXPECT_EQ(removeBracedText("{all of it}"), "");
    }

    TEST(FalloutDialogueHelpersTest, speechChallengeChanceShouldFollowTheGamesFormula)
    {
        // FalloutNV.esm's settings: multiplier 2, speech base 50 (the
        // executable's default), disposition multiplier 1, disposition base
        // 30, auto success 0.9; average difficulty 55.
        EXPECT_EQ(getSpeechChallengeChance(50.f, 30.f, 55, 2.f, 50.f, 1.f, 30.f, 0.9f), 45);
        EXPECT_EQ(getSpeechChallengeChance(100.f, 30.f, 10, 2.f, 50.f, 1.f, 30.f, 0.9f), 100);
        EXPECT_EQ(getSpeechChallengeChance(0.f, 30.f, 55, 2.f, 50.f, 1.f, 30.f, 0.9f), 0);
    }

    TEST(FalloutDialogueConditionsTest, shouldAnswerTheTopicFunctionsFromTheDialogueRuntime)
    {
        for (const char* name : { "GetTalkedToPC", "IsTalking" })
        {
            const ESM4::ConditionFunctionInfo* function = ESM4::findConditionFunction(name);
            ASSERT_NE(function, nullptr) << name;
            EXPECT_EQ(getConditionAnswerer(function->mIndex), ConditionAnswerer::Dialogue) << name;
        }
    }
}
