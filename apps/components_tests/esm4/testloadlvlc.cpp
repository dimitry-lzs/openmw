#include <components/esm4/common.hpp>
#include <components/esm4/loadlvlc.hpp>
#include <components/esm4/reader.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace ESM4
{
    namespace
    {
        // Byte builder for a minimal FNV-style (24-byte record header) ESM4 stream.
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

            void subRecord(const char* type, const void* data, std::uint16_t size)
            {
                append(type, 4);
                write(size);
                append(data, size);
            }
        };

        struct Entry
        {
            std::int16_t mLevel;
            std::uint32_t mItem;
        };

        /// @param flags No LVLF subrecord at all when unset (as in Oblivion's files).
        /// @param entrySize 12 for a well-formed LVLO.
        std::string makeListEsm(std::uint8_t chanceNone, std::optional<std::uint8_t> flags,
            const std::vector<Entry>& entries, std::uint16_t entrySize = 12)
        {
            EsmBuilder body;
            const char edid[] = "TestList";
            body.subRecord("EDID", edid, sizeof(edid));
            body.subRecord("LVLD", &chanceNone, 1);
            if (flags.has_value())
                body.subRecord("LVLF", &*flags, 1);
            for (const Entry& entry : entries)
            {
                unsigned char lvlo[12] = {}; // level i2, unused u2, item u4, count i2, unused u2
                std::memcpy(lvlo, &entry.mLevel, 2);
                std::memcpy(lvlo + 4, &entry.mItem, 4);
                const std::int16_t count = 1;
                std::memcpy(lvlo + 8, &count, 2);
                body.subRecord("LVLO", lvlo, entrySize);
            }

            EsmBuilder esm;
            struct
            {
                float mVersion = 1.34f; // FNV
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            esm.recordHeader("TES4", 6 + sizeof(hedr));
            esm.subRecord("HEDR", &hedr, sizeof(hedr));
            esm.recordHeader("LVLC", static_cast<std::uint32_t>(body.mData.size()), 0x1234);
            esm.mData += body.mData;
            return esm.mData;
        }

        LevelledCreature loadList(const std::string& bytes)
        {
            Reader reader(std::make_unique<std::istringstream>(bytes), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            EXPECT_EQ(reader.hdr().record.typeId, REC_LVLC);
            reader.getRecordData();
            LevelledCreature list;
            list.load(reader);
            return list;
        }

        TEST(Esm4LoadLvlcTest, shouldReadEntriesAndChanceOfNothing)
        {
            const LevelledCreature list = loadList(makeListEsm(25, 0, { { 1, 0x10 }, { 4, 0x11 } }));

            EXPECT_EQ(list.mEditorId, "TestList");
            ASSERT_EQ(list.mLvlObject.size(), 2u);
            EXPECT_EQ(list.mLvlObject[0].level, 1);
            EXPECT_EQ(list.mLvlObject[0].item, 0x10u);
            EXPECT_EQ(list.mLvlObject[1].level, 4);
            EXPECT_EQ(list.mLvlObject[1].item, 0x11u);
            EXPECT_EQ(list.chanceNone(), 25);
        }

        TEST(Esm4LoadLvlcTest, shouldTakeAllLevelsFromTheFlagsSubrecord)
        {
            EXPECT_TRUE(loadList(makeListEsm(0, 0x01, { { 1, 0x10 } })).calcAllLvlLessThanPlayer());
            EXPECT_FALSE(loadList(makeListEsm(0, 0x02, { { 1, 0x10 } })).calcAllLvlLessThanPlayer());
            EXPECT_TRUE(loadList(makeListEsm(0, 0x02, { { 1, 0x10 } })).calcEachItemInCount());
        }

        TEST(Esm4LoadLvlcTest, shouldNotReadFlagsOutOfTheChanceWhenAFlagsSubrecordIsThere)
        {
            // Regression: the loader never recorded that it had seen LVLF, so the flag accessors
            // fell back to the Oblivion layout, where bit 7 of the chance is the "all levels" flag.
            const LevelledCreature list = loadList(makeListEsm(0x85, 0x00, { { 1, 0x10 } }));

            EXPECT_FALSE(list.calcAllLvlLessThanPlayer());
            EXPECT_EQ(static_cast<std::uint8_t>(list.chanceNone()), 0x85);
        }

        TEST(Esm4LoadLvlcTest, shouldFallBackToTheChanceBitWithoutAFlagsSubrecord)
        {
            const LevelledCreature list = loadList(makeListEsm(0x85, std::nullopt, { { 1, 0x10 } }));

            EXPECT_TRUE(list.calcAllLvlLessThanPlayer());
            EXPECT_EQ(list.chanceNone(), 5);
        }

        TEST(Esm4LoadLvlcTest, shouldLoadAListWithoutEntries)
        {
            const LevelledCreature list = loadList(makeListEsm(0, 0, {}));

            EXPECT_TRUE(list.mLvlObject.empty());
        }

        TEST(Esm4LoadLvlcTest, shouldRejectAnEntryOfTheWrongSize)
        {
            EXPECT_THROW(loadList(makeListEsm(0, 0, { { 1, 0x10 } }, 5)), std::runtime_error);
        }

        TEST(Esm4LoadLvlcTest, shouldDropTheShortEntryLayoutRatherThanHalfReadIt)
        {
            // One Oblivion list ships an 8-byte entry; the loader reads past it without keeping it.
            const LevelledCreature list = loadList(makeListEsm(0, 0, { { 1, 0x10 } }, 8));

            EXPECT_TRUE(list.mLvlObject.empty());
        }
    }
}
