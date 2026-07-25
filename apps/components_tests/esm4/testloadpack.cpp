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

        std::string makePackEsm(std::uint8_t packageType, std::int32_t radius)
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
            unsigned char pkdt[12] = {}; // flags u4, type u1, pad u1, fallout flags u2, type-specific flags u4
            pkdt[4] = packageType;
            unsigned char pldt[12] = {}; // type i4, location u4, radius i4
            const std::int32_t locationType = 3; // editor location
            std::memcpy(pldt, &locationType, 4);
            std::memcpy(pldt + 8, &radius, 4);

            const std::uint32_t packDataSize = (6 + sizeof(edid)) + (6 + sizeof(pkdt)) + (6 + sizeof(pldt));
            esm.recordHeader("PACK", packDataSize, 0x1234);
            esm.subRecord("EDID", edid, sizeof(edid));
            esm.subRecord("PKDT", pkdt, sizeof(pkdt));
            esm.subRecord("PLDT", pldt, sizeof(pldt));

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
    }
}
