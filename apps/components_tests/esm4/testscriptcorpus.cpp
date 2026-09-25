// Reads the real game files when OPENFALLOUT_DATA_DIR points at them, and
// checks the SCPT loader against the counts decoded from FalloutNV.esm with
// the workspace's tools/scptcensus.py. Skips itself when the data is absent,
// so it is a local guard rather than a CI dependency.
#include <components/esm4/loadrefr.hpp>
#include <components/esm4/loadscpt.hpp>
#include <components/esm4/reader.hpp>
#include <components/esm4/readerutils.hpp>
#include <components/files/openfile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace
{
    struct Corpus
    {
        std::vector<ESM4::Script> mScripts;
    };

    std::optional<std::filesystem::path> findEsm(const std::string& name)
    {
        const char* dir = std::getenv("OPENFALLOUT_DATA_DIR");
        if (dir == nullptr)
            return std::nullopt;
        std::filesystem::path path = std::filesystem::path(dir) / name;
        if (!std::filesystem::exists(path))
            return std::nullopt;
        return path;
    }

    Corpus readScripts(const std::filesystem::path& path)
    {
        Corpus corpus;
        ESM4::Reader reader(Files::openBinaryInputFileStream(path), path, nullptr, nullptr);
        ESM4::ReaderUtils::readAll(
            reader,
            [&corpus](ESM4::Reader& r) {
                if (r.hdr().record.typeId != ESM4::REC_SCPT)
                    return false;
                r.getRecordData();
                ESM4::Script script;
                script.load(r);
                corpus.mScripts.push_back(std::move(script));
                return true;
            },
            [](ESM4::Reader&) {});
        return corpus;
    }

    TEST(Esm4ScriptCorpusTest, shouldReadEverySciptInTheBaseGame)
    {
        const auto path = findEsm("FalloutNV.esm");
        if (!path)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

        const Corpus corpus = readScripts(*path);

        EXPECT_EQ(corpus.mScripts.size(), 2576u);

        std::size_t withSource = 0;
        std::size_t withCompiled = 0;
        std::size_t locals = 0;
        std::size_t refVars = 0;
        std::size_t references = 0;
        std::size_t object = 0, quest = 0, effect = 0;
        for (const ESM4::Script& script : corpus.mScripts)
        {
            withSource += !script.mScript.scriptSource.empty();
            withCompiled += !script.mScript.compiledScript.empty();
            locals += script.mScript.localVarData.size();
            refVars += script.mScript.localRefVarIndex.size();
            references += script.mScript.references.size();
            switch (script.mScript.scriptHeader.type)
            {
                case 0:
                    ++object;
                    break;
                case 1:
                    ++quest;
                    break;
                case 0x100:
                    ++effect;
                    break;
            }
        }

        EXPECT_EQ(withSource, 2576u);
        EXPECT_EQ(withCompiled, 2576u);
        // 7837 declarations, eleven of which repeat one the script already made
        EXPECT_EQ(locals, 7826u);
        EXPECT_EQ(refVars, 1483u);
        EXPECT_EQ(object, 2106u);
        EXPECT_EQ(quest, 322u);
        EXPECT_EQ(effect, 148u);
        // SCRO repeats: the single FormId the loader used to keep lost all but
        // the last of these.
        EXPECT_GT(references, 10000u);
    }

    TEST(Esm4ScriptCorpusTest, shouldReadTheDlcScriptsToo)
    {
        // Counts from tools/scptcensus.py over each add-on
        const std::vector<std::pair<std::string, std::size_t>> addOns = {
            { "HonestHearts.esm", 239 },
            { "DeadMoney.esm", 347 },
            { "OldWorldBlues.esm", 278 },
            { "LonesomeRoad.esm", 242 },
            { "GunRunnersArsenal.esm", 28 },
        };

        std::size_t checked = 0;
        for (const auto& [name, expected] : addOns)
        {
            const auto path = findEsm(name);
            if (!path)
                continue;
            ++checked;

            const Corpus corpus = readScripts(*path);
            EXPECT_EQ(corpus.mScripts.size(), expected) << name;
            for (const ESM4::Script& script : corpus.mScripts)
            {
                EXPECT_FALSE(script.mScript.scriptSource.empty()) << name << " " << script.mEditorId;
                for (const ESM4::ScriptLocalVariableData& local : script.mScript.localVarData)
                    EXPECT_FALSE(local.variableName.empty()) << name << " " << script.mEditorId;
            }
        }

        if (checked == 0)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR holds none of the add-on ESMs";
    }

    TEST(Esm4ScriptCorpusTest, shouldNameEveryLocalAndTypeEveryReference)
    {
        const auto path = findEsm("FalloutNV.esm");
        if (!path)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

        const Corpus corpus = readScripts(*path);

        std::size_t unnamed = 0;
        std::size_t outOfRange = 0;
        std::size_t danglingRefIndex = 0;
        std::size_t references = 0;
        for (const ESM4::Script& script : corpus.mScripts)
        {
            for (const ESM4::ScriptLocalVariableData& local : script.mScript.localVarData)
            {
                unnamed += local.variableName.empty();
                outOfRange += local.index < 1 || local.index > 98;
                references += script.mScript.getVariableType(local) == ESM4::ScriptVariableType::Reference;
            }
            for (std::uint32_t index : script.mScript.localRefVarIndex)
            {
                const auto& locals = script.mScript.localVarData;
                danglingRefIndex += std::none_of(locals.begin(), locals.end(),
                    [index](const ESM4::ScriptLocalVariableData& local) { return local.index == index; });
            }
        }

        // Every SLSD is followed by its SCVR, so no declaration is anonymous
        EXPECT_EQ(unnamed, 0u);
        // The game's own local indices run 1..98
        EXPECT_EQ(outOfRange, 0u);
        // Every SCRV names a local this script declares
        EXPECT_EQ(danglingRefIndex, 0u);
        // and the locals so named are exactly the ones typed as references
        EXPECT_EQ(references, 1483u);
    }

    // What a *placed reference* carries, as opposed to a SCPT record. The
    // design spec assumed these were object scripts like any other; they are
    // not, and the numbers below are why milestone B does not run them.
    std::vector<ESM4::Reference> readReferences(const std::filesystem::path& path)
    {
        std::vector<ESM4::Reference> references;
        ESM4::Reader reader(Files::openBinaryInputFileStream(path), path, nullptr, nullptr);
        ESM4::ReaderUtils::readAll(
            reader,
            [&references](ESM4::Reader& r) {
                if (r.hdr().record.typeId != ESM4::REC_REFR)
                    return false;
                r.getRecordData();
                ESM4::Reference reference;
                reference.load(r);
                if (!reference.mScript.scriptSource.empty() || reference.mPrimitive.has_value()
                    || reference.mScript.scriptHeader.compiledSize != 0)
                    references.push_back(std::move(reference));
                return true;
            },
            [](ESM4::Reader&) {});
        return references;
    }

    TEST(Esm4ScriptCorpusTest, shouldReadTheTriggerVolumesTheGameShips)
    {
        const auto path = findEsm("FalloutNV.esm");
        if (!path)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

        const std::vector<ESM4::Reference> references = readReferences(*path);

        std::size_t boxes = 0, spheres = 0, other = 0;
        for (const ESM4::Reference& reference : references)
        {
            if (!reference.mPrimitive)
                continue;
            switch (reference.mPrimitive->mType)
            {
                case ESM4::Primitive::Type_Box:
                    ++boxes;
                    break;
                case ESM4::Primitive::Type_Sphere:
                    ++spheres;
                    break;
                default:
                    ++other;
                    break;
            }
        }

        EXPECT_EQ(boxes, 2436u);
        EXPECT_EQ(spheres, 130u);
        // Type 3 outnumbers the box. Read and kept, not interpreted.
        EXPECT_EQ(other, 3111u);
    }

    TEST(Esm4ScriptCorpusTest, shouldFindEveryEmbeddedReferenceScriptOnAPatrolPoint)
    {
        const auto path = findEsm("FalloutNV.esm");
        if (!path)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

        const std::vector<ESM4::Reference> references = readReferences(*path);

        std::size_t withSource = 0;
        std::size_t withCompiled = 0;
        for (const ESM4::Reference& reference : references)
        {
            withSource += !reference.mScript.scriptSource.empty();
            withCompiled += !reference.mScript.compiledScript.empty();
        }

        // 1343 references carry an SCHR, but 1237 of those declare a script of
        // zero bytes: they are patrol points with no result script. The 106
        // that do carry source are result-script *fragments* -- "moveto
        // REPHQ2ndTeleport1", "MrJanitorREF.additem caps001 26" -- with no scn
        // header and no begin/end block, which is why milestone B compiles
        // SCPT records and leaves these to the package milestone.
        EXPECT_EQ(withSource, 106u);
        EXPECT_EQ(withCompiled, 102u);
    }
}
