// Compiles every script the real game files ship, and reports what happened.
// Runs only when OPENFALLOUT_DATA_DIR points at the data directory, so it is a
// local measurement rather than a CI dependency.
//
// The numbers this prints are the milestone's completeness figure: how many of
// the game's scripts the front end reads, and which functions the ones that do
// compile are still missing.
#include <components/compiler/context.hpp>
#include <components/compiler/errorhandler.hpp>
#include <components/compiler/exception.hpp>
#include <components/compiler/extensions.hpp>
#include <components/compiler/falloutextensions.hpp>
#include <components/compiler/falloutfileparser.hpp>
#include <components/compiler/falloutfragment.hpp>
#include <components/compiler/scanner.hpp>
#include <components/esm/refid.hpp>
#include <components/esm4/loadglob.hpp>
#include <components/esm4/loadinfo.hpp>
#include <components/esm4/loadqust.hpp>
#include <components/esm4/loadscpt.hpp>
#include <components/esm4/reader.hpp>
#include <components/esm4/readerutils.hpp>
#include <components/files/openfile.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/toutf8/toutf8.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    class CountingErrorHandler : public Compiler::ErrorHandler
    {
        std::vector<std::string> mErrors;
        Compiler::TokenLoc mFirstLoc;

        void report(const std::string& message, const Compiler::TokenLoc& loc, Type type) override
        {
            if (type != ErrorMessage)
                return;
            if (mErrors.empty())
                mFirstLoc = loc;
            mErrors.push_back(message + " (" + loc.mLiteral + ")");
        }

        void report(const std::string& message, Type type) override { report(message, {}, type); }

    public:
        void reset() override
        {
            Compiler::ErrorHandler::reset();
            mErrors.clear();
        }

        const std::vector<std::string>& getErrors() const { return mErrors; }

        const Compiler::TokenLoc& getFirstLoc() const { return mFirstLoc; }
    };

    // What the engine's own context will answer, built from the same file: a
    // name is a reference when a record carries it as an editor id, and a
    // global when a GLOB record does. Answering yes to everything instead
    // turns every unknown call into a reference and hides the real failures.
    class CorpusContext : public Compiler::Context
    {
    public:
        void addEditorId(std::string_view id) { mIds.emplace(Misc::StringUtils::lowerCase(id)); }

        void addGlobal(std::string_view id, char type) { mGlobals.emplace(Misc::StringUtils::lowerCase(id), type); }

        std::size_t getIdCount() const { return mIds.size(); }

        std::size_t getGlobalCount() const { return mGlobals.size(); }

        bool canDeclareLocals() const override { return true; }

        Compiler::Dialect getDialect() const override { return Compiler::Dialect::Fallout; }

        char getGlobalType(const std::string& name) const override
        {
            const auto it = mGlobals.find(Misc::StringUtils::lowerCase(name));
            return it == mGlobals.end() ? ' ' : it->second;
        }

        void addDeclaredLocal(std::string_view name, char type)
        {
            mDeclaredLocals.emplace(Misc::StringUtils::lowerCase(name), type);
        }

        std::pair<char, bool> getMemberType(const std::string& name, const ESM::RefId& id) const override
        {
            // Resolving `SomeQuest.aVariable` properly needs the store to say
            // which script that name runs and what it declared, and this run
            // has no store. What it does have is every local every script
            // declares, which is enough to tell a variable read from a call on
            // a reference: answering yes to both would swallow the rest of the
            // line after an unimplemented call, and no to both would fail every
            // real member assignment.
            const auto it = mDeclaredLocals.find(Misc::StringUtils::lowerCase(name));
            if (it == mDeclaredLocals.end())
                return { ' ', false };
            return { it->second, false };
        }

        bool isId(const ESM::RefId& name) const override
        {
            return mIds.count(Misc::StringUtils::lowerCase(name.getRefIdString())) != 0;
        }

        void reportMissingFunction(std::string_view name) const override { ++mMissing[std::string(name)]; }

        const std::map<std::string, int>& getMissingFunctions() const { return mMissing; }

    private:
        std::map<std::string, char> mDeclaredLocals;
        std::set<std::string> mIds;
        std::map<std::string, char> mGlobals;
        mutable std::map<std::string, int> mMissing;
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

    /// Reads the scripts and, from the same pass, the editor ids and globals the
    /// context has to answer for.
    std::vector<ESM4::Script> readScripts(const std::filesystem::path& path, CorpusContext& context,
        std::vector<ESM4::Quest>* quests = nullptr, std::vector<ESM4::DialogInfo>* infos = nullptr)
    {
        std::vector<ESM4::Script> scripts;
        // Text through the encoder the engine reads it with (its `encoding`
        // default, win1252): Lucky38MrHouseTerminalCodeSCRIPT's comments carry
        // a cp1252 apostrophe, which read as raw bytes ends the scanner's input.
        static const ToUTF8::Utf8Encoder encoder(ToUTF8::calculateEncoding("win1252"));
        ESM4::Reader reader(Files::openBinaryInputFileStream(path), path, nullptr, &encoder.getStatelessEncoder());
        ESM4::ReaderUtils::readAll(
            reader,
            [&scripts, &context, quests, infos](ESM4::Reader& r) {
                const std::uint32_t type = r.hdr().record.typeId;
                if (type == ESM4::REC_INFO && infos != nullptr)
                {
                    r.getRecordData();
                    infos->emplace_back().load(r);
                    return true;
                }
                if (type == ESM4::REC_QUST && quests != nullptr)
                {
                    r.getRecordData();
                    ESM4::Quest quest;
                    quest.load(r);
                    context.addEditorId(quest.mEditorId);
                    quests->push_back(std::move(quest));
                    return true;
                }
                if (type == ESM4::REC_SCPT)
                {
                    r.getRecordData();
                    ESM4::Script script;
                    script.load(r);
                    context.addEditorId(script.mEditorId);
                    scripts.push_back(std::move(script));
                    return true;
                }
                if (type == ESM4::REC_GLOB)
                {
                    r.getRecordData();
                    ESM4::GlobalVariable global;
                    global.load(r);
                    // FNV spells the type 's', 'l' or 'f'; the compiler wants
                    // the same letters, and anything else is a float.
                    const char globalType = static_cast<char>(std::tolower(global.mType));
                    context.addGlobal(global.mEditorId, globalType == 's' || globalType == 'l' ? globalType : 'f');
                    context.addEditorId(global.mEditorId);
                    return true;
                }
                // Everything else: only the editor id matters, and every record
                // type carries it in the same subrecord.
                r.getRecordData();
                while (r.getSubRecordHeader())
                {
                    if (r.subRecordHeader().typeId == ESM::fourCC("EDID"))
                    {
                        std::string editorId;
                        r.getZString(editorId);
                        context.addEditorId(editorId);
                    }
                    else
                        r.skipSubRecordData();
                }
                return true;
            },
            [](ESM4::Reader&) {});
        // The player's reference is built into the game, not a record of the
        // files, and its compiler knows the name (FalloutScripts::resolveName).
        context.addEditorId("PlayerREF");
        return scripts;
    }

    struct Outcome
    {
        std::size_t mCompiled = 0; // read end to end, every call known
        std::size_t mDegraded = 0; // read end to end, some call unimplemented
        std::size_t mFailed = 0; // the grammar could not read it
        std::size_t mBlocks = 0;
        // first error -> "script:line:column" of the scripts that hit it
        std::map<std::string, std::vector<std::string>> mFailures;
    };

    /// \param context may already hold the records of this file's masters -- an
    /// add-on cannot be read without the base game any more than the engine
    /// could load it alone.
    Outcome compileAll(const std::filesystem::path& path, bool verbose, CorpusContext context = {})
    {
        const std::vector<ESM4::Script> scripts = readScripts(path, context);
        EXPECT_FALSE(scripts.empty());

        for (const ESM4::Script& script : scripts)
            for (const ESM4::ScriptLocalVariableData& local : script.mScript.localVarData)
                context.addDeclaredLocal(local.variableName,
                    script.mScript.getVariableType(local) == ESM4::ScriptVariableType::Float ? 'f' : 'l');

        Compiler::Extensions extensions;
        Compiler::registerFalloutExtensions(extensions);
        context.setExtensions(&extensions);
        CountingErrorHandler errorHandler;
        Compiler::FalloutFileParser parser(errorHandler, context);

        Outcome outcome;
        for (const ESM4::Script& script : scripts)
        {
            if (script.mScript.scriptSource.empty())
                continue;

            const std::size_t missingBefore = context.getMissingFunctions().size();

            parser.reset();
            errorHandler.reset();
            std::istringstream input(script.mScript.scriptSource);
            Compiler::Scanner scanner(errorHandler, input, context.getExtensions());
            bool failed = false;
            try
            {
                scanner.scan(parser);
            }
            catch (const std::exception&)
            {
                failed = true;
            }

            if (failed || !errorHandler.isGood())
            {
                ++outcome.mFailed;
                const std::string reason
                    = errorHandler.getErrors().empty() ? "threw" : errorHandler.getErrors().front();
                outcome.mFailures[reason].push_back(script.mEditorId + ":"
                    + std::to_string(errorHandler.getFirstLoc().mLine + 1) + ":"
                    + std::to_string(errorHandler.getFirstLoc().mColumn));
                continue;
            }

            outcome.mBlocks += parser.getScript().mBlocks.size();
            if (context.getMissingFunctions().size() != missingBefore)
                ++outcome.mDegraded;
            else
                ++outcome.mCompiled;
        }

        const std::size_t total = outcome.mCompiled + outcome.mDegraded + outcome.mFailed;
        std::cout << "\nFallout script corpus (" << path.filename().string() << "):\n"
                  << "  " << total << " scripts with source, against " << context.getIdCount() << " editor ids and "
                  << context.getGlobalCount() << " globals\n"
                  << "  " << outcome.mCompiled << " compiled with every call implemented\n"
                  << "  " << outcome.mDegraded << " compiled with at least one call unimplemented\n"
                  << "  " << outcome.mFailed << " could not be read (" << (100.0 * outcome.mFailed / total) << "%)\n"
                  << "  " << outcome.mBlocks << " blocks\n"
                  << "  " << context.getMissingFunctions().size() << " distinct unimplemented calls\n";

        if (!verbose)
            return outcome;

        std::vector<std::pair<std::string, int>> missing(
            context.getMissingFunctions().begin(), context.getMissingFunctions().end());
        std::sort(missing.begin(), missing.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        std::cout << "\n  unimplemented functions, most used first (the list the next batch comes from):\n";
        for (std::size_t i = 0; i < std::min<std::size_t>(30, missing.size()); ++i)
            std::cout << "    " << missing[i].first << " " << missing[i].second << "\n";

        std::vector<std::pair<std::string, std::vector<std::string>>> failures(
            outcome.mFailures.begin(), outcome.mFailures.end());
        std::sort(failures.begin(), failures.end(),
            [](const auto& a, const auto& b) { return a.second.size() > b.second.size(); });
        std::cout << "\n  scripts the grammar could not read, by first error:\n";
        for (std::size_t i = 0; i < std::min<std::size_t>(20, failures.size()); ++i)
        {
            std::cout << "    " << failures[i].second.size() << "x " << failures[i].first << "  e.g. ";
            for (std::size_t j = 0; j < std::min<std::size_t>(3, failures[i].second.size()); ++j)
                std::cout << failures[i].second[j] << " ";
            std::cout << "\n";
        }
        std::cout << std::endl;

        return outcome;
    }

    TEST(FalloutCorpusTest, shouldCompileTheScriptsTheGameShips)
    {
        const auto path = findEsm("FalloutNV.esm");
        if (!path)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

        const Outcome outcome = compileAll(*path, true);
        const std::size_t total = outcome.mCompiled + outcome.mDegraded + outcome.mFailed;

        // Every base-game script reads since the world-commands target closed
        // the last grammar gaps (report fnv-commands).
        EXPECT_EQ(outcome.mFailed, 0u);
        EXPECT_GT(outcome.mCompiled + outcome.mDegraded, total * 99 / 100);
    }

    TEST(FalloutCorpusTest, shouldCompileEveryStageResultScript)
    {
        const auto path = findEsm("FalloutNV.esm");
        if (!path)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

        CorpusContext context;
        std::vector<ESM4::Quest> quests;
        const std::vector<ESM4::Script> scripts = readScripts(*path, context, &quests);
        for (const ESM4::Script& script : scripts)
            for (const ESM4::ScriptLocalVariableData& local : script.mScript.localVarData)
                context.addDeclaredLocal(local.variableName,
                    script.mScript.getVariableType(local) == ESM4::ScriptVariableType::Float ? 'f' : 'l');

        Compiler::Extensions extensions;
        Compiler::registerFalloutExtensions(extensions);
        context.setExtensions(&extensions);
        CountingErrorHandler errorHandler;

        // workspace tools/fnv-quests-census.py: 436 quests, 1,028 stages, 969
        // log entries, 735 with result script source, 694 compiled by the GECK
        // (the other 41 hold only comments).
        const std::map<std::string, int> missingFromScripts = context.getMissingFunctions();
        std::size_t stages = 0, entries = 0, withSource = 0, withCompiled = 0;
        std::size_t compiled = 0, degraded = 0, empty = 0;
        std::vector<std::string> failures;
        for (const ESM4::Quest& quest : quests)
            for (const ESM4::QuestStage& stage : quest.mStages)
            {
                ++stages;
                for (const ESM4::QuestLogEntry& entry : stage.mLogEntries)
                {
                    ++entries;
                    withCompiled += !entry.mScript.compiledScript.empty();
                    if (entry.mScript.scriptSource.empty())
                        continue;
                    ++withSource;

                    auto missingCalls = [&context] {
                        std::size_t count = 0;
                        for (const auto& [name, calls] : context.getMissingFunctions())
                            count += calls;
                        return count;
                    };
                    const std::size_t missingBefore = missingCalls();
                    errorHandler.reset();
                    Compiler::FalloutFragment fragment;
                    bool read = false;
                    try
                    {
                        read = Compiler::compileFalloutFragment(
                            entry.mScript.scriptSource, errorHandler, context, fragment);
                    }
                    catch (const std::exception&)
                    {
                        read = false;
                    }
                    if (!read || !errorHandler.isGood())
                    {
                        failures.push_back(quest.mEditorId + " stage " + std::to_string(stage.mIndex) + " line "
                            + std::to_string(errorHandler.getFirstLoc().mLine + 1) + ": "
                            + (errorHandler.getErrors().empty() ? "threw" : errorHandler.getErrors().front()));
                        continue;
                    }
                    if (fragment.mProgram.mInstructions.empty())
                        ++empty;
                    else if (missingCalls() != missingBefore)
                        ++degraded;
                    else
                        ++compiled;
                }
            }

        std::cout << "\nStage result scripts (FalloutNV.esm): " << quests.size() << " quests, " << stages << " stages, "
                  << entries << " log entries, " << withSource << " with source, " << withCompiled
                  << " compiled by the GECK\n"
                  << "  " << compiled << " compiled with every call implemented\n"
                  << "  " << degraded << " compiled with at least one call unimplemented\n"
                  << "  " << empty << " compiled to nothing (comments only)\n"
                  << "  " << failures.size() << " could not be read\n";
        for (const std::string& failure : failures)
            std::cout << "    " << failure << "\n";
        std::vector<std::pair<std::string, int>> missing;
        for (const auto& [name, calls] : context.getMissingFunctions())
        {
            const auto before = missingFromScripts.find(name);
            const int fromFragments = calls - (before == missingFromScripts.end() ? 0 : before->second);
            if (fromFragments > 0)
                missing.emplace_back(name, fromFragments);
        }
        std::sort(missing.begin(), missing.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        std::cout << "  unimplemented calls in them, most used first:";
        for (std::size_t i = 0; i < std::min<std::size_t>(15, missing.size()); ++i)
            std::cout << " " << missing[i].first << " " << missing[i].second;
        std::cout << "\n" << std::endl;

        EXPECT_EQ(quests.size(), 436u);
        EXPECT_EQ(stages, 1028u);
        EXPECT_EQ(entries, 969u);
        EXPECT_EQ(withCompiled, 694u);
        EXPECT_LE(failures.size(), 5u);
    }

    TEST(FalloutCorpusTest, shouldCompileEveryDialogueResultScript)
    {
        const auto path = findEsm("FalloutNV.esm");
        if (!path)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

        CorpusContext context;
        std::vector<ESM4::DialogInfo> infos;
        const std::vector<ESM4::Script> scripts = readScripts(*path, context, nullptr, &infos);
        for (const ESM4::Script& script : scripts)
            for (const ESM4::ScriptLocalVariableData& local : script.mScript.localVarData)
                context.addDeclaredLocal(local.variableName,
                    script.mScript.getVariableType(local) == ESM4::ScriptVariableType::Float ? 'f' : 'l');

        Compiler::Extensions extensions;
        Compiler::registerFalloutExtensions(extensions);
        context.setExtensions(&extensions);
        CountingErrorHandler errorHandler;

        const std::map<std::string, int> missingFromScripts = context.getMissingFunctions();
        auto missingCalls = [&context] {
            std::size_t count = 0;
            for (const auto& [name, calls] : context.getMissingFunctions())
                count += calls;
            return count;
        };
        // Only what the GECK compiled runs, so that is what counts.
        std::size_t total = 0, compiled = 0, degraded = 0, empty = 0;
        std::map<std::string, std::size_t> failures;
        std::vector<std::string> examples;
        for (const ESM4::DialogInfo& info : infos)
        {
            for (const ESM4::ScriptDefinition* script : { &info.mScript, &info.mEndScript })
            {
                if (script->compiledScript.empty() || script->scriptSource.empty())
                    continue;
                ++total;
                const std::size_t missingBefore = missingCalls();
                errorHandler.reset();
                Compiler::FalloutFragment fragment;
                bool read = false;
                try
                {
                    read = Compiler::compileFalloutFragment(script->scriptSource, errorHandler, context, fragment);
                }
                catch (const std::exception&)
                {
                    read = false;
                }
                if (!read || !errorHandler.isGood())
                {
                    const std::string error
                        = errorHandler.getErrors().empty() ? "threw" : errorHandler.getErrors().front();
                    ++failures[error];
                    if (examples.size() < 40)
                        examples.push_back(info.mEditorId + (script == &info.mScript ? " begin: " : " end: ") + error
                            + " at " + std::to_string(errorHandler.getFirstLoc().mLine + 1) + ":"
                            + std::to_string(errorHandler.getFirstLoc().mColumn));
                    continue;
                }
                if (fragment.mProgram.mInstructions.empty())
                    ++empty;
                else if (missingCalls() != missingBefore)
                    ++degraded;
                else
                    ++compiled;
            }
        }
        std::size_t failed = 0;
        for (const auto& [error, count] : failures)
            failed += count;
        std::cout << "\nDialogue result scripts (FalloutNV.esm): " << infos.size() << " INFOs, " << total
                  << " result scripts compiled by the GECK\n"
                  << "  " << compiled << " compiled with every call implemented\n"
                  << "  " << degraded << " compiled with at least one call unimplemented\n"
                  << "  " << empty << " compiled to nothing\n"
                  << "  " << failed << " could not be read\n";
        for (const std::string& example : examples)
            std::cout << "    " << example << "\n";
        std::vector<std::pair<std::string, int>> missing;
        for (const auto& [name, calls] : context.getMissingFunctions())
        {
            const auto before = missingFromScripts.find(name);
            const int fromFragments = calls - (before == missingFromScripts.end() ? 0 : before->second);
            if (fromFragments > 0)
                missing.emplace_back(name, fromFragments);
        }
        std::sort(missing.begin(), missing.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        std::cout << "  unimplemented calls in them, most used first:";
        for (std::size_t i = 0; i < std::min<std::size_t>(20, missing.size()); ++i)
            std::cout << " " << missing[i].first << " " << missing[i].second;
        std::cout << "\n" << std::endl;

        EXPECT_EQ(infos.size(), 23247u);
        EXPECT_GT(total, 7000u);
        EXPECT_EQ(failed, 0u);
    }

    TEST(FalloutCorpusTest, shouldCompileTheAddOnScriptsToo)
    {
        const std::vector<std::string> addOns
            = { "HonestHearts.esm", "DeadMoney.esm", "OldWorldBlues.esm", "LonesomeRoad.esm", "GunRunnersArsenal.esm" };

        const auto base = findEsm("FalloutNV.esm");
        if (!base)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

        // Read the base game's records once and start each add-on from them
        CorpusContext baseRecords;
        readScripts(*base, baseRecords);

        std::size_t checked = 0;
        std::size_t read = 0;
        std::size_t failed = 0;
        for (const std::string& name : addOns)
        {
            const auto path = findEsm(name);
            if (!path)
                continue;
            ++checked;

            const Outcome outcome = compileAll(*path, false, baseRecords);
            read += outcome.mCompiled + outcome.mDegraded;
            failed += outcome.mFailed;
        }

        if (checked == 0)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR holds none of the add-on ESMs";

        std::cout << "\n  add-ons: " << read << " compiled, " << failed << " could not be read\n" << std::endl;
        EXPECT_GT(read, (read + failed) * 98 / 100);
    }
}
