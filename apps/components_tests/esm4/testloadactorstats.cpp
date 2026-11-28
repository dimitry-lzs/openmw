// The FO3/FNV stat subrecords of NPC_, CREA and CLAS: whole, short and empty.
#include <components/esm4/actorstats.hpp>
#include <components/esm4/common.hpp>
#include <components/esm4/loadclas.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loadnpc.hpp>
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
        struct EsmBuilder
        {
            std::string mData;

            void append(const void* data, std::size_t size) { mData.append(static_cast<const char*>(data), size); }

            template <class T>
            void write(T value)
            {
                append(&value, sizeof(T));
            }

            void recordHeader(const char* type, std::uint32_t dataSize, std::uint32_t formId = 0)
            {
                append(type, 4);
                write(dataSize);
                write(std::uint32_t(0)); // flags
                write(formId);
                write(std::uint32_t(0)); // revision
                write(std::uint16_t(15)); // version
                write(std::uint16_t(0)); // unknown
            }

            void subRecord(const char* type, const std::vector<std::uint8_t>& data)
            {
                append(type, 4);
                write(static_cast<std::uint16_t>(data.size()));
                append(data.data(), data.size());
            }
        };

        using Subrecords = std::vector<std::pair<const char*, std::vector<std::uint8_t>>>;

        std::string makeEsm(const char* type, const Subrecords& subrecords)
        {
            EsmBuilder body;
            for (const auto& [name, data] : subrecords)
                body.subRecord(name, data);

            EsmBuilder esm;
            struct
            {
                float mVersion = 1.34f; // FNV
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            esm.recordHeader("TES4", 6 + sizeof(hedr));
            esm.append("HEDR", 4);
            esm.write(static_cast<std::uint16_t>(sizeof(hedr)));
            esm.append(&hedr, sizeof(hedr));
            esm.recordHeader(type, static_cast<std::uint32_t>(body.mData.size()), 0x1234);
            esm.mData += body.mData;
            return esm.mData;
        }

        template <class Record>
        Record load(const std::string& bytes)
        {
            Reader reader(std::make_unique<std::istringstream>(bytes), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            reader.getRecordData();
            Record record;
            record.load(reader);
            return record;
        }

        std::vector<std::uint8_t> bytes(std::initializer_list<int> values)
        {
            std::vector<std::uint8_t> result;
            for (int v : values)
                result.push_back(static_cast<std::uint8_t>(v));
            return result;
        }

        std::vector<std::uint8_t> edid(const char* name)
        {
            std::vector<std::uint8_t> result(name, name + std::strlen(name) + 1);
            return result;
        }

        // DocMitchell's ACBS: no flags, fatigue 50, level 1, calc 1..1, speed 100, karma 500
        std::vector<std::uint8_t> docAcbs()
        {
            std::vector<std::uint8_t> acbs(24, 0);
            const std::uint16_t fatigue = 50, level = 1, calcMin = 1, calcMax = 1, speed = 100;
            const float karma = 500.f;
            std::memcpy(&acbs[4], &fatigue, 2);
            std::memcpy(&acbs[8], &level, 2);
            std::memcpy(&acbs[10], &calcMin, 2);
            std::memcpy(&acbs[12], &calcMax, 2);
            std::memcpy(&acbs[14], &speed, 2);
            std::memcpy(&acbs[16], &karma, 4);
            return acbs;
        }

        TEST(Esm4LoadActorStatsTest, shouldReadAnNpcsStats)
        {
            const Npc npc = load<Npc>(makeEsm("NPC_",
                { { "EDID", edid("DocMitchell") }, { "ACBS", docAcbs() },
                    { "AIDT", bytes({ 0, 2, 50, 50, 0, 0, 0, 0, 0, 0, 0, 0, -1, 0, 1, 0, 0, 0, 0, 0 }) },
                    { "CNAM", bytes({ 0x79, 0x56, 0x01, 0x00 }) },
                    { "DATA", bytes({ 50, 0, 0, 0, 4, 6, 4, 6, 7, 5, 4 }) },
                    { "DNAM",
                        bytes({ 31, 12, 16, 16, 16, 33, 12, 18, 33, 14, 14, 16, 18, 12, 0, 0, 34, 0, 0, 0, 0, 0, 0, 0,
                            0, 0, 0, 0 }) } }));

            EXPECT_EQ(npc.mEditorId, "DocMitchell");
            ASSERT_TRUE(npc.mHasFo3Data);
            EXPECT_EQ(npc.mFo3Data.mBaseHealth, 50);
            EXPECT_EQ(npc.mFo3Data.mSpecial, (std::array<std::uint8_t, 7>{ 4, 6, 4, 6, 7, 5, 4 }));
            ASSERT_TRUE(npc.mHasFo3Skills);
            EXPECT_EQ(npc.mFo3Skills.mValues[5], 33); // Medicine
            EXPECT_EQ(npc.mFo3Skills.mOffsets[2], 34); // Energy Weapons
            ASSERT_TRUE(npc.mHasFo3AIData);
            EXPECT_EQ(npc.mFo3AIData.mConfidence, 2);
            EXPECT_EQ(npc.mFo3AIData.mEnergy, 50);
            EXPECT_EQ(npc.mFo3AIData.mTeaches, -1);
            EXPECT_EQ(npc.mFo3AIData.mAssistance, 1);
            EXPECT_EQ(npc.mClass, ESM::FormId::fromUint32(0x15679));
            EXPECT_EQ(npc.mBaseConfig.fo3.fatigue, 50);
            EXPECT_EQ(npc.mBaseConfig.fo3.levelOrMult, 1);
            EXPECT_EQ(npc.mBaseConfig.fo3.karma, 500.f);
        }

        TEST(Esm4LoadActorStatsTest, shouldFillWhatAShortSubrecordHoldsAndZeroTheRest)
        {
            const Npc npc = load<Npc>(makeEsm("NPC_",
                { { "DATA", bytes({ 70, 0, 0, 0, 6, 5 }) }, { "DNAM", bytes({ 12, 13, 14 }) },
                    { "AIDT", bytes({ 1, 2, 3, 4, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }) } }));
            ASSERT_TRUE(npc.mHasFo3Data);
            EXPECT_EQ(npc.mFo3Data.mBaseHealth, 70);
            EXPECT_EQ(npc.mFo3Data.mSpecial, (std::array<std::uint8_t, 7>{ 6, 5, 0, 0, 0, 0, 0 }));
            ASSERT_TRUE(npc.mHasFo3Skills);
            EXPECT_EQ(npc.mFo3Skills.mValues[2], 14);
            EXPECT_EQ(npc.mFo3Skills.mValues[3], 0);
            EXPECT_EQ(npc.mFo3Skills.mOffsets[0], 0);
            EXPECT_EQ(npc.mFo3AIData.mMood, 5);
        }

        TEST(Esm4LoadActorStatsTest, shouldTakeEmptyStatSubrecordsAsZero)
        {
            const Npc npc = load<Npc>(makeEsm("NPC_", { { "DATA", {} }, { "DNAM", {} } }));
            // An empty DATA is skipped as before; an empty DNAM is all zero.
            EXPECT_FALSE(npc.mHasFo3Data);
            ASSERT_TRUE(npc.mHasFo3Skills);
            EXPECT_EQ(npc.mFo3Skills.mValues, (std::array<std::uint8_t, 14>{}));
        }

        TEST(Esm4LoadActorStatsTest, shouldNotTakeATruncatedHealthForAValue)
        {
            const Fo3Stats::NpcData data = Fo3Stats::decodeNpcData(bytes({ 70, 0 }).data(), 2);
            EXPECT_EQ(data.mBaseHealth, 0);
            const Fo3Stats::NpcData nothing = Fo3Stats::decodeNpcData(nullptr, 0);
            EXPECT_EQ(nothing.mBaseHealth, 0);
            EXPECT_EQ(nothing.mSpecial, (std::array<std::uint8_t, 7>{}));
        }

        TEST(Esm4LoadActorStatsTest, shouldReadACreaturesStats)
        {
            // VSecuritronMk1TEMPLATE
            const Creature creature = load<Creature>(makeEsm("CREA",
                { { "DATA", bytes({ 6, 0x50, 0x32, 0x32, 0x78, 0, 0, 0, 0x14, 0, 8, 6, 6, 3, 8, 5, 5 }) },
                    { "CNAM", bytes({ 0xa7, 0xdf, 0x14, 0x00 }) },
                    { "AIDT", bytes({ 3, 4, 50, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1, 0, 2, 0, 0, 0, 0, 0 }) } }));
            ASSERT_TRUE(creature.mHasFo3Data);
            EXPECT_EQ(creature.mFo3Data.mType, 6);
            EXPECT_EQ(creature.mFo3Data.mCombatSkill, 80);
            EXPECT_EQ(creature.mFo3Data.mMagicSkill, 50);
            EXPECT_EQ(creature.mFo3Data.mStealthSkill, 50);
            EXPECT_EQ(creature.mFo3Data.mHealth, 120);
            EXPECT_EQ(creature.mFo3Data.mDamage, 20);
            EXPECT_EQ(creature.mFo3Data.mSpecial, (std::array<std::uint8_t, 7>{ 8, 6, 6, 3, 8, 5, 5 }));
            EXPECT_EQ(creature.mClass, ESM::FormId::fromUint32(0x14dfa7));
            ASSERT_TRUE(creature.mHasFo3AIData);
            EXPECT_EQ(creature.mFo3AIData.mAggression, 3);
            EXPECT_EQ(creature.mFo3AIData.mAssistance, 2);
        }

        TEST(Esm4LoadActorStatsTest, shouldReadAClass)
        {
            // WastelandAdventurer
            std::vector<std::uint8_t> data(28, 0);
            const std::int32_t tags[] = { 38, 41, 42, -1 };
            std::memcpy(data.data(), tags, sizeof(tags));
            data[20] = 0x7f;
            data[24] = 4;
            data[25] = 50;
            const Class cls = load<Class>(makeEsm("CLAS",
                { { "EDID", edid("WastelandAdventurer") }, { "DATA", data },
                    { "ATTR", bytes({ 6, 5, 4, 4, 4, 6, 4 }) } }));
            EXPECT_EQ(cls.mEditorId, "WastelandAdventurer");
            ASSERT_TRUE(cls.mHasFo3Data);
            EXPECT_EQ(cls.mFo3Data.mTagSkills, (std::array<std::int32_t, 4>{ 38, 41, 42, -1 }));
            EXPECT_EQ(cls.mFo3Data.mServices, 0x7fu);
            EXPECT_EQ(cls.mFo3Data.mTeaches, 4);
            EXPECT_EQ(cls.mFo3Data.mMaxTrainingLevel, 50);
            EXPECT_EQ(cls.mAttributeWeights, (std::array<std::uint8_t, 7>{ 6, 5, 4, 4, 4, 6, 4 }));
        }

        TEST(Esm4LoadActorStatsTest, shouldLeaveTheTagsOfAShortClassUnset)
        {
            std::vector<std::uint8_t> data(20, 0);
            const std::int32_t tags[] = { 32, 33, 34, 35 };
            std::memcpy(data.data(), tags, sizeof(tags));
            const Class cls = load<Class>(makeEsm("CLAS", { { "DATA", data }, { "ATTR", bytes({ 9, 9 }) } }));
            ASSERT_TRUE(cls.mHasFo3Data);
            EXPECT_EQ(cls.mFo3Data.mTagSkills[3], 35);
            EXPECT_EQ(cls.mFo3Data.mTeaches, -1);
            EXPECT_EQ(cls.mAttributeWeights, (std::array<std::uint8_t, 7>{ 9, 9, 0, 0, 0, 0, 0 }));

            const Fo3Stats::ClassData shortTags = Fo3Stats::decodeClassData(data.data(), 6);
            EXPECT_EQ(shortTags.mTagSkills, (std::array<std::int32_t, 4>{ 32, -1, -1, -1 }));
        }
    }
}
