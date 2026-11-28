#include <components/esm4/common.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/esm4/reader.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <memory>
#include <sstream>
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

            void append(const void* data, std::size_t size)
            {
                mData.append(static_cast<const char*>(data), size);
            }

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

        std::string makePackEsm(std::uint8_t packageType, std::int32_t radius, std::uint16_t behaviorFlags = 0,
            std::uint16_t typeSpecificFlags = 0)
        {
            EsmBuilder esm;

            struct
            {
                float mVersion = 1.34f; // FNV
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            esm.recordHeader("TES4", 6 + sizeof(hedr));
            esm.subRecord("HEDR", &hedr, sizeof(hedr));

            const char edid[] = "TestPackage";
            // flags u4, type u1, pad u1, fallout behavior flags u2, type-specific flags u2, pad u2;
            // the pad bytes carry uninitialized GECK memory in real files (0xCD fill observed)
            unsigned char pkdt[12] = {};
            pkdt[4] = packageType;
            pkdt[5] = 0xCD;
            std::memcpy(pkdt + 6, &behaviorFlags, 2);
            std::memcpy(pkdt + 8, &typeSpecificFlags, 2);
            pkdt[10] = 0xCD;
            pkdt[11] = 0xCD;
            unsigned char pldt[12] = {}; // type i4, location u4, radius i4
            const std::int32_t locationType = 3; // editor location
            std::memcpy(pldt, &locationType, 4);
            std::memcpy(pldt + 8, &radius, 4);
            unsigned char ptdt[12] = {}; // type i4, target u4, distance i4
            const std::int32_t targetType = 2; // object type, not a FormId
            const std::uint32_t targetValue = 0x18; // an object-type enum value
            const std::int32_t targetDistance = 500;
            std::memcpy(ptdt, &targetType, 4);
            std::memcpy(ptdt + 4, &targetValue, 4);
            std::memcpy(ptdt + 8, &targetDistance, 4);

            const std::uint32_t packDataSize
                = (6 + sizeof(edid)) + (6 + sizeof(pkdt)) + (6 + sizeof(pldt)) + (6 + sizeof(ptdt));
            esm.recordHeader("PACK", packDataSize, 0x1234);
            esm.subRecord("EDID", edid, sizeof(edid));
            esm.subRecord("PKDT", pkdt, sizeof(pkdt));
            esm.subRecord("PLDT", pldt, sizeof(pldt));
            esm.subRecord("PTDT", ptdt, sizeof(ptdt));

            return esm.mData;
        }

        AIPackage loadPack(const std::string& bytes)
        {
            Reader reader(std::make_unique<std::istringstream>(bytes), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            EXPECT_EQ(reader.hdr().record.typeId, REC_PACK);
            reader.getRecordData();
            AIPackage pack;
            pack.load(reader);
            return pack;
        }

        TEST(Esm4LoadPackTest, shouldReadFnvTwelveBytePkdtType)
        {
            const AIPackage pack = loadPack(makePackEsm(AIPackage::Type_Sandbox, 768));
            EXPECT_EQ(pack.mEditorId, "TestPackage");
            EXPECT_EQ(pack.mData.type, AIPackage::Type_Sandbox);
            EXPECT_EQ(pack.mLocation.type, 3);
            EXPECT_EQ(pack.mLocation.radius, 768);
        }

        TEST(Esm4LoadPackTest, shouldReadFnvWanderType)
        {
            const AIPackage pack = loadPack(makePackEsm(AIPackage::Type_Wander, 128));
            EXPECT_EQ(pack.mData.type, AIPackage::Type_Wander);
            EXPECT_EQ(pack.mLocation.radius, 128);
        }

        TEST(Esm4LoadPackTest, shouldReadFnvBehaviorFlagsDespitePadJunk)
        {
            const AIPackage pack = loadPack(makePackEsm(AIPackage::Type_Sandbox, 1024, 0x0020,
                AIPackage::Sandbox_NoSleeping | AIPackage::Sandbox_NoWandering));
            EXPECT_EQ(pack.mFalloutBehaviorFlags, 0x0020);
            EXPECT_EQ(pack.mTypeSpecificFlags, AIPackage::Sandbox_NoSleeping | AIPackage::Sandbox_NoWandering);
            // the 0xCD junk in the pad bytes must not leak into any field or
            // desync the stream: the following PLDT still parses
            EXPECT_EQ(pack.mLocation.radius, 1024);
        }

        TEST(Esm4LoadPackTest, shouldKeepObjectTypeTargetRaw)
        {
            // PTDT type 2 targets are object-type enums, not FormIds, and must
            // not be run through adjustFormId (regression: the check used to
            // read mLocation.type instead of mTarget.type)
            const AIPackage pack = loadPack(makePackEsm(AIPackage::Type_Sandbox, 512));
            EXPECT_EQ(pack.mTarget.type, 2);
            EXPECT_EQ(pack.mTarget.target, 0x18u);
            EXPECT_EQ(pack.mTarget.distance, 500);
        }

        /// A PACK record made of the given subrecords, in order.
        struct Sub
        {
            const char* mType;
            std::string mData;
        };

        template <class T>
        std::string bytes(const T& value)
        {
            return std::string(reinterpret_cast<const char*>(&value), sizeof(T));
        }

        std::string makeRecord(const std::vector<Sub>& subs)
        {
            EsmBuilder esm;
            struct
            {
                float mVersion = 1.34f;
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            esm.recordHeader("TES4", 6 + sizeof(hedr));
            esm.subRecord("HEDR", &hedr, sizeof(hedr));
            std::uint32_t size = 0;
            for (const Sub& sub : subs)
                size += 6 + static_cast<std::uint32_t>(sub.mData.size());
            esm.recordHeader("PACK", size, 0x4321);
            for (const Sub& sub : subs)
                esm.subRecord(sub.mType, sub.mData.data(), static_cast<std::uint16_t>(sub.mData.size()));
            return esm.mData;
        }

        std::string pkdt(std::uint32_t flags, std::uint8_t type)
        {
            std::string data(12, '\0');
            std::memcpy(data.data(), &flags, 4);
            data[4] = static_cast<char>(type);
            return data;
        }

        std::string location(std::int32_t type, std::uint32_t id, std::int32_t radius)
        {
            return bytes(type) + bytes(id) + bytes(radius);
        }

        TEST(Esm4LoadPackTest, shouldReadOnlyTheTypeByteOfAnEightBytePkdt)
        {
            // Five FalloutNV.esm records keep the 8-byte layout, with 0xCD
            // fill after the type byte.
            std::string old = bytes(std::uint32_t(AIPackage::Flag_MustComplete));
            old += std::string{ char(AIPackage::Type_Travel), char(0xCD), char(0xCD), char(0xCD) };
            const AIPackage pack = loadPack(makeRecord({ { "PKDT", old } }));
            EXPECT_EQ(pack.mData.type, AIPackage::Type_Travel);
            EXPECT_TRUE(pack.hasFlag(AIPackage::Flag_MustComplete));
        }

        TEST(Esm4LoadPackTest, shouldReadTheScheduleAsStored)
        {
            const std::string psdt = std::string{ char(0xff), char(8), char(0), char(22) } + bytes(std::uint32_t(10));
            const AIPackage pack = loadPack(makeRecord({ { "PKDT", pkdt(0, AIPackage::Type_Sleep) }, { "PSDT", psdt } }));
            EXPECT_TRUE(pack.mHasSchedule);
            EXPECT_EQ(pack.mSchedule.month, 0xff);
            EXPECT_EQ(pack.mSchedule.dayOfWeek, 8);
            EXPECT_EQ(pack.mSchedule.date, 0);
            EXPECT_EQ(pack.mSchedule.time, 22);
            EXPECT_EQ(pack.mSchedule.duration, 10u);
        }

        TEST(Esm4LoadPackTest, shouldReadSixteenByteTargetsAndSecondLocation)
        {
            const std::string ptdt = bytes(std::int32_t(AIPackage::Target_Reference)) + bytes(std::uint32_t(0x14))
                + bytes(std::int32_t(420)) + bytes(1.5f);
            const AIPackage pack = loadPack(makeRecord({ { "PKDT", pkdt(0, AIPackage::Type_Dialogue) },
                { "PLDT", location(AIPackage::Location_NearReference, 0x105a00, 0) },
                { "PLD2", location(AIPackage::Location_NearEditorLocation, 0xdeadbeef, 64) }, { "PTDT", ptdt } }));
            EXPECT_EQ(pack.mTarget.type, AIPackage::Target_Reference);
            EXPECT_EQ(pack.mTarget.target, 0x14u);
            EXPECT_EQ(pack.mTarget.distance, 420);
            EXPECT_FLOAT_EQ(pack.mTargetValue, 1.5f);
            EXPECT_EQ(pack.mLocation.location, 0x105a00u);
            EXPECT_EQ(pack.mLocation2.type, AIPackage::Location_NearEditorLocation);
            EXPECT_EQ(pack.mLocation2.radius, 64);
        }

        TEST(Esm4LoadPackTest, shouldGiveEachActionItsOwnSubrecords)
        {
            const std::string none = bytes(std::uint32_t(0));
            const AIPackage pack = loadPack(makeRecord({ { "PKDT", pkdt(0, AIPackage::Type_Travel) },
                { "POBA", "" }, { "INAM", bytes(std::uint32_t(0x1234)) }, { "SCHR", std::string(20, '\0') },
                { "TNAM", none }, { "POEA", "" }, { "INAM", none }, { "SCHR", std::string(20, '\0') },
                { "SCDA", std::string(13, '\1') }, { "SCTX", "DocMitchellREF.Look player" }, { "TNAM", none },
                { "POCA", "" }, { "INAM", none }, { "TNAM", bytes(std::uint32_t(0x5678)) } }));
            EXPECT_TRUE(pack.mOnBegin.mPresent);
            EXPECT_EQ(pack.mOnBegin.mIdle.toUint32(), 0x1234u);
            EXPECT_TRUE(pack.mOnBegin.mScriptSource.empty());
            EXPECT_TRUE(pack.mOnEnd.mPresent);
            EXPECT_EQ(pack.mOnEnd.mScriptSource, "DocMitchellREF.Look player");
            EXPECT_TRUE(pack.mOnEnd.mHasCompiledScript);
            EXPECT_TRUE(pack.mOnChange.mPresent);
            EXPECT_EQ(pack.mOnChange.mTopic.toUint32(), 0x5678u);
            EXPECT_FALSE(pack.mOnChange.mHasCompiledScript);
        }

        TEST(Esm4LoadPackTest, shouldSkipSubrecordsOfTheWrongSizeWithoutLosingItsPlace)
        {
            const AIPackage pack = loadPack(makeRecord({ { "PKDT", pkdt(0, AIPackage::Type_Travel) },
                { "PSDT", std::string(5, '\0') }, { "PTDT", std::string(9, '\0') },
                { "PLDT", location(AIPackage::Location_NearCurrentLocation, 0, 128) } }));
            EXPECT_FALSE(pack.mHasSchedule);
            EXPECT_EQ(pack.mTarget.type, AIPackage::Target_None);
            EXPECT_EQ(pack.mLocation.type, AIPackage::Location_NearCurrentLocation);
            EXPECT_EQ(pack.mLocation.radius, 128);
        }

        TEST(Esm4LoadPackTest, shouldReadIdlesAndTypeData)
        {
            const AIPackage pack = loadPack(makeRecord({ { "PKDT", pkdt(0, AIPackage::Type_Patrol) },
                { "IDLF", std::string(1, '\x02') }, { "IDLC", std::string(1, '\x02') }, { "IDLT", bytes(4.f) },
                { "IDLA", bytes(std::uint32_t(0x11)) + bytes(std::uint32_t(0x22)) },
                { "PKPT", bytes(std::uint16_t(1)) }, { "PKFD", bytes(std::int32_t(300)) } }));
            EXPECT_EQ(pack.mIdleFlags, 2);
            EXPECT_FLOAT_EQ(pack.mIdleTimer, 4.f);
            ASSERT_EQ(pack.mIdles.size(), 2u);
            EXPECT_EQ(pack.mIdles[1].toUint32(), 0x22u);
            EXPECT_EQ(pack.mPatrolFlags, 1);
            EXPECT_EQ(pack.mFollowValue, 300);
        }

        TEST(Esm4LoadPackTest, shouldLoadAnEmptyRecord)
        {
            const AIPackage pack = loadPack(makeRecord({}));
            EXPECT_TRUE(pack.mEditorId.empty());
            EXPECT_FALSE(pack.mHasSchedule);
            EXPECT_EQ(pack.mLocation.type, AIPackage::Location_None);
            EXPECT_TRUE(pack.mConditions.empty());
        }
    }
}
