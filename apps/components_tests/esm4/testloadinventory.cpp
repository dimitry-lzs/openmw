// The inventory subrecords of FO3/FNV records: CNTO with the COED after it (NPC_, CREA, CONT),
// LVLO with its COED and LVLG (LVLI), and the armour and weapon fields the inventory reads.
// Layouts checked against FalloutNV.esm with the workspace's tools/fnv-inventory-census.py
// --records: every CNTO is 8 bytes, every LVLO and COED 12, LVLG 4.
#include <components/esm4/loadarmo.hpp>
#include <components/esm4/loadcont.hpp>
#include <components/esm4/loadlvli.hpp>
#include <components/esm4/loadweap.hpp>
#include <components/esm4/reader.hpp>
#include <components/esm4/readerutils.hpp>
#include <components/files/openfile.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace ESM4
{
    namespace
    {
        struct Builder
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

            void sub(const char* type, const std::string& data)
            {
                append(type, 4);
                write(static_cast<std::uint16_t>(data.size()));
                append(data.data(), data.size());
            }
        };

        template <class... T>
        std::string bytes(T... values)
        {
            std::string out;
            (out.append(reinterpret_cast<const char*>(&values), sizeof(values)), ...);
            return out;
        }

        std::string cnto(std::uint32_t item, std::int32_t count)
        {
            return bytes(item, count);
        }

        std::string coed(std::uint32_t owner, std::uint32_t globalOrRank, float condition)
        {
            return bytes(owner, globalOrRank, condition);
        }

        std::string lvlo(std::int16_t level, std::uint32_t item, std::int16_t count)
        {
            return bytes(level, std::uint16_t(0), item, count, std::uint16_t(0));
        }

        std::string esm(const char* type, const Builder& body, std::uint32_t formId = 0x1234)
        {
            Builder out;
            struct
            {
                float mVersion = 1.34f; // FNV
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            out.recordHeader("TES4", 6 + sizeof(hedr));
            out.sub("HEDR", std::string(reinterpret_cast<const char*>(&hedr), sizeof(hedr)));
            out.recordHeader(type, static_cast<std::uint32_t>(body.mData.size()), formId);
            out.mData += body.mData;
            return out.mData;
        }

        template <class Record>
        Record load(const std::string& data)
        {
            Reader reader(std::make_unique<std::istringstream>(data), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            reader.getRecordData();
            Record record;
            record.load(reader);
            return record;
        }

        TEST(Esm4LoadInventoryTest, containerCoedShouldBelongToTheCntoBeforeIt)
        {
            Builder body;
            body.sub("EDID", std::string("Box\0", 4));
            body.sub("CNTO", cnto(0x100, 2));
            body.sub("CNTO", cnto(0x101, 1));
            body.sub("COED", coed(0x200, 3, 0.45f));
            body.sub("CNTO", cnto(0x102, 5));
            const Container box = load<Container>(esm("CONT", body));

            ASSERT_EQ(box.mInventory.size(), 3u);
            ASSERT_EQ(box.mInventoryData.size(), 3u);
            EXPECT_TRUE(box.mInventoryData[0].isDefault());
            EXPECT_EQ(box.mInventoryData[1].mOwner, ESM::FormId::fromUint32(0x200));
            EXPECT_EQ(box.mInventoryData[1].mGlobalOrRank, 3u);
            EXPECT_FLOAT_EQ(box.mInventoryData[1].mCondition, 0.45f);
            EXPECT_TRUE(box.mInventoryData[2].isDefault());
        }

        TEST(Esm4LoadInventoryTest, coedWithNoCntoBeforeItShouldBeSkipped)
        {
            Builder body;
            body.sub("COED", coed(0x200, 0, 0.5f));
            body.sub("CNTO", cnto(0x100, 1));
            const Container box = load<Container>(esm("CONT", body));

            ASSERT_EQ(box.mInventoryData.size(), 1u);
            EXPECT_TRUE(box.mInventoryData[0].isDefault());
        }

        TEST(Esm4LoadInventoryTest, truncatedCoedShouldBeSkipped)
        {
            Builder body;
            body.sub("CNTO", cnto(0x100, 1));
            body.sub("COED", coed(0x200, 0, 0.5f).substr(0, 8));
            body.sub("CNTO", cnto(0x101, 1));
            const Container box = load<Container>(esm("CONT", body));

            ASSERT_EQ(box.mInventory.size(), 2u);
            EXPECT_TRUE(box.mInventoryData[0].isDefault());
            EXPECT_EQ(box.mInventory[1].item, 0x101u);
        }

        TEST(Esm4LoadInventoryTest, levelledEntriesShouldCarryTheirCoedAndTheListItsGlobal)
        {
            Builder body;
            body.sub("EDID", std::string("List\0", 5));
            body.sub("LVLD", std::string(1, '\x19'));
            body.sub("LVLF", std::string(1, '\x03'));
            body.sub("LVLG", bytes(std::uint32_t(0x300)));
            body.sub("LVLO", lvlo(1, 0x100, 1));
            body.sub("COED", coed(0, 0, 0.35f));
            body.sub("LVLO", lvlo(5, 0x101, 2));
            const LevelledItem list = load<LevelledItem>(esm("LVLI", body));

            ASSERT_EQ(list.mLvlObject.size(), 2u);
            ASSERT_EQ(list.mLvlObjectData.size(), 2u);
            EXPECT_FLOAT_EQ(list.mLvlObjectData[0].mCondition, 0.35f);
            EXPECT_TRUE(list.mLvlObjectData[1].isDefault());
            EXPECT_EQ(list.mChanceNoneGlobal, ESM::FormId::fromUint32(0x300));
            EXPECT_EQ(list.chanceNone(), 25);
            EXPECT_TRUE(list.calcAllLvlLessThanPlayer());
            EXPECT_TRUE(list.calcEachItemInCount());
            EXPECT_FALSE(list.useAll());
        }

        TEST(Esm4LoadInventoryTest, listWithoutFlagsOrGlobalShouldStartCleared)
        {
            Builder body;
            body.sub("LVLD", std::string(1, '\0'));
            const LevelledItem list = load<LevelledItem>(esm("LVLI", body));

            EXPECT_FALSE(list.mHasLvlItemFlags);
            EXPECT_TRUE(list.mChanceNoneGlobal.isZeroOrUnset());
            EXPECT_TRUE(list.mLvlObject.empty());
        }

        TEST(Esm4LoadInventoryTest, armorShouldReadTheFalloutNewVegasThreshold)
        {
            Builder body;
            body.sub("DNAM", bytes(std::int16_t(0), std::uint16_t(0), 10.f, std::uint32_t(0)));
            const Armor armor = load<Armor>(esm("ARMO", body));
            EXPECT_FLOAT_EQ(armor.mDamageThreshold, 10.f);
            EXPECT_EQ(armor.mArmorRating, 0);
        }

        TEST(Esm4LoadInventoryTest, armorShouldSkipADnamOfAnotherSize)
        {
            Builder body;
            body.sub("DNAM", std::string(6, '\x7f'));
            body.sub("EDID", std::string("After\0", 6));
            const Armor armor = load<Armor>(esm("ARMO", body));
            EXPECT_FLOAT_EQ(armor.mDamageThreshold, 0.f);
            EXPECT_EQ(armor.mEditorId, "After");
        }

        TEST(Esm4LoadInventoryTest, weaponShouldReadItsAnimationTypeAndAmmunition)
        {
            Builder body;
            std::string dnam = bytes(std::uint32_t(3));
            dnam.append(200, '\0');
            body.sub("DNAM", dnam);
            body.sub("NAM0", bytes(std::uint32_t(0x1537e7)));
            body.sub("EDID", std::string("Gun\0", 4));
            const Weapon weapon = load<Weapon>(esm("WEAP", body));
            EXPECT_EQ(weapon.mAnimationType, 3u);
            EXPECT_EQ(weapon.mAmmo, ESM::FormId::fromUint32(0x1537e7));
            EXPECT_EQ(weapon.mEditorId, "Gun");
        }

        std::filesystem::path corpusPath()
        {
            const char* dir = std::getenv("OPENFALLOUT_DATA_DIR");
            return dir == nullptr ? std::filesystem::path() : std::filesystem::path(dir) / "FalloutNV.esm";
        }

        // The counts tools/fnv-inventory-census.py --records prints for FalloutNV.esm.
        TEST(Esm4LoadInventoryTest, corpusShouldGiveTheCensusCounts)
        {
            const std::filesystem::path path = corpusPath();
            if (path.empty() || !std::filesystem::exists(path))
                GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

            std::size_t lists = 0, entries = 0, entryCoed = 0, listsWithCoed = 0, globals = 0;
            std::size_t containerCoed = 0;
            Reader reader(Files::openBinaryInputFileStream(path), path, nullptr, nullptr);
            ReaderUtils::readAll(
                reader,
                [&](Reader& r) {
                    const std::uint32_t type = r.hdr().record.typeId;
                    if (type == REC_LVLI)
                    {
                        r.getRecordData();
                        LevelledItem list;
                        list.load(r);
                        ++lists;
                        entries += list.mLvlObject.size();
                        EXPECT_EQ(list.mLvlObject.size(), list.mLvlObjectData.size());
                        std::size_t withCoed = 0;
                        for (const ItemStackData& data : list.mLvlObjectData)
                            withCoed += data.mCondition != 1.f || !data.mOwner.isZeroOrUnset();
                        entryCoed += withCoed;
                        listsWithCoed += withCoed > 0;
                        globals += !list.mChanceNoneGlobal.isZeroOrUnset();
                        return true;
                    }
                    if (type == REC_CONT)
                    {
                        r.getRecordData();
                        Container box;
                        box.load(r);
                        EXPECT_EQ(box.mInventory.size(), box.mInventoryData.size());
                        for (const ItemStackData& data : box.mInventoryData)
                            containerCoed += !data.isDefault();
                        return true;
                    }
                    return false;
                },
                [](Reader&) {});

            EXPECT_EQ(lists, 2738u);
            EXPECT_EQ(entries, 13319u);
            EXPECT_EQ(globals, 37u);
            // 1926 COED follow an LVLO; those that say nothing (no owner, full health) do not count
            EXPECT_LE(entryCoed, 1926u);
            EXPECT_GT(entryCoed, 1500u);
            EXPECT_LE(listsWithCoed, 437u);
            EXPECT_LE(containerCoed, 94u);
            EXPECT_GT(containerCoed, 0u);
        }
    }
}
