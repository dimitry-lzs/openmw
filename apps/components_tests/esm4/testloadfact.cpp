#include <components/esm4/loadfact.hpp>
#include <components/esm4/loadrepu.hpp>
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
        // Shapes FalloutNV.esm uses (workspace tools/fnv-factions-census.py
        // --sizes): FACT is EDID FULL XNAM* DATA CNAM? (RNAM MNAM? FNAM? INAM?)*
        // WMI1?; REPU is EDID FULL ICON DATA.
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

        std::string relation(std::uint32_t other, std::int32_t modifier, std::uint32_t combat)
        {
            return bytes(other) + bytes(modifier) + bytes(combat);
        }

        std::string makeEsm(const char* type, const std::vector<Sub>& subs)
        {
            std::string out;
            auto recordHeader = [&](const char* name, std::uint32_t size) {
                out += std::string(name, 4);
                out += bytes(size);
                out += bytes(std::uint32_t(0)); // flags
                out += bytes(std::uint32_t(0x0001b2a4)); // FormId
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
            recordHeader(type, size);
            for (const Sub& sub : subs)
                subRecord(sub.mType, sub.mData);
            return out;
        }

        template <class Record>
        Record load(const char* type, const std::vector<Sub>& subs)
        {
            Reader reader(
                std::make_unique<std::istringstream>(makeEsm(type, subs)), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            reader.getRecordData();
            Record record;
            record.load(reader);
            return record;
        }

        TEST(ESM4FactionTest, reads_relations_flags_ranks_and_reputation)
        {
            const Faction faction = load<Faction>("FACT",
                {
                    { "EDID", zstring("NCRFactionNV") },
                    { "FULL", zstring("NCR") },
                    { "XNAM", relation(0x000f43dd, -50, 1) },
                    { "XNAM", relation(0x0001b2a4, 100, 3) },
                    { "DATA", bytes(std::uint32_t(0x101)) },
                    { "CNAM", bytes(1.f) },
                    { "RNAM", bytes(std::int32_t(0)) },
                    { "MNAM", zstring("Recruit") },
                    { "FNAM", zstring("Recruit (f)") },
                    { "RNAM", bytes(std::int32_t(1)) },
                    { "MNAM", zstring("Private") },
                    { "INAM", zstring("insignia.dds") },
                    { "WMI1", bytes(std::uint32_t(0x000f43de)) },
                });
            EXPECT_EQ(faction.mEditorId, "NCRFactionNV");
            EXPECT_EQ(faction.mFullName, "NCR");
            ASSERT_EQ(faction.mRelations.size(), 2u);
            EXPECT_EQ(faction.mRelations[0].mOther, ESM::FormId::fromUint32(0x000f43dd));
            EXPECT_EQ(faction.mRelations[0].mModifier, -50);
            EXPECT_EQ(faction.mRelations[0].mCombatReaction, 1u);
            EXPECT_EQ(faction.mRelations[1].mCombatReaction, 3u);
            EXPECT_EQ(faction.mFactionFlags, 0x101u);
            ASSERT_TRUE(faction.mCrimeGoldMultiplier.has_value());
            EXPECT_EQ(*faction.mCrimeGoldMultiplier, 1.f);
            ASSERT_EQ(faction.mRanks.size(), 2u);
            EXPECT_EQ(faction.mRanks[0].mMaleTitle, "Recruit");
            EXPECT_EQ(faction.mRanks[0].mFemaleTitle, "Recruit (f)");
            EXPECT_EQ(faction.mRanks[1].mNumber, 1);
            EXPECT_EQ(faction.mRanks[1].mMaleTitle, "Private");
            EXPECT_EQ(faction.mRanks[1].mInsignia, "insignia.dds");
            EXPECT_EQ(faction.mReputation, ESM::FormId::fromUint32(0x000f43de));
        }

        TEST(ESM4FactionTest, one_byte_data_of_old_records)
        {
            const Faction faction = load<Faction>("FACT", { { "EDID", zstring("Old") }, { "DATA", "\x03" } });
            EXPECT_EQ(faction.mFactionFlags, 3u);
            EXPECT_TRUE(faction.mRanks.empty());
            EXPECT_FALSE(faction.mReputation.isSet());
            EXPECT_FALSE(faction.mCrimeGoldMultiplier.has_value());
        }

        TEST(ESM4FactionTest, truncated_subrecords_are_skipped_and_the_rest_read)
        {
            const Faction faction = load<Faction>("FACT",
                {
                    { "EDID", zstring("Short") },
                    { "XNAM", std::string(8, '\x01') },
                    { "WMI1", std::string(2, '\x01') },
                    { "CNAM", std::string(1, '\x01') },
                    { "RNAM", std::string() },
                    { "DATA", std::string() },
                    { "XNAM", relation(0x00000005, 7, 2) },
                });
            ASSERT_EQ(faction.mRelations.size(), 1u);
            EXPECT_EQ(faction.mRelations[0].mModifier, 7);
            EXPECT_FALSE(faction.mReputation.isSet());
            EXPECT_FALSE(faction.mCrimeGoldMultiplier.has_value());
            ASSERT_EQ(faction.mRanks.size(), 1u);
            EXPECT_EQ(faction.mRanks[0].mNumber, 0);
            EXPECT_EQ(faction.mFactionFlags, 0u);
        }

        TEST(ESM4FactionTest, titles_before_any_rank_are_dropped)
        {
            const Faction faction = load<Faction>("FACT",
                { { "EDID", zstring("NoRank") }, { "MNAM", zstring("Orphan") }, { "DATA", bytes(std::uint32_t(0)) } });
            EXPECT_TRUE(faction.mRanks.empty());
        }

        TEST(ESM4FactionTest, empty_record)
        {
            const Faction faction = load<Faction>("FACT", {});
            EXPECT_TRUE(faction.mEditorId.empty());
            EXPECT_TRUE(faction.mRelations.empty());
        }

        TEST(ESM4ReputationTest, reads_name_icon_and_maximum)
        {
            const Reputation reputation = load<Reputation>("REPU",
                {
                    { "EDID", zstring("RepNVGoodsprings") },
                    { "FULL", zstring("Goodsprings") },
                    { "ICON", zstring("interface\\icons\\goodsprings.dds") },
                    { "DATA", bytes(15.f) },
                });
            EXPECT_EQ(reputation.mEditorId, "RepNVGoodsprings");
            EXPECT_EQ(reputation.mFullName, "Goodsprings");
            EXPECT_EQ(reputation.mIcon, "interface\\icons\\goodsprings.dds");
            EXPECT_EQ(reputation.mMaximum, 15.f);
        }

        TEST(ESM4ReputationTest, truncated_data_keeps_zero)
        {
            const Reputation reputation
                = load<Reputation>("REPU", { { "EDID", zstring("Bad") }, { "DATA", std::string(2, '\x7f') } });
            EXPECT_EQ(reputation.mMaximum, 0.f);
            EXPECT_EQ(reputation.mEditorId, "Bad");
        }
    }
}
