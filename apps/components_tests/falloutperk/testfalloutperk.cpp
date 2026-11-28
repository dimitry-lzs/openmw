#include <components/esm4/loadperk.hpp>
#include <components/falloutav/actorvalue.hpp>
#include <components/falloutperk/entrypoints.hpp>
#include <components/falloutperk/perkset.hpp>
#include <components/falloutperk/progression.hpp>

#include <gtest/gtest.h>

#include <string>

namespace FalloutPerk
{
    namespace
    {
        using DataType = ESM4::PerkEntry::DataType;

        ESM4::PerkEntry valueEntry(int entryPoint, Function function, float value, int rank = 0, int priority = 0)
        {
            ESM4::PerkEntry entry;
            entry.mType = ESM4::PerkEntry::Type::EntryPoint;
            entry.mEntryPoint = static_cast<std::uint8_t>(entryPoint);
            entry.mFunction = static_cast<std::uint8_t>(function);
            entry.mRank = static_cast<std::uint8_t>(rank);
            entry.mPriority = static_cast<std::uint8_t>(priority);
            entry.mDataType = DataType::OneValue;
            entry.mValue1 = value;
            const EntryPointInfo* info = getEntryPoint(entryPoint);
            entry.mTabs.assign(info == nullptr ? 0 : info->mTabs.size(), {});
            return entry;
        }

        ESM4::Perk makePerk(std::uint32_t id, int ranks, int level = 2)
        {
            ESM4::Perk perk;
            perk.mId = ESM::FormId::fromUint32(id);
            perk.mEditorId = "Perk" + std::to_string(id);
            perk.mRanks = static_cast<std::uint8_t>(ranks);
            perk.mLevel = static_cast<std::uint8_t>(level);
            return perk;
        }

        // ---- the entry point table

        TEST(FalloutPerkEntryPointTest, table_matches_the_executable)
        {
            ASSERT_NE(getEntryPoint(0), nullptr);
            EXPECT_EQ(getEntryPoint(0)->mName, "Calculate Weapon Damage");
            EXPECT_EQ(getEntryPoint(0)->mTabs.size(), 3u);
            EXPECT_EQ(getEntryPoint(0)->mTabs[2], "Target");
            EXPECT_EQ(getEntryPoint(9)->mName, "Adjust Experience Points");
            EXPECT_EQ(getEntryPoint(9)->mTabs.size(), 1u);
            EXPECT_EQ(getEntryPoint(21)->mType, FunctionType::LeveledList);
            EXPECT_EQ(getEntryPoint(27)->mType, FunctionType::Activate);
            EXPECT_EQ(getEntryPoint(56)->mTabs[2], "Attacker Weapon");
            EXPECT_EQ(getEntryPoint(73)->mName, "Adjust Heavy Weapon Weight");
            EXPECT_EQ(getEntryPoint(74), nullptr);
            EXPECT_EQ(getEntryPoint(-1), nullptr);
            EXPECT_EQ(findEntryPoint("get max carry weight"), 22);
            EXPECT_FALSE(findEntryPoint("Not an entry point"));
            for (int i = 0; i < sEntryPointCount; ++i)
            {
                EXPECT_GE(getEntryPoint(i)->mTabs.size(), 1u) << i;
                EXPECT_EQ(getEntryPoint(i)->mTabs[0], "Perk Owner") << i;
            }
            EXPECT_EQ(getArgumentCount(FunctionType::Value), 1);
            EXPECT_EQ(getArgumentCount(FunctionType::Activate), 2);
            EXPECT_EQ(getFunctionName(3), "Multiply Value");
        }

        // ---- the functions

        TEST(FalloutPerkFunctionTest, set_add_multiply)
        {
            float value = 10.f;
            EXPECT_TRUE(
                applyValueFunction(valueEntry(9, Function::MultiplyValue, 1.1f), FunctionType::Value, value, {}));
            EXPECT_FLOAT_EQ(value, 11.f);
            EXPECT_TRUE(applyValueFunction(valueEntry(9, Function::AddValue, 2.f), FunctionType::Value, value, {}));
            EXPECT_FLOAT_EQ(value, 13.f);
            EXPECT_TRUE(applyValueFunction(valueEntry(9, Function::SetValue, 1.f), FunctionType::Value, value, {}));
            EXPECT_FLOAT_EQ(value, 1.f);
        }

        TEST(FalloutPerkFunctionTest, absolute_values)
        {
            ESM4::PerkEntry entry = valueEntry(9, Function::AbsoluteValue, 0.f);
            entry.mDataType = DataType::None;
            float value = -4.f;
            EXPECT_TRUE(applyValueFunction(entry, FunctionType::Value, value, {}));
            EXPECT_EQ(value, 4.f);
            entry.mFunction = static_cast<std::uint8_t>(Function::NegativeAbsoluteValue);
            EXPECT_TRUE(applyValueFunction(entry, FunctionType::Value, value, {}));
            EXPECT_EQ(value, -4.f);
        }

        TEST(FalloutPerkFunctionTest, range_and_actor_value_mult)
        {
            ESM4::PerkEntry range = valueEntry(9, Function::AddRangeToValue, 2.f);
            range.mDataType = DataType::TwoValues;
            range.mValue2 = 6.f;
            float value = 1.f;
            ValueInputs inputs;
            inputs.mRandom = [](float low, float high) { return (low + high) / 2.f; };
            inputs.mActorValue = [](int code) { return code == FalloutAV::Luck ? 7.9f : 0.f; };
            EXPECT_TRUE(applyValueFunction(range, FunctionType::Value, value, inputs));
            EXPECT_FLOAT_EQ(value, 5.f);

            ESM4::PerkEntry mult = valueEntry(9, Function::AddActorValueMult, 0.5f);
            mult.mDataType = DataType::TwoValues;
            mult.mValue2 = static_cast<float>(FalloutAV::Luck);
            EXPECT_TRUE(applyValueFunction(mult, FunctionType::Value, value, inputs));
            // The actor value is read as a whole number: 7 * 0.5.
            EXPECT_FLOAT_EQ(value, 8.5f);
        }

        TEST(FalloutPerkFunctionTest, mismatches_are_skipped)
        {
            float value = 3.f;
            // A value function on an activate entry point.
            EXPECT_FALSE(
                applyValueFunction(valueEntry(27, Function::AddValue, 1.f), FunctionType::Activate, value, {}));
            // Two values where one is read.
            ESM4::PerkEntry wrongData = valueEntry(9, Function::AddValue, 1.f);
            wrongData.mDataType = DataType::TwoValues;
            EXPECT_FALSE(applyValueFunction(wrongData, FunctionType::Value, value, {}));
            // No data at all.
            ESM4::PerkEntry noData = valueEntry(9, Function::AddValue, 1.f);
            noData.mDataType = DataType::None;
            EXPECT_FALSE(applyValueFunction(noData, FunctionType::Value, value, {}));
            // Not a value function.
            EXPECT_FALSE(
                applyValueFunction(valueEntry(9, Function::AddActivateChoice, 1.f), FunctionType::Value, value, {}));
            EXPECT_EQ(value, 3.f);
        }

        // ---- ranks and entries in effect

        TEST(FalloutPerkSetTest, only_the_held_ranks_entries_apply)
        {
            ESM4::Perk toughness = makePerk(0x31de0, 2, 6);
            toughness.mEntries
                = { valueEntry(56, Function::AddValue, 3.f, 0), valueEntry(56, Function::AddValue, 6.f, 1) };
            PerkSet set;
            EXPECT_EQ(set.getRank(toughness.mId), 0);

            RankChange first = set.setRank(toughness, 1);
            EXPECT_TRUE(first.mChanged);
            EXPECT_EQ(first.mApplied.size(), 1u);
            EXPECT_TRUE(first.mRemoved.empty());
            EXPECT_EQ(set.getRank(toughness.mId), 1);
            ASSERT_EQ(set.getEntries(56).size(), 1u);
            EXPECT_EQ(set.getEntries(56)[0].mEntry->mValue1, 3.f);

            RankChange second = set.setRank(toughness, 2);
            EXPECT_EQ(second.mOldRank, 1);
            ASSERT_EQ(second.mRemoved.size(), 1u);
            ASSERT_EQ(second.mApplied.size(), 1u);
            ASSERT_EQ(set.getEntries(56).size(), 1u);
            EXPECT_EQ(set.getEntries(56)[0].mEntry->mValue1, 6.f);

            EXPECT_FALSE(set.setRank(toughness, 2).mChanged);

            RankChange removed = set.remove(toughness);
            EXPECT_TRUE(removed.mChanged);
            EXPECT_EQ(removed.mRemoved.size(), 2u);
            EXPECT_TRUE(set.getEntries(56).empty());
            EXPECT_FALSE(set.holds(toughness.mId));
            EXPECT_FALSE(set.remove(toughness).mChanged);
        }

        TEST(FalloutPerkSetTest, rank_zero_is_held_but_applies_nothing)
        {
            ESM4::Perk perk = makePerk(0x10, 1);
            perk.mEntries = { valueEntry(9, Function::MultiplyValue, 1.1f) };
            PerkSet set;
            const RankChange change = set.setRank(perk, 0);
            EXPECT_TRUE(change.mChanged);
            EXPECT_TRUE(set.holds(perk.mId));
            EXPECT_EQ(set.getRank(perk.mId), 0);
            EXPECT_TRUE(set.getEntries(9).empty());
        }

        TEST(FalloutPerkSetTest, newest_perk_first_and_entries_by_priority)
        {
            ESM4::Perk a = makePerk(0x1, 1);
            a.mEntries = { valueEntry(9, Function::AddValue, 1.f, 0, 0) };
            ESM4::Perk b = makePerk(0x2, 1);
            b.mEntries = { valueEntry(9, Function::MultiplyValue, 2.f, 0, 5) };
            ESM4::Perk c = makePerk(0x3, 1);
            c.mEntries = { valueEntry(9, Function::AddValue, 10.f, 0, 0) };
            PerkSet set;
            set.setRank(a, 1);
            set.setRank(b, 1);
            set.setRank(c, 1);
            ASSERT_EQ(set.getHeld().size(), 3u);
            EXPECT_EQ(set.getHeld()[0].mPerk, &c);
            const auto entries = set.getEntries(9);
            ASSERT_EQ(entries.size(), 3u);
            EXPECT_EQ(entries[0].mPerk, &b); // priority 5
            EXPECT_EQ(entries[1].mPerk, &c); // equal to a, added later
            EXPECT_EQ(entries[2].mPerk, &a);

            // (x * 2) + 10 + 1, in that order.
            std::vector<EntryTrace> trace;
            const float value = evaluateValueEntryPoint(9, entries, 5.f, {}, {}, &trace);
            EXPECT_FLOAT_EQ(value, 21.f);
            ASSERT_EQ(trace.size(), 3u);
            EXPECT_FLOAT_EQ(trace[0].mAfter, 10.f);

            // An entry whose tabs do not hold is passed over.
            const float filtered = evaluateValueEntryPoint(
                9, entries, 5.f, [&](const ESM4::PerkEntry& entry) { return &entry != &b.mEntries[0]; }, {});
            EXPECT_FLOAT_EQ(filtered, 16.f);
            EXPECT_FLOAT_EQ(evaluateValueEntryPoint(99, entries, 5.f, {}, {}), 5.f);
        }

        // ---- eligibility

        EligibilityInputs inputsFor(int level, int rank, bool requirements, bool female = false)
        {
            EligibilityInputs inputs;
            inputs.mPlayerLevel = level;
            inputs.mRank = rank;
            inputs.mSexMatches = [female](const ESM4::Condition& c) { return (c.getInt(0) == 1) == female; };
            inputs.mItemHolds = inputs.mSexMatches;
            inputs.mRequirementsHold = [requirements](std::string* why) {
                if (!requirements && why != nullptr)
                    *why = "GetPermanentActorValue Endurance >= 5";
                return requirements;
            };
            return inputs;
        }

        TEST(FalloutPerkEligibilityTest, level_up_rules)
        {
            const Settings settings;
            ESM4::Perk toughness = makePerk(0x31de0, 2, 6);
            PerkStatus status = getPerkStatus(toughness, PerkMenu::LevelUp, inputsFor(6, 0, true), settings);
            EXPECT_TRUE(status.mListed);
            EXPECT_TRUE(status.mAvailable);
            EXPECT_TRUE(status.mWhyNot.empty());

            // Too low a level: listed, not available.
            status = getPerkStatus(toughness, PerkMenu::LevelUp, inputsFor(4, 0, true), settings);
            EXPECT_TRUE(status.mListed);
            EXPECT_FALSE(status.mAvailable);
            EXPECT_EQ(status.mWhyNot, "needs level 6");

            // Requirements false.
            status = getPerkStatus(toughness, PerkMenu::LevelUp, inputsFor(6, 0, false), settings);
            EXPECT_TRUE(status.mListed);
            EXPECT_FALSE(status.mAvailable);
            EXPECT_NE(status.mWhyNot.find("Endurance"), std::string::npos);

            // bHideUnavailablePerks hides it.
            Settings hide;
            hide.mHideUnavailablePerks = true;
            EXPECT_FALSE(getPerkStatus(toughness, PerkMenu::LevelUp, inputsFor(4, 0, true), hide).mListed);

            // Every rank held.
            EXPECT_FALSE(getPerkStatus(toughness, PerkMenu::LevelUp, inputsFor(10, 2, true), settings).mListed);

            // Level 0, a trait, not playable: never listed.
            ESM4::Perk challenge = makePerk(0x5, 1, 0);
            EXPECT_FALSE(getPerkStatus(challenge, PerkMenu::LevelUp, inputsFor(10, 0, true), settings).mListed);
            ESM4::Perk trait = makePerk(0x6, 1, 1);
            trait.mTrait = true;
            EXPECT_FALSE(getPerkStatus(trait, PerkMenu::LevelUp, inputsFor(10, 0, true), settings).mListed);
            EXPECT_TRUE(getPerkStatus(trait, PerkMenu::Trait, inputsFor(1, 0, true), settings).mListed);
            EXPECT_FALSE(getPerkStatus(toughness, PerkMenu::Trait, inputsFor(10, 0, true), settings).mListed);
            ESM4::Perk companion = makePerk(0x7, 1, 2);
            companion.mPlayable = false;
            EXPECT_FALSE(getPerkStatus(companion, PerkMenu::LevelUp, inputsFor(10, 0, true), settings).mListed);
        }

        TEST(FalloutPerkEligibilityTest, sex_requirements_take_the_perk_off_the_list)
        {
            const Settings settings;
            ESM4::Perk blackWidow = makePerk(0x94eb8, 1, 2);
            ESM4::Condition female;
            female.mFunction = 70;
            female.mParams = { 1, 0 };
            female.mValue = 1.f;
            blackWidow.mConditions = { female };
            EXPECT_TRUE(getPerkStatus(blackWidow, PerkMenu::LevelUp, inputsFor(2, 0, true, true), settings).mListed);
            const PerkStatus male = getPerkStatus(blackWidow, PerkMenu::LevelUp, inputsFor(2, 0, true), settings);
            EXPECT_FALSE(male.mListed);
            EXPECT_EQ(male.mWhyNot, "for the other sex");
        }

        // ---- levelling

        TEST(FalloutPerkLevellingTest, perks_every_other_level)
        {
            Settings settings;
            EXPECT_FALSE(isPerkLevel(3, settings));
            EXPECT_TRUE(isPerkLevel(4, settings));
            settings.mLevelsPerPerk = 0;
            EXPECT_FALSE(isPerkLevel(4, settings));
        }

        TEST(FalloutPerkLevellingTest, skill_points_from_intelligence)
        {
            const Settings settings;
            // 10 + floor(INT / 2), one more on even levels for odd INT.
            EXPECT_EQ(makeLevelUp(2, 5, settings).mSkillPoints, 13);
            EXPECT_EQ(makeLevelUp(3, 5, settings).mSkillPoints, 12);
            EXPECT_EQ(makeLevelUp(2, 6, settings).mSkillPoints, 13);
            EXPECT_EQ(makeLevelUp(2, 14, settings).mSkillPoints, 15); // held at 10
            EXPECT_TRUE(makeLevelUp(2, 5, settings).mPerkDue);
            EXPECT_FALSE(makeLevelUp(3, 5, settings).mPerkDue);
            // Educated: Adjust Gained Skill Points +2.
            EXPECT_EQ(makeLevelUp(3, 5, settings, [](float p) { return p + 2.f; }).mSkillPoints, 14);
        }

        TEST(FalloutPerkLevellingTest, experience_rounded_up_and_held_at_the_cap)
        {
            const auto swiftLearner = [](float xp) { return xp * 1.1f; };
            EXPECT_EQ(rewardedExperience(15, 0, 1, 30, 100000), 15);
            EXPECT_EQ(rewardedExperience(15, 0, 1, 30, 100000, swiftLearner), 17); // 16.5 up
            EXPECT_EQ(rewardedExperience(100, 99950, 29, 30, 100000), 50);
            EXPECT_EQ(rewardedExperience(100, 0, 30, 30, 100000), 0);
        }

        TEST(FalloutPerkLevellingTest, settings_from_the_game_files)
        {
            Settings settings;
            EXPECT_EQ(settings.load([](std::string_view name) -> std::optional<float> {
                if (name == "iTraitMenuMaxNumTraits")
                    return 2.f;
                return std::nullopt;
            }),
                1);
            EXPECT_EQ(settings.mMaxTraits, 2);
            EXPECT_EQ(settings.mLevelsPerPerk, 2);
        }

        // ---- tag skills

        TEST(FalloutPerkTagSkillsTest, four_slots)
        {
            TagSkills tags({ FalloutAV::Barter, FalloutAV::Strength, -1, FalloutAV::Speech });
            EXPECT_EQ(tags.count(), 2); // Strength is not a skill
            EXPECT_TRUE(tags.isTagged(FalloutAV::Speech));
            EXPECT_FALSE(tags.isTagged(-1));
            EXPECT_TRUE(tags.setSlot(1, FalloutAV::Lockpick));
            EXPECT_FALSE(tags.setSlot(4, FalloutAV::Lockpick));
            EXPECT_FALSE(tags.setSlot(0, FalloutAV::Strength));
            EXPECT_TRUE(tags.setSlot(0, -1));
            EXPECT_EQ(tags.count(), 2);
            EXPECT_TRUE(tags.setTagged(FalloutAV::Science, true));
            EXPECT_TRUE(tags.setTagged(FalloutAV::Repair, true));
            EXPECT_FALSE(tags.setTagged(FalloutAV::Sneak, true)); // full
            EXPECT_TRUE(tags.setTagged(FalloutAV::Speech, false));
            EXPECT_FALSE(tags.isTagged(FalloutAV::Speech));
            EXPECT_EQ(tags.count(), 3);
        }
    }
}
