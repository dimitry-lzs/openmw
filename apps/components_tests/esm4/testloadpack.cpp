#include <components/esm4/common.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/esm4/reader.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>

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
    }
}
