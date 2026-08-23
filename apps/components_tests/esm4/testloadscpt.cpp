#include <components/esm4/loadscpt.hpp>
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
        // Layout decoded from FalloutNV.esm and checked against all 2576 SCPT
        // records (workspace tools/scptcensus.py): SCHR is always 20 bytes,
        // SLSD always 24 of which only the index and the flag byte at offset 16
        // carry meaning, and SCRO repeats -- up to 153 times in one record.
        struct ScptBuilder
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

        struct Local
        {
            std::uint32_t mIndex;
            std::uint8_t mFlags; // 0: float or reference, 1: integer
            std::string mName;
            bool mJunkTail = false; // the GECK leaves the bytes after the flag uninitialised
        };

        struct ScptParts
        {
            std::string mEditorId = "TestScript";
            std::string mSource = "scn TestScript\n\nbegin GameMode\nend\n";
            std::string mCompiled = std::string("\x1d\x00\x02\x00", 4);
            std::vector<Local> mLocals;
            std::vector<std::uint32_t> mRefIndices; // SCRV
            std::vector<std::uint32_t> mReferences; // SCRO
            std::uint16_t mType = 0; // object script
            std::uint32_t mTruncateHeader = 0;
            std::size_t mTruncateLocal = 0; // bytes off the end of a declaration
            std::size_t mTruncateLocalAt = 0; // which declaration to truncate
            bool mOrphanName = false; // an SCVR with no SLSD before it
            bool mUnknownSubRecord = false;
            bool mOmitSource = false;
        };

        std::string makeLocal(const Local& local)
        {
            std::string out;
            out.append(reinterpret_cast<const char*>(&local.mIndex), 4);
            out.append(12, '\0'); // unused
            out.push_back(static_cast<char>(local.mFlags));
            // Half the records in FalloutNV.esm have uninitialised memory here.
            out.append(3, local.mJunkTail ? '\x7f' : '\0');
            out.append(4, local.mJunkTail ? '\x2a' : '\0');
            return out;
        }

        std::string makeScptEsm(const ScptParts& parts)
        {
            ScptBuilder scpt;

            struct
            {
                float mVersion = 1.34f; // FNV
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            scpt.recordHeader("TES4", 6 + sizeof(hedr));
            scpt.subRecord("HEDR", std::string(reinterpret_cast<const char*>(&hedr), sizeof(hedr)));

            std::string edid = parts.mEditorId;
            edid.push_back('\0');

            std::string schr;
            {
                const std::uint32_t fields[4] = { 0, static_cast<std::uint32_t>(parts.mReferences.size()),
                    static_cast<std::uint32_t>(parts.mCompiled.size()),
                    static_cast<std::uint32_t>(parts.mLocals.size()) };
                schr.assign(reinterpret_cast<const char*>(fields), sizeof(fields));
                schr.append(reinterpret_cast<const char*>(&parts.mType), 2);
                const std::uint16_t flag = 1; // enabled
                schr.append(reinterpret_cast<const char*>(&flag), 2);
                if (parts.mTruncateHeader)
                    schr.resize(schr.size() - parts.mTruncateHeader);
            }

            std::vector<std::pair<const char*, std::string>> subs;
            subs.emplace_back("EDID", edid);
            subs.emplace_back("SCHR", schr);
            if (!parts.mCompiled.empty())
                subs.emplace_back("SCDA", parts.mCompiled);
            if (!parts.mOmitSource)
                subs.emplace_back("SCTX", parts.mSource);
            if (parts.mOrphanName)
                subs.emplace_back("SCVR", std::string("orphan\0", 7));
            std::size_t localIndex = 0;
            for (const Local& local : parts.mLocals)
            {
                std::string declaration = makeLocal(local);
                const std::size_t truncate = parts.mTruncateLocal != 0 ? parts.mTruncateLocal
                    : parts.mTruncateLocalAt != 0                      ? 1
                                                                       : 0;
                if (truncate != 0 && localIndex == parts.mTruncateLocalAt)
                    declaration.resize(declaration.size() - truncate);
                ++localIndex;
                subs.emplace_back("SLSD", declaration);
                std::string name = local.mName;
                name.push_back('\0');
                subs.emplace_back("SCVR", name);
            }
            for (std::uint32_t index : parts.mRefIndices)
                subs.emplace_back("SCRV", std::string(reinterpret_cast<const char*>(&index), 4));
            for (std::uint32_t formId : parts.mReferences)
                subs.emplace_back("SCRO", std::string(reinterpret_cast<const char*>(&formId), 4));
            if (parts.mUnknownSubRecord)
                subs.emplace_back("ZZZZ", std::string("junk", 4));

            std::uint32_t size = 0;
            for (const auto& [type, data] : subs)
                size += 6 + static_cast<std::uint32_t>(data.size());

            scpt.recordHeader("SCPT", size, 0x00171b96);
            for (const auto& [type, data] : subs)
                scpt.subRecord(type, data);

            return scpt.mData;
        }

        Script loadScpt(const std::string& bytes)
        {
            Reader reader(std::make_unique<std::istringstream>(bytes), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            EXPECT_EQ(reader.hdr().record.typeId, REC_SCPT);
            reader.getRecordData();
            Script script;
            script.load(reader);
            return script;
        }

        // GSSaloonTriggerScript, the milestone's verification target, trimmed to
        // the shape of the record: a source block, two integer locals and a
        // reference local, with the reference also named by an SCRV.
        ScptParts makeSaloonLike()
        {
            ScptParts parts;
            parts.mEditorId = "GSSaloonTriggerScript";
            parts.mSource
                = "scn GSSaloonTriggerScript\r\n\r\nshort doOnce\r\nfloat timer\r\nref rTarget\r\n\r\n"
                  "begin OnTriggerEnter player\r\n\tif doOnce == 0\r\n\t\tTrudyRef.Enable\r\n\tendif\r\nend\r\n";
            parts.mLocals = {
                { 1, 1, "doOnce" },
                { 2, 0, "timer", true },
                { 3, 0, "rTarget" },
            };
            parts.mRefIndices = { 3 };
            parts.mReferences = { 0x00104c6c, 0x00104c67 };
            return parts;
        }

        TEST(Esm4ScriptTest, shouldLoadTheHeaderSourceAndCompiledData)
        {
            const Script script = loadScpt(makeScptEsm(makeSaloonLike()));

            EXPECT_EQ(script.mEditorId, "GSSaloonTriggerScript");
            EXPECT_EQ(script.mScript.scriptHeader.type, 0u);
            EXPECT_EQ(script.mScript.scriptHeader.variableCount, 3u);
            EXPECT_EQ(script.mScript.scriptHeader.refCount, 2u);
            EXPECT_THAT(script.mScript.scriptSource, testing::HasSubstr("TrudyRef.Enable"));
            EXPECT_EQ(script.mScript.compiledScript.size(), 4u);
            EXPECT_EQ(script.mScript.compiledScript[0], 0x1d);
        }

        TEST(Esm4ScriptTest, shouldPairEachLocalWithTheNameThatFollowsIt)
        {
            const Script script = loadScpt(makeScptEsm(makeSaloonLike()));

            ASSERT_EQ(script.mScript.localVarData.size(), 3u);
            EXPECT_EQ(script.mScript.localVarData[0].index, 1u);
            EXPECT_EQ(script.mScript.localVarData[0].variableName, "doOnce");
            EXPECT_EQ(script.mScript.localVarData[2].index, 3u);
            EXPECT_EQ(script.mScript.localVarData[2].variableName, "rTarget");
        }

        TEST(Esm4ScriptTest, shouldTypeLocalsFromTheFlagByteAndTheReferenceList)
        {
            const Script script = loadScpt(makeScptEsm(makeSaloonLike()));

            ASSERT_EQ(script.mScript.localVarData.size(), 3u);
            EXPECT_EQ(script.mScript.getVariableType(script.mScript.localVarData[0]), ScriptVariableType::Integer);
            EXPECT_EQ(script.mScript.getVariableType(script.mScript.localVarData[1]), ScriptVariableType::Float);
            EXPECT_EQ(script.mScript.getVariableType(script.mScript.localVarData[2]), ScriptVariableType::Reference);
        }

        TEST(Esm4ScriptTest, shouldIgnoreTheUninitialisedBytesAfterTheFlag)
        {
            ScptParts parts = makeSaloonLike();
            for (Local& local : parts.mLocals)
                local.mJunkTail = true;

            const Script script = loadScpt(makeScptEsm(parts));

            ASSERT_EQ(script.mScript.localVarData.size(), 3u);
            EXPECT_EQ(script.mScript.getVariableType(script.mScript.localVarData[0]), ScriptVariableType::Integer);
            EXPECT_EQ(script.mScript.getVariableType(script.mScript.localVarData[1]), ScriptVariableType::Float);
            EXPECT_EQ(script.mScript.getVariableType(script.mScript.localVarData[2]), ScriptVariableType::Reference);
        }

        TEST(Esm4ScriptTest, shouldKeepEveryReferencedFormId)
        {
            ScptParts parts = makeSaloonLike();
            parts.mReferences = { 0x00104c6c, 0x00104c67, 0x000104e84 };

            const Script script = loadScpt(makeScptEsm(parts));

            ASSERT_EQ(script.mScript.references.size(), 3u);
            EXPECT_EQ(script.mScript.references[0].mIndex, 0x104c6cu);
            EXPECT_EQ(script.mScript.references[2].mIndex, 0x104e84u);
        }

        TEST(Esm4ScriptTest, shouldSkipATruncatedHeaderWithoutLosingTheRest)
        {
            ScptParts parts = makeSaloonLike();
            parts.mTruncateHeader = 6;

            const Script script = loadScpt(makeScptEsm(parts));

            EXPECT_EQ(script.mScript.scriptHeader.variableCount, 0u);
            EXPECT_THAT(script.mScript.scriptSource, testing::HasSubstr("TrudyRef.Enable"));
            EXPECT_EQ(script.mScript.localVarData.size(), 3u);
        }

        TEST(Esm4ScriptTest, shouldIgnoreAVariableNameWithNoDeclarationBeforeIt)
        {
            ScptParts parts = makeSaloonLike();
            parts.mOrphanName = true;

            const Script script = loadScpt(makeScptEsm(parts));

            ASSERT_EQ(script.mScript.localVarData.size(), 3u);
            EXPECT_EQ(script.mScript.localVarData[0].variableName, "doOnce");
        }

        TEST(Esm4ScriptTest, shouldLoadAScriptThatShipsNoSource)
        {
            ScptParts parts = makeSaloonLike();
            parts.mOmitSource = true;

            const Script script = loadScpt(makeScptEsm(parts));

            EXPECT_TRUE(script.mScript.scriptSource.empty());
            EXPECT_EQ(script.mScript.compiledScript.size(), 4u);
        }

        TEST(Esm4ScriptTest, shouldLoadAScriptWithNoLocalsOrReferences)
        {
            ScptParts parts;

            const Script script = loadScpt(makeScptEsm(parts));

            EXPECT_EQ(script.mEditorId, "TestScript");
            EXPECT_TRUE(script.mScript.localVarData.empty());
            EXPECT_TRUE(script.mScript.references.empty());
            EXPECT_THAT(script.mScript.scriptSource, testing::HasSubstr("begin GameMode"));
        }

        TEST(Esm4ScriptTest, shouldSkipAnUnknownSubRecordInsteadOfThrowing)
        {
            ScptParts parts = makeSaloonLike();
            parts.mUnknownSubRecord = true;

            const Script script = loadScpt(makeScptEsm(parts));

            EXPECT_EQ(script.mEditorId, "GSSaloonTriggerScript");
            EXPECT_EQ(script.mScript.localVarData.size(), 3u);
        }

        TEST(Esm4ScriptTest, shouldDropARepeatedDeclarationOfTheSameLocal)
        {
            // VMS30Script declares rAssaultGuy3 twice at index 18; ten base-game
            // scripts repeat a local this way, eleven times in total, and no DLC
            // does. Every repeat is an exact copy, so the second carries nothing.
            ScptParts parts = makeSaloonLike();
            parts.mLocals.push_back({ 3, 0, "rTarget" });

            const Script script = loadScpt(makeScptEsm(parts));

            ASSERT_EQ(script.mScript.localVarData.size(), 3u);
            EXPECT_EQ(script.mScript.localVarData[2].variableName, "rTarget");
            EXPECT_EQ(script.mScript.getVariableType(script.mScript.localVarData[2]), ScriptVariableType::Reference);
        }

        TEST(Esm4ScriptTest, shouldKeepTwoLocalsThatOnlyShareAName)
        {
            // Different indices are different variables whatever they are called
            ScptParts parts = makeSaloonLike();
            parts.mLocals.push_back({ 4, 1, "doOnce" });

            const Script script = loadScpt(makeScptEsm(parts));

            EXPECT_EQ(script.mScript.localVarData.size(), 4u);
        }

        TEST(Esm4ScriptTest, shouldSkipATruncatedDeclarationWithoutLosingTheRest)
        {
            ScptParts parts = makeSaloonLike();
            parts.mTruncateLocal = 1; // the first declaration, short by a byte

            const Script script = loadScpt(makeScptEsm(parts));

            // the short one is dropped, its name lands nowhere, and the two
            // that follow it still read
            ASSERT_EQ(script.mScript.localVarData.size(), 2u);
            EXPECT_EQ(script.mScript.localVarData[0].variableName, "timer");
            EXPECT_EQ(script.mScript.localVarData[1].variableName, "rTarget");
            EXPECT_EQ(script.mScript.getVariableType(script.mScript.localVarData[1]), ScriptVariableType::Reference);
        }

        TEST(Esm4ScriptTest, shouldNotGiveADroppedDeclarationsNameToTheOneBeforeIt)
        {
            ScptParts parts = makeSaloonLike();
            parts.mTruncateLocalAt = 1; // the second declaration

            const Script script = loadScpt(makeScptEsm(parts));

            ASSERT_EQ(script.mScript.localVarData.size(), 2u);
            // "timer" is dropped with its declaration; "doOnce" keeps its own name
            EXPECT_EQ(script.mScript.localVarData[0].variableName, "doOnce");
            EXPECT_EQ(script.mScript.localVarData[1].variableName, "rTarget");
        }

        TEST(Esm4ScriptTest, shouldReadAQuestScriptType)
        {
            ScptParts parts = makeSaloonLike();
            parts.mType = 1; // quest script

            const Script script = loadScpt(makeScptEsm(parts));

            EXPECT_EQ(script.mScript.scriptHeader.type, 1u);
        }
    }
}
