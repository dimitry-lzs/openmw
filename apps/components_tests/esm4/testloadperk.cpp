#include <components/esm4/loadperk.hpp>
#include <components/esm4/reader.hpp>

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
        // Shapes FalloutNV.esm uses (workspace tools/fnv-perks-census.py):
        // EDID FULL DESC ICON CTDA* DATA (PRKE DATA (PRKC CTDA*)* EPFT EPFD?
        // EPF2? EPF3? SCxx* PRKF)*.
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

        std::string raw(std::initializer_list<int> values)
        {
            std::string out;
            for (int v : values)
                out += static_cast<char>(v);
            return out;
        }

        /// A 28-byte FNV CTDA: comparison in the top bits of the type byte.
        std::string condition(int comparison, float value, std::uint16_t function, std::uint32_t p1,
            std::uint32_t p2 = 0, bool orFlag = false)
        {
            std::string out;
            out += static_cast<char>((comparison << 5) | (orFlag ? 1 : 0));
            out += std::string(3, '\0');
            out += bytes(value);
            out += bytes(function);
            out += bytes(std::uint16_t(0));
            out += bytes(p1);
            out += bytes(p2);
            out += bytes(std::uint32_t(0)); // run on subject
            out += bytes(std::uint32_t(0));
            return out;
        }

        std::string makeEsm(const std::vector<Sub>& subs)
        {
            std::string out;
            auto recordHeader = [&](const char* name, std::uint32_t size) {
                out += std::string(name, 4);
                out += bytes(size);
                out += bytes(std::uint32_t(0)); // flags
                out += bytes(std::uint32_t(0x00031de0)); // FormId
                out += bytes(std::uint32_t(0)); // revision
                out += bytes(std::uint16_t(15)); // version
                out += bytes(std::uint16_t(0));
            };
            auto subRecord = [&](const std::string& name, const std::string& data) {
                out += name;
                out += bytes(static_cast<std::uint16_t>(data.size()));
                out += data;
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
            recordHeader("PERK", size);
            for (const Sub& sub : subs)
                subRecord(sub.mType, sub.mData);
            return out;
        }

        Perk load(const std::vector<Sub>& subs)
        {
            Reader reader(std::make_unique<std::istringstream>(makeEsm(subs)), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            reader.getRecordData();
            Perk perk;
            perk.load(reader);
            return perk;
        }

        // Toughness as FalloutNV.esm has it: END >= 5, two ranks, an Add Value
        // to Modify Damage Threshold (defender) per rank.
        std::vector<Sub> toughness()
        {
            return {
                { "EDID", zstring("Toughness") },
                { "FULL", zstring("Toughness") },
                { "DESC", zstring("+3 Damage Threshold") },
                { "ICON", zstring("perk_toughness.dds") },
                { "CTDA", condition(3, 5.f, 495, 7) },
                { "DATA", raw({ 0, 6, 2, 1, 0 }) },
                { "PRKE", raw({ 2, 0, 0 }) },
                { "DATA", raw({ 56, 2, 3 }) },
                { "EPFT", raw({ 1 }) },
                { "EPFD", bytes(3.f) },
                { "PRKF", "" },
                { "PRKE", raw({ 2, 1, 0 }) },
                { "DATA", raw({ 56, 2, 3 }) },
                { "EPFT", raw({ 1 }) },
                { "EPFD", bytes(6.f) },
                { "PRKF", "" },
            };
        }

        TEST(ESM4PerkTest, reads_flags_requirements_and_entry_points)
        {
            const Perk perk = load(toughness());
            EXPECT_FALSE(perk.mLoadFailed);
            EXPECT_EQ(perk.mEditorId, "Toughness");
            EXPECT_EQ(perk.mFullName, "Toughness");
            EXPECT_EQ(perk.mIcon, "perk_toughness.dds");
            EXPECT_FALSE(perk.mTrait);
            EXPECT_EQ(perk.mLevel, 6);
            EXPECT_EQ(perk.mRanks, 2);
            EXPECT_TRUE(perk.mPlayable);
            EXPECT_FALSE(perk.mHidden);
            ASSERT_EQ(perk.mConditions.size(), 1u);
            EXPECT_EQ(perk.mConditions[0].mFunction, 495);
            EXPECT_EQ(perk.mConditions[0].getInt(0), 7);
            EXPECT_EQ(perk.mConditions[0].mValue, 5.f);
            ASSERT_EQ(perk.mEntries.size(), 2u);
            const PerkEntry& first = perk.mEntries[0];
            EXPECT_EQ(first.mType, PerkEntry::Type::EntryPoint);
            EXPECT_EQ(first.mRank, 0);
            EXPECT_EQ(first.mEntryPoint, 56);
            EXPECT_EQ(first.mFunction, 2);
            EXPECT_EQ(first.mTabs.size(), 3u);
            EXPECT_EQ(first.mDataType, PerkEntry::DataType::OneValue);
            EXPECT_EQ(first.mValue1, 3.f);
            EXPECT_EQ(perk.mEntries[1].mRank, 1);
            EXPECT_EQ(perk.mEntries[1].mValue1, 6.f);
        }

        TEST(ESM4PerkTest, sorts_entries_by_rank_then_priority_then_type)
        {
            const Perk perk = load({
                { "EDID", zstring("Sorted") },
                { "DATA", raw({ 0, 2, 2, 1, 0 }) },
                { "PRKE", raw({ 2, 1, 0 }) },
                { "DATA", raw({ 9, 3, 1 }) },
                { "PRKF", "" },
                { "PRKE", raw({ 1, 0, 5 }) },
                { "DATA", bytes(std::uint32_t(0x1000)) },
                { "PRKF", "" },
                { "PRKE", raw({ 0, 0, 5 }) },
                { "DATA", bytes(std::uint32_t(0x38b2)) + raw({ 101, 0, 0, 0 }) },
                { "PRKF", "" },
                { "PRKE", raw({ 2, 0, 9 }) },
                { "DATA", raw({ 9, 3, 1 }) },
                { "PRKF", "" },
            });
            ASSERT_EQ(perk.mEntries.size(), 4u);
            // Rank 0 first; among them priority 9, then the two of priority 5 by type.
            EXPECT_EQ(perk.mEntries[0].mPriority, 9);
            EXPECT_EQ(perk.mEntries[1].mType, PerkEntry::Type::Quest);
            EXPECT_EQ(perk.mEntries[1].mQuest, ESM::FormId::fromUint32(0x38b2));
            EXPECT_EQ(perk.mEntries[1].mStage, 101);
            EXPECT_EQ(perk.mEntries[2].mType, PerkEntry::Type::Ability);
            EXPECT_EQ(perk.mEntries[2].mAbility, ESM::FormId::fromUint32(0x1000));
            EXPECT_EQ(perk.mEntries[3].mRank, 1);
        }

        TEST(ESM4PerkTest, equal_entries_keep_the_later_one_first)
        {
            std::vector<PerkEntry> entries;
            PerkEntry a;
            a.mType = PerkEntry::Type::EntryPoint;
            a.mValue1 = 1.f;
            PerkEntry b = a;
            b.mValue1 = 2.f;
            insertPerkEntry(entries, a);
            insertPerkEntry(entries, b);
            ASSERT_EQ(entries.size(), 2u);
            EXPECT_EQ(entries[0].mValue1, 2.f);
        }

        TEST(ESM4PerkTest, reads_tab_conditions_into_their_tabs)
        {
            const Perk perk = load({
                { "EDID", zstring("BlackWidow") },
                { "CTDA", condition(0, 1.f, 70, 1) },
                { "DATA", raw({ 0, 2, 1, 1, 0 }) },
                { "PRKE", raw({ 2, 0, 0 }) },
                { "DATA", raw({ 0, 3, 3 }) },
                { "PRKC", raw({ 2 }) },
                { "CTDA", condition(0, 1.f, 70, 0) },
                { "PRKC", raw({ 0 }) },
                { "CTDA", condition(0, 1.f, 72, 0x14) },
                { "CTDA", condition(0, 1.f, 72, 0x15, 0, true) },
                { "EPFT", raw({ 1 }) },
                { "EPFD", bytes(1.1f) },
                { "PRKF", "" },
            });
            ASSERT_EQ(perk.mEntries.size(), 1u);
            const PerkEntry& entry = perk.mEntries[0];
            ASSERT_EQ(entry.mTabs.size(), 3u);
            EXPECT_EQ(entry.mTabs[0].size(), 2u);
            EXPECT_TRUE(entry.mTabs[1].empty());
            ASSERT_EQ(entry.mTabs[2].size(), 1u);
            EXPECT_EQ(entry.mTabs[2][0].mFunction, 70);
            EXPECT_TRUE(entry.mTabs[0][1].isOr());
            EXPECT_FLOAT_EQ(entry.mValue1, 1.1f);
        }

        TEST(ESM4PerkTest, reads_activate_choices)
        {
            const Perk perk = load({
                { "EDID", zstring("Chooser") },
                { "DATA", raw({ 0, 0, 1, 0, 1 }) },
                { "PRKE", raw({ 2, 0, 0 }) },
                { "DATA", raw({ 27, 9, 2 }) },
                { "EPFT", raw({ 4 }) },
                { "EPF2", zstring("Take the wire") },
                { "EPF3", bytes(std::uint16_t(2)) },
                { "SCTX", "player.additem Wire 1" },
                { "PRKF", "" },
            });
            ASSERT_EQ(perk.mEntries.size(), 1u);
            EXPECT_TRUE(perk.mHidden);
            EXPECT_FALSE(perk.mPlayable);
            const PerkEntry& entry = perk.mEntries[0];
            EXPECT_EQ(entry.mDataType, PerkEntry::DataType::ActivateChoice);
            EXPECT_EQ(entry.mChoiceLabel, "Take the wire");
            EXPECT_EQ(entry.mChoiceFlags, 2);
            EXPECT_EQ(entry.mScript.scriptSource, "player.additem Wire 1");
        }

        TEST(ESM4PerkTest, reads_two_values)
        {
            const Perk perk = load({
                { "EDID", zstring("Ranged") },
                { "DATA", raw({ 0, 2, 1, 1, 0 }) },
                { "PRKE", raw({ 2, 0, 0 }) },
                { "DATA", raw({ 9, 4, 1 }) },
                { "EPFT", raw({ 2 }) },
                { "EPFD", bytes(2.f) + bytes(5.f) },
                { "PRKF", "" },
            });
            ASSERT_EQ(perk.mEntries.size(), 1u);
            EXPECT_EQ(perk.mEntries[0].mValue1, 2.f);
            EXPECT_EQ(perk.mEntries[0].mValue2, 5.f);
        }

        TEST(ESM4PerkTest, a_perk_without_entries)
        {
            const Perk perk = load({
                { "EDID", zstring("WaterChallengePerk") },
                { "FULL", zstring("Camel of the Mojave") },
                { "DATA", raw({ 0, 0, 1, 0, 0 }) },
            });
            EXPECT_FALSE(perk.mLoadFailed);
            EXPECT_TRUE(perk.mEntries.empty());
            EXPECT_EQ(perk.mFullName, "Camel of the Mojave");
            EXPECT_FALSE(perk.mPlayable);
        }

        TEST(ESM4PerkTest, short_data_keeps_the_defaults_after_it)
        {
            const Perk three = load({ { "EDID", zstring("Three") }, { "DATA", raw({ 1, 0, 1 }) } });
            EXPECT_TRUE(three.mTrait);
            EXPECT_TRUE(three.mPlayable);
            EXPECT_FALSE(three.mHidden);
            const Perk four = load({ { "EDID", zstring("Four") }, { "DATA", raw({ 1, 0, 1, 0 }) } });
            EXPECT_FALSE(four.mPlayable);
            EXPECT_FALSE(four.mHidden);
        }

        TEST(ESM4PerkTest, a_record_with_nothing_but_its_editor_id)
        {
            const Perk perk = load({ { "EDID", zstring("Empty") } });
            EXPECT_FALSE(perk.mLoadFailed);
            EXPECT_EQ(perk.mRanks, 1);
            EXPECT_EQ(perk.mLevel, 0);
            EXPECT_TRUE(perk.mPlayable);
        }

        TEST(ESM4PerkTest, malformed_data_stops_the_record_where_the_game_does)
        {
            // A 2-byte DATA is not one the game reads.
            const Perk badData
                = load({ { "EDID", zstring("Bad") }, { "DATA", raw({ 1, 2 }) }, { "FULL", zstring("Never read") } });
            EXPECT_TRUE(badData.mLoadFailed);
            EXPECT_EQ(badData.mEditorId, "Bad");
            EXPECT_TRUE(badData.mFullName.empty());

            // An entry of an unknown type ends it; the entries before stay.
            std::vector<Sub> subs = toughness();
            subs.insert(subs.begin() + 11, { "PRKE", raw({ 7, 0, 0 }) });
            const Perk badEntry = load(subs);
            EXPECT_TRUE(badEntry.mLoadFailed);
            EXPECT_EQ(badEntry.mEntries.size(), 1u);

            // Function data before its type.
            const Perk badEpfd = load({
                { "EDID", zstring("NoType") },
                { "DATA", raw({ 0, 2, 1, 1, 0 }) },
                { "PRKE", raw({ 2, 0, 0 }) },
                { "DATA", raw({ 9, 3, 1 }) },
                { "EPFD", bytes(1.f) },
                { "PRKF", "" },
            });
            EXPECT_TRUE(badEpfd.mLoadFailed);
            EXPECT_TRUE(badEpfd.mEntries.empty());
        }

        TEST(ESM4PerkTest, an_entry_left_open_at_the_end_is_kept)
        {
            const Perk perk = load({
                { "EDID", zstring("Open") },
                { "DATA", raw({ 0, 2, 1, 1, 0 }) },
                { "PRKE", raw({ 1, 0, 0 }) },
                { "DATA", bytes(std::uint32_t(0x2000)) },
            });
            ASSERT_EQ(perk.mEntries.size(), 1u);
            EXPECT_EQ(perk.mEntries[0].mAbility, ESM::FormId::fromUint32(0x2000));
        }

        TEST(ESM4PerkTest, a_tab_past_the_count_is_dropped)
        {
            const Perk perk = load({
                { "EDID", zstring("Tabs") },
                { "DATA", raw({ 0, 2, 1, 1, 0 }) },
                { "PRKE", raw({ 2, 0, 0 }) },
                { "DATA", raw({ 9, 3, 1 }) },
                { "PRKC", raw({ 4 }) },
                { "CTDA", condition(0, 1.f, 70, 0) },
                { "EPFT", raw({ 1 }) },
                { "EPFD", bytes(1.1f) },
                { "PRKF", "" },
            });
            EXPECT_FALSE(perk.mLoadFailed);
            ASSERT_EQ(perk.mEntries.size(), 1u);
            ASSERT_EQ(perk.mEntries[0].mTabs.size(), 1u);
            EXPECT_TRUE(perk.mEntries[0].mTabs[0].empty());
        }
    }
}
