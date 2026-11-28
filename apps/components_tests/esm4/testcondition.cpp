#include <components/esm4/condition.hpp>
#include <components/esm4/loadidle.hpp>
#include <components/esm4/loadinfo.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/esm4/reader.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace ESM4
{
    namespace
    {
        constexpr std::uint16_t sGetIsId = 72;
        constexpr std::uint16_t sGetActorValue = 14;
        constexpr std::uint16_t sGetIsVoiceType = 427;
        constexpr std::uint16_t sGetDistance = 1;
        constexpr std::uint16_t sGetDisposition = 76;
        constexpr std::uint16_t sHasFriendDisposition = 403;
        constexpr std::uint16_t sGetVatsValue = 408;
        constexpr std::uint16_t sGetQuestVariable = 79;

        struct Ctda
        {
            std::uint8_t mType = 0;
            float mValue = 0.f;
            std::uint32_t mGlobal = 0; // written over the value when non-zero
            std::uint16_t mFunction = 0;
            std::uint32_t mParam1 = 0;
            std::uint32_t mParam2 = 0;
            std::uint32_t mRunOn = 0;
            std::uint32_t mReference = 0;
        };

        std::vector<std::uint8_t> bytes(const Ctda& c, std::size_t size = 28)
        {
            std::vector<std::uint8_t> out(28, 0);
            out[0] = c.mType;
            if (c.mGlobal != 0)
                std::memcpy(&out[4], &c.mGlobal, 4);
            else
                std::memcpy(&out[4], &c.mValue, 4);
            std::memcpy(&out[8], &c.mFunction, 2);
            std::memcpy(&out[12], &c.mParam1, 4);
            std::memcpy(&out[16], &c.mParam2, 4);
            std::memcpy(&out[20], &c.mRunOn, 4);
            std::memcpy(&out[24], &c.mReference, 4);
            out.resize(size);
            return out;
        }

        // Stands in for the reader: puts every adjusted FormId in content
        // file 7, so a test can tell an adjusted parameter from a raw one.
        ESM::FormId adjustTo7(std::uint32_t raw)
        {
            return ESM::FormId{ raw & 0xffffff, 7 };
        }

        Condition decode(const Ctda& c, std::size_t size = 28)
        {
            Condition condition;
            EXPECT_TRUE(condition.decode(bytes(c, size), adjustTo7));
            return condition;
        }

        TEST(Esm4ConditionTest, shouldReadEveryFieldOfTheFalloutForm)
        {
            Ctda c;
            c.mType = 0x60 | Condition::sFlagOr; // >=, OR
            c.mValue = 2.5f;
            c.mFunction = sGetIsId;
            c.mParam1 = 0x0010ad3f;
            c.mRunOn = 2;
            c.mReference = 0x00104c6c;
            const Condition condition = decode(c);

            EXPECT_EQ(condition.mComparison, static_cast<std::uint8_t>(ConditionComparison::GreaterOrEqual));
            EXPECT_TRUE(condition.isOr());
            EXPECT_FALSE(condition.usesGlobal());
            EXPECT_EQ(condition.mValue, 2.5f);
            EXPECT_EQ(condition.mFunction, sGetIsId);
            EXPECT_EQ(condition.mRunOn, 2u);
            EXPECT_EQ(condition.mForms[0], (ESM::FormId{ 0x10ad3f, 7 }));
            EXPECT_EQ(condition.mParams[0], 0x0010ad3fu);
            EXPECT_EQ(condition.mReference, (ESM::FormId{ 0x104c6c, 7 }));
        }

        TEST(Esm4ConditionTest, shouldAdjustOnlyTheParametersThatNameRecords)
        {
            Ctda c;
            c.mFunction = sGetActorValue; // an actor value code, not a record
            c.mParam1 = 0x20;
            const Condition value = decode(c);
            EXPECT_FALSE(value.isForm(0));
            EXPECT_FALSE(value.mForms[0].isSet());
            EXPECT_EQ(value.getInt(0), 0x20);

            c.mFunction = sGetQuestVariable; // quest, then a variable index
            c.mParam1 = 0x0010e5a6;
            c.mParam2 = 3;
            const Condition questVar = decode(c);
            EXPECT_TRUE(questVar.mForms[0].isSet());
            EXPECT_FALSE(questVar.mForms[1].isSet());
            EXPECT_EQ(questVar.getInt(1), 3);
        }

        TEST(Esm4ConditionTest, shouldLeaveAnEmptyRecordParameterEmpty)
        {
            Ctda c;
            c.mFunction = sGetDistance;
            const Condition condition = decode(c);
            EXPECT_TRUE(condition.isForm(0));
            EXPECT_FALSE(condition.mForms[0].isSet());
            EXPECT_FALSE(condition.mReference.isSet());
        }

        TEST(Esm4ConditionTest, shouldReadAGlobalAsTheComparisonValue)
        {
            Ctda c;
            c.mType = Condition::sFlagUseGlobal;
            c.mGlobal = 0x0001b1e2;
            c.mFunction = sGetActorValue;
            const Condition condition = decode(c);
            EXPECT_TRUE(condition.usesGlobal());
            EXPECT_EQ(condition.mGlobal, (ESM::FormId{ 0x01b1e2, 7 }));
        }

        TEST(Esm4ConditionTest, shouldTakeGetVatsValuesSecondParameterAsARecordOnlyForRecordKinds)
        {
            Ctda c;
            c.mFunction = sGetVatsValue;
            c.mParam1 = 0; // weapon
            c.mParam2 = 0x000e3778;
            EXPECT_TRUE(decode(c).mForms[1].isSet());
            c.mParam1 = 5; // target part: an actor value code
            c.mParam2 = 0x2a;
            EXPECT_FALSE(decode(c).mForms[1].isSet());
            c.mParam1 = 10; // critical effect list
            c.mParam2 = 0x000e3778;
            EXPECT_TRUE(decode(c).mForms[1].isSet());
        }

        // GenericSupMutBehemoth's quest condition, the 20-byte CTDA of
        // FalloutNV.esm's QUST records, byte for byte.
        TEST(Esm4ConditionTest, shouldReadTheTwentyByteFormWithoutRunOnFields)
        {
            const std::vector<std::uint8_t> data = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f, 0xab, 0x01, 0x00,
                0x00, 0x29, 0x24, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00 };
            Condition condition;
            ASSERT_TRUE(condition.decode(data, adjustTo7));
            EXPECT_EQ(condition.mFunction, sGetIsVoiceType);
            EXPECT_EQ(condition.mValue, 1.f);
            EXPECT_EQ(condition.mForms[0], (ESM::FormId{ 0x022429, 7 }));
            EXPECT_EQ(condition.mRunOn, 0u);
            EXPECT_FALSE(condition.mReference.isSet());
        }

        TEST(Esm4ConditionTest, shouldReadTheTes4FormsRunOnButNoReference)
        {
            Ctda c;
            c.mFunction = sGetIsId;
            c.mRunOn = 1;
            c.mReference = 0x123456;
            const Condition condition = decode(c, 24);
            EXPECT_EQ(condition.mRunOn, 1u);
            EXPECT_FALSE(condition.mReference.isSet());
        }

        TEST(Esm4ConditionTest, shouldFoldTheOldRunOnFlagsIntoTheRunOnField)
        {
            Ctda c;
            c.mType = Condition::sFlagRunOnTarget | Condition::sFlagOr;
            const Condition target = decode(c, 20);
            EXPECT_EQ(target.mRunOn, static_cast<std::uint32_t>(ConditionRunOn::Target));
            EXPECT_EQ(target.mFlags, Condition::sFlagOr);

            c.mType = Condition::sFlagRunOnReference;
            const Condition reference = decode(c, 20);
            EXPECT_EQ(reference.mRunOn, static_cast<std::uint32_t>(ConditionRunOn::Reference));
            EXPECT_EQ(reference.mFlags, 0);
        }

        TEST(Esm4ConditionTest, shouldRefuseASubrecordTooShortToHoldAFunction)
        {
            Condition condition;
            EXPECT_FALSE(condition.decode(bytes(Ctda{}, 19), adjustTo7));
            EXPECT_FALSE(condition.decode({}, adjustTo7));
        }

        TEST(Esm4ConditionTest, shouldCompareAsTheSixCodesSay)
        {
            EXPECT_TRUE(compareCondition(0, 1.f, 1.f));
            EXPECT_FALSE(compareCondition(0, 1.f, 2.f));
            EXPECT_TRUE(compareCondition(1, 1.f, 2.f));
            EXPECT_FALSE(compareCondition(1, 2.f, 2.f));
            EXPECT_TRUE(compareCondition(2, 3.f, 2.f));
            EXPECT_FALSE(compareCondition(2, 2.f, 2.f));
            EXPECT_TRUE(compareCondition(3, 2.f, 2.f));
            EXPECT_FALSE(compareCondition(3, 1.f, 2.f));
            EXPECT_TRUE(compareCondition(4, 1.f, 2.f));
            EXPECT_FALSE(compareCondition(4, 2.f, 2.f));
            EXPECT_TRUE(compareCondition(5, 2.f, 2.f));
            EXPECT_FALSE(compareCondition(5, 3.f, 2.f));
            // codes 6 and 7 fit in the three bits and hold
            EXPECT_TRUE(compareCondition(6, 0.f, 1.f));
            EXPECT_TRUE(compareCondition(7, 0.f, 1.f));
        }

        TEST(Esm4ConditionTableTest, shouldBeSortedAndUnique)
        {
            const auto table = getConditionFunctions();
            ASSERT_FALSE(table.empty());
            for (std::size_t i = 1; i < table.size(); ++i)
                EXPECT_LT(table[i - 1].mIndex, table[i].mIndex) << table[i].mName;
            EXPECT_EQ(table.size(), 338u);
        }

        TEST(Esm4ConditionTableTest, shouldNameTheMostUsedFunctions)
        {
            const std::map<std::uint16_t, std::string_view> expected
                = { { 72, "GetIsID" }, { 427, "GetIsVoiceType" }, { 79, "GetQuestVariable" }, { 71, "GetInFaction" },
                      { 74, "GetGlobalValue" }, { 575, "GetReputationThreshold" }, { 14, "GetActorValue" },
                      { 420, "GetObjectiveCompleted" }, { 47, "GetItemCount" }, { 58, "GetStage" } };
            for (const auto& [index, name] : expected)
            {
                const ConditionFunctionInfo* info = findConditionFunction(index);
                ASSERT_NE(info, nullptr) << index;
                EXPECT_EQ(info->mName, name);
            }
            EXPECT_EQ(findConditionFunction(2), nullptr);
            ASSERT_NE(findConditionFunction("getisvoicetype"), nullptr);
            EXPECT_EQ(findConditionFunction("getisvoicetype")->mIndex, 427);
            EXPECT_EQ(findConditionFunction("NoSuchFunction"), nullptr);
        }

        TEST(Esm4ConditionTableTest, shouldKnowWhichParametersAreRecords)
        {
            EXPECT_EQ(findConditionFunction(72)->mParams[0], ConditionParam::BaseObject);
            EXPECT_EQ(findConditionFunction(79)->mParams[1], ConditionParam::VariableName);
            EXPECT_EQ(findConditionFunction(14)->mParams[0], ConditionParam::ActorValue);
            EXPECT_TRUE(isFormParam(ConditionParam::Reference));
            EXPECT_TRUE(isFormParam(ConditionParam::Worldspace));
            EXPECT_FALSE(isFormParam(ConditionParam::VatsValueParam));
            EXPECT_FALSE(isFormParam(ConditionParam::Integer));
            EXPECT_TRUE(isReferenceParam(ConditionParam::Actor));
            EXPECT_FALSE(isReferenceParam(ConditionParam::ActorBase));
        }

        // --- the list -----------------------------------------------------

        Condition item(bool orFlag, int id)
        {
            Condition c;
            c.mFlags = orFlag ? Condition::sFlagOr : 0;
            c.mParams[0] = static_cast<std::uint32_t>(id); // which answer the test evaluator gives
            return c;
        }

        // Answers by item id: true, false, or a disposition failure.
        struct Answers
        {
            std::map<int, ConditionItemResult> mById;
            std::vector<int> mAsked = {};

            ConditionListResult run(const std::vector<Condition>& list)
            {
                return combineConditions(list, [this](const Condition& c) {
                    const int id = c.getInt(0);
                    mAsked.push_back(id);
                    return mById.at(id);
                });
            }
        };

        constexpr ConditionItemResult sTrue{ true, false };
        constexpr ConditionItemResult sFalse{ false, false };
        constexpr ConditionItemResult sDisposition{ false, true };

        TEST(Esm4ConditionListTest, shouldBeTrueWhenEmpty)
        {
            Answers answers;
            const ConditionListResult result = answers.run({});
            EXPECT_TRUE(result.mValue);
            EXPECT_FALSE(result.mDispositionFailure);
        }

        TEST(Esm4ConditionListTest, shouldAndItemsAndStopAtTheFirstFalse)
        {
            Answers answers{ { { 1, sTrue }, { 2, sFalse }, { 3, sTrue } } };
            const ConditionListResult result = answers.run({ item(false, 1), item(false, 2), item(false, 3) });
            EXPECT_FALSE(result.mValue);
            EXPECT_FALSE(result.mDispositionFailure);
            EXPECT_EQ(answers.mAsked, (std::vector<int>{ 1, 2 }));
        }

        TEST(Esm4ConditionListTest, shouldBindOrTighterThanAnd)
        {
            // A or, B, C  is  (A || B) && C
            Answers answers{ { { 1, sFalse }, { 2, sTrue }, { 3, sTrue } } };
            EXPECT_TRUE(answers.run({ item(true, 1), item(false, 2), item(false, 3) }).mValue);

            // A, B or, C  is  A && (B || C): A false settles it
            Answers second{ { { 1, sFalse }, { 2, sTrue }, { 3, sTrue } } };
            EXPECT_FALSE(second.run({ item(false, 1), item(true, 2), item(false, 3) }).mValue);
            EXPECT_EQ(second.mAsked, (std::vector<int>{ 1 }));
        }

        TEST(Esm4ConditionListTest, shouldSkipTheRestOfAnOrGroupOnceItIsTrue)
        {
            Answers answers{ { { 1, sTrue }, { 2, sFalse }, { 3, sFalse }, { 4, sTrue } } };
            const ConditionListResult result
                = answers.run({ item(true, 1), item(true, 2), item(false, 3), item(false, 4) });
            EXPECT_TRUE(result.mValue);
            EXPECT_EQ(answers.mAsked, (std::vector<int>{ 1, 4 }));
            EXPECT_EQ(result.mEvaluated, 2u);
        }

        TEST(Esm4ConditionListTest, shouldCloseAnOrGroupThatRunsToTheEnd)
        {
            Answers answers{ { { 1, sTrue }, { 2, sFalse }, { 3, sFalse } } };
            EXPECT_FALSE(answers.run({ item(false, 1), item(true, 2), item(true, 3) }).mValue);
            Answers second{ { { 1, sTrue }, { 2, sFalse }, { 3, sTrue } } };
            EXPECT_TRUE(second.run({ item(false, 1), item(true, 2), item(true, 3) }).mValue);
        }

        TEST(Esm4ConditionListTest, shouldReportAFailureOnlyOfDisposition)
        {
            Answers answers{ { { 1, sTrue }, { 2, sDisposition }, { 3, sTrue } } };
            const ConditionListResult result = answers.run({ item(false, 1), item(false, 2), item(false, 3) });
            EXPECT_FALSE(result.mValue);
            EXPECT_TRUE(result.mDispositionFailure);
            // a disposition failure does not stop the list
            EXPECT_EQ(answers.mAsked, (std::vector<int>{ 1, 2, 3 }));
        }

        TEST(Esm4ConditionListTest, shouldLetADefiniteFailureOverrideDisposition)
        {
            Answers answers{ { { 1, sDisposition }, { 2, sFalse }, { 3, sTrue } } };
            const ConditionListResult result = answers.run({ item(false, 1), item(false, 2), item(false, 3) });
            EXPECT_FALSE(result.mValue);
            EXPECT_FALSE(result.mDispositionFailure);
            EXPECT_EQ(answers.mAsked, (std::vector<int>{ 1, 2 }));
        }

        TEST(Esm4ConditionListTest, shouldTreatAnOrGroupAsDispositionOnlyIfNoMemberFailedOtherwise)
        {
            Answers onlyDisposition{ { { 1, sDisposition }, { 2, sDisposition } } };
            EXPECT_TRUE(onlyDisposition.run({ item(true, 1), item(false, 2) }).mDispositionFailure);

            Answers mixed{ { { 1, sDisposition }, { 2, sFalse } } };
            const ConditionListResult result = mixed.run({ item(true, 1), item(false, 2) });
            EXPECT_FALSE(result.mValue);
            EXPECT_FALSE(result.mDispositionFailure);
        }

        TEST(Esm4ConditionListTest, shouldTreatSkippedItemsAsTrue)
        {
            Answers answers{ { { 1, sFalse }, { 2, sTrue } } };
            const std::vector<Condition> list = { item(false, 1), item(false, 2) };
            const ConditionListResult result = combineConditions(
                list,
                [&](const Condition& c) {
                    answers.mAsked.push_back(c.getInt(0));
                    return answers.mById.at(c.getInt(0));
                },
                [](const Condition& c) { return c.getInt(0) == 1; });
            EXPECT_TRUE(result.mValue);
            EXPECT_EQ(answers.mAsked, (std::vector<int>{ 2 }));
        }

        // --- one item -----------------------------------------------------

        struct FakeRef
        {
            int mId = 0;
            bool isEmpty() const { return mId == 0; }
        };

        struct FakeWorld : ConditionWorld<FakeRef>
        {
            std::map<int, int> mCombatTargets;
            std::map<int, int> mLinked;
            std::map<std::uint32_t, float> mGlobals;
            // what call() saw
            int mRunOn = -1;
            int mDefaultParam = -1;
            std::optional<double> mAnswer = 1.0;

            FakeRef getCombatTarget(const FakeRef& actor) override { return { mCombatTargets[actor.mId] }; }
            FakeRef getLinkedReference(const FakeRef& ref) override { return { mLinked[ref.mId] }; }
            FakeRef getReference(const ESM::FormId& id) override { return { static_cast<int>(id.mIndex) }; }
            std::optional<float> getGlobal(const ESM::FormId& id) override
            {
                const auto found = mGlobals.find(id.mIndex);
                if (found == mGlobals.end())
                    return std::nullopt;
                return found->second;
            }
            std::optional<double> call(const Condition&, const FakeRef& runOn, const FakeRef& defaultParam) override
            {
                mRunOn = runOn.mId;
                mDefaultParam = defaultParam.mId;
                return mAnswer;
            }
        };

        Condition runOn(ConditionRunOn where, std::uint16_t function = sGetDistance)
        {
            Condition c;
            c.mFunction = function;
            c.mRunOn = static_cast<std::uint32_t>(where);
            c.mValue = 1.f;
            return c;
        }

        TEST(Esm4ConditionItemTest, shouldRunOnTheSubjectWithTheTargetAsTheDefaultParameter)
        {
            FakeWorld world;
            EXPECT_TRUE(
                evaluateConditionItem(runOn(ConditionRunOn::Subject), FakeRef{ 10 }, FakeRef{ 20 }, world).mValue);
            EXPECT_EQ(world.mRunOn, 10);
            EXPECT_EQ(world.mDefaultParam, 20);
        }

        TEST(Esm4ConditionItemTest, shouldSwapForTheTarget)
        {
            FakeWorld world;
            evaluateConditionItem(runOn(ConditionRunOn::Target), FakeRef{ 10 }, FakeRef{ 20 }, world);
            EXPECT_EQ(world.mRunOn, 20);
            EXPECT_EQ(world.mDefaultParam, 10);
        }

        TEST(Esm4ConditionItemTest, shouldRunOnTheNamedReference)
        {
            FakeWorld world;
            Condition c = runOn(ConditionRunOn::Reference);
            c.mReference = ESM::FormId{ 33, 0 };
            evaluateConditionItem(c, FakeRef{ 10 }, FakeRef{ 20 }, world);
            EXPECT_EQ(world.mRunOn, 33);
            EXPECT_EQ(world.mDefaultParam, 20);

            evaluateConditionItem(runOn(ConditionRunOn::Reference), FakeRef{ 10 }, FakeRef{ 20 }, world);
            EXPECT_EQ(world.mRunOn, 0);
        }

        TEST(Esm4ConditionItemTest, shouldRunOnTheCombatTargetWithTheSubjectAsTheDefault)
        {
            FakeWorld world;
            world.mCombatTargets[10] = 44;
            evaluateConditionItem(runOn(ConditionRunOn::CombatTarget), FakeRef{ 10 }, FakeRef{ 20 }, world);
            EXPECT_EQ(world.mRunOn, 44);
            EXPECT_EQ(world.mDefaultParam, 10);
        }

        TEST(Esm4ConditionItemTest, shouldRunOnTheLinkedReferenceWithNoDefault)
        {
            FakeWorld world;
            world.mLinked[10] = 55;
            evaluateConditionItem(runOn(ConditionRunOn::LinkedReference), FakeRef{ 10 }, FakeRef{ 20 }, world);
            EXPECT_EQ(world.mRunOn, 55);
            EXPECT_EQ(world.mDefaultParam, 0);
        }

        TEST(Esm4ConditionItemTest, shouldFillOnlyAnEmptyReferenceParameter)
        {
            FakeWorld world;
            Condition named = runOn(ConditionRunOn::Subject);
            named.mParams[0] = 0x1234;
            evaluateConditionItem(named, FakeRef{ 10 }, FakeRef{ 20 }, world);
            EXPECT_EQ(world.mDefaultParam, 0);

            // GetIsID takes a base object, not a reference: no default
            evaluateConditionItem(runOn(ConditionRunOn::Subject, sGetIsId), FakeRef{ 10 }, FakeRef{ 20 }, world);
            EXPECT_EQ(world.mDefaultParam, 0);
        }

        TEST(Esm4ConditionItemTest, shouldCompareWithAGlobalAndAMissingGlobalAsZero)
        {
            FakeWorld world;
            world.mAnswer = 3.0;
            world.mGlobals[5] = 3.f;
            Condition c = runOn(ConditionRunOn::Subject);
            c.mFlags = Condition::sFlagUseGlobal;
            c.mGlobal = ESM::FormId{ 5, 0 };
            EXPECT_TRUE(evaluateConditionItem(c, FakeRef{ 10 }, FakeRef{ 20 }, world).mValue);

            c.mGlobal = ESM::FormId{ 6, 0 };
            EXPECT_FALSE(evaluateConditionItem(c, FakeRef{ 10 }, FakeRef{ 20 }, world).mValue);
            world.mAnswer = 0.0;
            EXPECT_TRUE(evaluateConditionItem(c, FakeRef{ 10 }, FakeRef{ 20 }, world).mValue);
        }

        TEST(Esm4ConditionItemTest, shouldBeFalseButNotADispositionFailureWhenItCannotBeEvaluated)
        {
            FakeWorld world;
            world.mAnswer = std::nullopt;
            Condition c = runOn(ConditionRunOn::Subject, sHasFriendDisposition);
            const ConditionItemResult result = evaluateConditionItem(c, FakeRef{ 10 }, FakeRef{ 20 }, world);
            EXPECT_FALSE(result.mValue);
            EXPECT_FALSE(result.mDispositionFailure);
        }

        TEST(Esm4ConditionItemTest, shouldFlagTheDispositionFailures)
        {
            FakeWorld world;
            world.mAnswer = 10.0;
            Condition c = runOn(ConditionRunOn::Subject, sGetDisposition);
            c.mValue = 50.f;
            c.mComparison = static_cast<std::uint8_t>(ConditionComparison::GreaterOrEqual);
            EXPECT_TRUE(evaluateConditionItem(c, FakeRef{ 10 }, FakeRef{ 20 }, world).mDispositionFailure);

            // GetDisposition < 50 failing is an ordinary failure
            world.mAnswer = 60.0;
            c.mComparison = static_cast<std::uint8_t>(ConditionComparison::Less);
            const ConditionItemResult less = evaluateConditionItem(c, FakeRef{ 10 }, FakeRef{ 20 }, world);
            EXPECT_FALSE(less.mValue);
            EXPECT_FALSE(less.mDispositionFailure);

            Condition friendly = runOn(ConditionRunOn::Subject, sHasFriendDisposition);
            world.mAnswer = 0.0;
            EXPECT_TRUE(evaluateConditionItem(friendly, FakeRef{ 10 }, FakeRef{ 20 }, world).mDispositionFailure);

            // other functions never are
            Condition other = runOn(ConditionRunOn::Subject, sGetIsId);
            EXPECT_FALSE(evaluateConditionItem(other, FakeRef{ 10 }, FakeRef{ 20 }, world).mDispositionFailure);
        }

        // --- the loaders --------------------------------------------------

        struct RecordBuilder
        {
            std::string mData;

            void append(const void* data, std::size_t size) { mData.append(static_cast<const char*>(data), size); }
            template <class T>
            void write(T value)
            {
                append(&value, sizeof(T));
            }
            void recordHeader(const char* type, std::uint32_t dataSize, std::uint32_t formId)
            {
                append(type, 4);
                write(dataSize);
                write(std::uint32_t(0));
                write(formId);
                write(std::uint32_t(0));
                write(std::uint16_t(15));
                write(std::uint16_t(0));
            }
            void subRecord(const char* type, const std::string& data)
            {
                append(type, 4);
                write(static_cast<std::uint16_t>(data.size()));
                append(data.data(), data.size());
            }
        };

        std::string asString(const std::vector<std::uint8_t>& data)
        {
            return std::string(reinterpret_cast<const char*>(data.data()), data.size());
        }

        std::string makeEsm(const char* type, const std::vector<std::pair<const char*, std::string>>& subs)
        {
            RecordBuilder esm;
            struct
            {
                float mVersion = 1.34f;
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            esm.recordHeader("TES4", 6 + sizeof(hedr), 0);
            esm.subRecord("HEDR", std::string(reinterpret_cast<const char*>(&hedr), sizeof(hedr)));
            std::uint32_t size = 0;
            for (const auto& [name, data] : subs)
                size += 6 + static_cast<std::uint32_t>(data.size());
            esm.recordHeader(type, size, 0x00012345);
            for (const auto& [name, data] : subs)
                esm.subRecord(name, data);
            return esm.mData;
        }

        template <class T>
        T loadRecord(const std::string& bytes)
        {
            Reader reader(std::make_unique<std::istringstream>(bytes), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            reader.getRecordData();
            T record;
            record.load(reader);
            return record;
        }

        Ctda voiceType(std::uint32_t voice, bool orFlag)
        {
            Ctda c;
            c.mType = orFlag ? Condition::sFlagOr : 0;
            c.mValue = 1.f;
            c.mFunction = sGetIsVoiceType;
            c.mParam1 = voice;
            return c;
        }

        TEST(Esm4ConditionLoaderTest, shouldKeepEveryConditionOfAnInfo)
        {
            const std::string esm = makeEsm("INFO",
                { { "CTDA", asString(bytes(voiceType(0x13ad7, true))) },
                    { "CTDA", asString(bytes(voiceType(0x13ad8, false))) },
                    { "CTDA", asString(bytes(voiceType(0x13ad9, false), 20)) } });
            const DialogInfo info = loadRecord<DialogInfo>(esm);
            ASSERT_EQ(info.mConditions.size(), 3u);
            EXPECT_TRUE(info.mConditions[0].isOr());
            EXPECT_EQ(info.mConditions[1].mForms[0].mIndex, 0x13ad8u);
            EXPECT_EQ(info.mConditions[2].mForms[0].mIndex, 0x13ad9u);
        }

        TEST(Esm4ConditionLoaderTest, shouldSkipATruncatedConditionAndKeepReading)
        {
            const std::string esm = makeEsm("IDLE",
                { { "EDID", std::string("TestIdle\0", 9) }, { "CTDA", asString(bytes(voiceType(1, false), 12)) },
                    { "CTDA", asString(bytes(voiceType(0x13ad8, false), 24)) } });
            const IdleAnimation idle = loadRecord<IdleAnimation>(esm);
            EXPECT_EQ(idle.mEditorId, "TestIdle");
            ASSERT_EQ(idle.mConditions.size(), 1u);
            EXPECT_EQ(idle.mConditions[0].mFunction, sGetIsVoiceType);
        }

        TEST(Esm4ConditionLoaderTest, shouldReadPackageConditionsOfEverySize)
        {
            const std::string esm = makeEsm("PACK",
                { { "EDID", std::string("TestPack\0", 9) }, { "CTDA", asString(bytes(voiceType(2, false), 20)) },
                    { "CTDA", asString(bytes(voiceType(3, false), 28)) } });
            const AIPackage pack = loadRecord<AIPackage>(esm);
            EXPECT_EQ(pack.mConditions.size(), 2u);
        }

        std::string faction(std::uint32_t formId, std::int8_t rank)
        {
            std::string out(reinterpret_cast<const char*>(&formId), 4);
            out.push_back(static_cast<char>(rank));
            out.append(3, '\0');
            return out;
        }

        // Conditions ask about every faction an NPC is in and its voice type:
        // one SNAM per faction, and VTCK, among subrecords that are skipped.
        TEST(Esm4ConditionLoaderTest, shouldKeepEveryFactionAndTheVoiceTypeOfAnNpc)
        {
            const std::uint32_t voice = 0x00013ad7;
            const std::string esm = makeEsm("NPC_",
                { { "EDID", std::string("TestNpc\0", 8) }, { "SNAM", faction(0x0001b2a4, 0) },
                    { "TINC", std::string("\x01\x02\x03\x04", 4) },
                    { "VTCK", std::string(reinterpret_cast<const char*>(&voice), 4) },
                    { "SNAM", faction(0x0010a1e2, -1) }, { "TINV", std::string("\x05\x06\x07\x08", 4) } });
            const Npc npc = loadRecord<Npc>(esm);
            EXPECT_EQ(npc.mEditorId, "TestNpc");
            ASSERT_EQ(npc.mFactions.size(), 2u);
            EXPECT_EQ(npc.mFactions[0].faction & 0xffffff, 0x01b2a4u);
            EXPECT_EQ(npc.mFactions[1].rank, -1);
            EXPECT_EQ(npc.mVoiceType.mIndex, 0x013ad7u);
        }
    }
}
