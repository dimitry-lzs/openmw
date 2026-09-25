#include <components/esm4/loadrefr.hpp>
#include <components/esm4/reader.hpp>

#include <gmock/gmock.h>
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

        // A placed reference can carry a whole script of its own -- 1343 of them
        // do in FalloutNV.esm -- in the same subrecords SCPT uses, and a trigger
        // volume in XPRM. Layout below is from the file: XPRM is 32 bytes, three
        // half-extents, an RGB colour, an unknown float and a uint32 type.
        struct RefrBuilder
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

            void subRecord(const char* type, const std::string& data)
            {
                append(type, 4);
                write(static_cast<std::uint16_t>(data.size()));
                append(data.data(), data.size());
            }
        };

        struct RefrParts
        {
            std::string mEditorId = "TestTriggerRef";
            std::uint32_t mBaseObj = 0x00172fc3;
            bool mScript = false;
            std::string mSource = "scn Embedded\n\nbegin OnTriggerEnter player\nend\n";
            std::vector<std::pair<std::uint32_t, std::string>> mLocals; // index, name
            std::uint32_t mPrimitiveType = 0; // 0: no XPRM at all
            std::size_t mTruncatePrimitive = 0;
        };

        std::string makeLocal(std::uint32_t index)
        {
            std::string out;
            out.append(reinterpret_cast<const char*>(&index), 4);
            out.append(12, '\0');
            out.push_back('\x01'); // integer
            out.append(7, '\0');
            return out;
        }

        std::string makePrimitive(std::uint32_t type)
        {
            const float body[7] = { 202.6446075f, 145.9267273f, 97.0013122f, 0.8f, 0.3f, 0.2f, 0.15f };
            std::string out(reinterpret_cast<const char*>(body), sizeof(body));
            out.append(reinterpret_cast<const char*>(&type), 4);
            return out;
        }

        std::string makeRefrEsm(const RefrParts& parts)
        {
            RefrBuilder refr;

            struct
            {
                float mVersion = 1.34f; // FNV
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            refr.recordHeader("TES4", 6 + sizeof(hedr));
            refr.subRecord("HEDR", std::string(reinterpret_cast<const char*>(&hedr), sizeof(hedr)));

            std::string edid = parts.mEditorId;
            edid.push_back('\0');

            std::vector<std::pair<const char*, std::string>> subs;
            subs.emplace_back("EDID", edid);
            subs.emplace_back("NAME", std::string(reinterpret_cast<const char*>(&parts.mBaseObj), 4));

            if (parts.mScript)
            {
                const std::uint32_t fields[4]
                    = { 0, 0, 4, static_cast<std::uint32_t>(parts.mLocals.size()) }; // unused, refs, size, locals
                std::string schr(reinterpret_cast<const char*>(fields), sizeof(fields));
                const std::uint16_t type = 0; // object script
                const std::uint16_t flag = 1;
                schr.append(reinterpret_cast<const char*>(&type), 2);
                schr.append(reinterpret_cast<const char*>(&flag), 2);
                subs.emplace_back("SCHR", schr);
                subs.emplace_back("SCDA", std::string("\x1d\x00\x02\x00", 4));
                subs.emplace_back("SCTX", parts.mSource);
                for (const auto& [index, name] : parts.mLocals)
                {
                    subs.emplace_back("SLSD", makeLocal(index));
                    std::string zName = name;
                    zName.push_back('\0');
                    subs.emplace_back("SCVR", zName);
                }
            }

            if (parts.mPrimitiveType != 0)
            {
                std::string primitive = makePrimitive(parts.mPrimitiveType);
                if (parts.mTruncatePrimitive != 0)
                    primitive.resize(primitive.size() - parts.mTruncatePrimitive);
                subs.emplace_back("XPRM", primitive);
            }

            const float data[6] = { -68686.164f, 4584.0546f, 8449.0009f, 0.f, 0.f, 4.712389f };
            subs.emplace_back("DATA", std::string(reinterpret_cast<const char*>(data), sizeof(data)));

            std::uint32_t size = 0;
            for (const auto& [type, data] : subs)
                size += 6 + static_cast<std::uint32_t>(data.size());

            refr.recordHeader("REFR", size, 0x00172fc6);
            for (const auto& [type, data] : subs)
                refr.subRecord(type, data);

            return refr.mData;
        }

        Reference loadRefr(const std::string& bytes)
        {
            Reader reader(std::make_unique<std::istringstream>(bytes), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            EXPECT_EQ(reader.hdr().record.typeId, REC_REFR);
            reader.getRecordData();
            Reference reference;
            reference.load(reader);
            return reference;
        }

        TEST(Esm4ReferenceTest, shouldReadTheEditorIdAndBase)
        {
            const Reference reference = loadRefr(makeRefrEsm({}));
            EXPECT_EQ(reference.mEditorId, "TestTriggerRef");
            EXPECT_EQ(reference.mBaseObj, ESM::FormId::fromUint32(0x00172fc3));
        }

        TEST(Esm4ReferenceTest, shouldReadAnEmbeddedScript)
        {
            RefrParts parts;
            parts.mScript = true;
            parts.mLocals = { { 1, "bDoneOnce" }, { 2, "iCount" } };
            const Reference reference = loadRefr(makeRefrEsm(parts));

            EXPECT_EQ(reference.mScript.scriptSource, parts.mSource);
            EXPECT_EQ(reference.mScript.compiledScript.size(), 4u);
            ASSERT_EQ(reference.mScript.localVarData.size(), 2u);
            EXPECT_EQ(reference.mScript.localVarData[0].index, 1u);
            EXPECT_EQ(reference.mScript.localVarData[0].variableName, "bDoneOnce");
            EXPECT_EQ(reference.mScript.localVarData[1].variableName, "iCount");
            EXPECT_EQ(
                reference.mScript.getVariableType(reference.mScript.localVarData[1]), ScriptVariableType::Integer);
        }

        TEST(Esm4ReferenceTest, shouldHaveNoScriptWhenTheRecordCarriesNone)
        {
            const Reference reference = loadRefr(makeRefrEsm({}));
            EXPECT_TRUE(reference.mScript.scriptSource.empty());
            EXPECT_TRUE(reference.mScript.localVarData.empty());
        }

        TEST(Esm4ReferenceTest, shouldReadABoxPrimitive)
        {
            RefrParts parts;
            parts.mPrimitiveType = 1;
            const Reference reference = loadRefr(makeRefrEsm(parts));

            ASSERT_TRUE(reference.mPrimitive.has_value());
            EXPECT_EQ(reference.mPrimitive->mType, Primitive::Type_Box);
            EXPECT_FLOAT_EQ(reference.mPrimitive->mBounds.x(), 202.6446075f);
            EXPECT_FLOAT_EQ(reference.mPrimitive->mBounds.y(), 145.9267273f);
            EXPECT_FLOAT_EQ(reference.mPrimitive->mBounds.z(), 97.0013122f);
        }

        TEST(Esm4ReferenceTest, shouldReadASpherePrimitive)
        {
            RefrParts parts;
            parts.mPrimitiveType = 2;
            const Reference reference = loadRefr(makeRefrEsm(parts));

            ASSERT_TRUE(reference.mPrimitive.has_value());
            EXPECT_EQ(reference.mPrimitive->mType, Primitive::Type_Sphere);
        }

        TEST(Esm4ReferenceTest, shouldKeepAnUnknownPrimitiveTypeAsItself)
        {
            RefrParts parts;
            parts.mPrimitiveType = 3; // 3111 of the base game's 5677 primitives
            const Reference reference = loadRefr(makeRefrEsm(parts));

            ASSERT_TRUE(reference.mPrimitive.has_value());
            EXPECT_EQ(reference.mPrimitive->mType, 3u);
        }

        TEST(Esm4ReferenceTest, shouldIgnoreATruncatedPrimitive)
        {
            RefrParts parts;
            parts.mPrimitiveType = 1;
            parts.mTruncatePrimitive = 8;
            const Reference reference = loadRefr(makeRefrEsm(parts));

            EXPECT_FALSE(reference.mPrimitive.has_value());
        }

        TEST(Esm4ReferenceTest, shouldHaveNoPrimitiveWhenTheRecordCarriesNone)
        {
            const Reference reference = loadRefr(makeRefrEsm({}));
            EXPECT_FALSE(reference.mPrimitive.has_value());
        }

        TEST(Esm4ReferenceTest, shouldStillReadTheSubrecordsAfterAScript)
        {
            RefrParts parts;
            parts.mScript = true;
            parts.mLocals = { { 1, "bDoneOnce" } };
            parts.mPrimitiveType = 1;
            const Reference reference = loadRefr(makeRefrEsm(parts));

            EXPECT_TRUE(reference.mPrimitive.has_value());
            EXPECT_FLOAT_EQ(reference.mPos.pos[0], -68686.164f);
            EXPECT_FLOAT_EQ(reference.mPos.rot[2], 4.712389f);
        }
    }
}
