// The condition evaluator's function table against the shared one, and the
// census: what fraction of the game's conditions this engine answers,
// weighted by use, per record type. The census reads the real game files
// when OPENFALLOUT_DATA_DIR points at them and skips itself otherwise.
#include "apps/openmw/mwscript/falloutconditions.hpp"

#include <components/esm/defs.hpp>
#include <components/esm4/condition.hpp>
#include <components/esm4/reader.hpp>
#include <components/esm4/readerutils.hpp>
#include <components/files/openfile.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    using MWScript::ConditionAnswerer;
    using MWScript::getConditionAnswerer;

    TEST(FalloutConditionsTableTest, shouldOnlyImplementFunctionsTheTableNames)
    {
        std::size_t engine = 0;
        for (std::uint32_t index = 0; index < 0x1000; ++index)
        {
            const ConditionAnswerer answerer = getConditionAnswerer(static_cast<std::uint16_t>(index));
            if (answerer == ConditionAnswerer::Nobody)
                continue;
            EXPECT_NE(ESM4::findConditionFunction(static_cast<std::uint16_t>(index)), nullptr) << index;
            engine += answerer == ConditionAnswerer::Engine;
        }
        EXPECT_GT(engine, 30u);
    }

    TEST(FalloutConditionsTableTest, shouldLeaveQuestStateAndActorValuesToTheirRuntimes)
    {
        for (const char* name : { "GetStage", "GetStageDone", "GetQuestRunning", "GetQuestCompleted",
                 "GetObjectiveDisplayed", "GetObjectiveCompleted" })
        {
            const ESM4::ConditionFunctionInfo* info = ESM4::findConditionFunction(name);
            ASSERT_NE(info, nullptr) << name;
            EXPECT_EQ(getConditionAnswerer(info->mIndex), ConditionAnswerer::Quests) << name;
        }
        for (const char* name :
            { "GetActorValue", "GetBaseActorValue", "GetPermanentActorValue", "GetLevel", "GetHealthPercentage" })
        {
            const ESM4::ConditionFunctionInfo* info = ESM4::findConditionFunction(name);
            ASSERT_NE(info, nullptr) << name;
            EXPECT_EQ(getConditionAnswerer(info->mIndex), ConditionAnswerer::ActorValues) << name;
        }
    }

    TEST(FalloutConditionsTableTest, shouldLeaveFactionsReputationAndCrimeToTheFactionsRuntime)
    {
        for (const char* name :
            { "GetInFaction", "GetFactionRank", "SameFaction", "SameFactionAsPC", "GetFactionRankDifference",
                "GetPCInFaction", "GetPCExpelled", "GetPCFactionMurder", "GetPCEnemyofFaction", "GetPCFactionAttack",
                "GetFactionCombatReaction", "GetFactionRelation", "GetActorFactionPlayerEnemy", "GetMinorCrimeCount",
                "GetMajorCrimeCount", "GetReputation", "GetReputationPct", "GetReputationThreshold" })
        {
            const ESM4::ConditionFunctionInfo* info = ESM4::findConditionFunction(name);
            ASSERT_NE(info, nullptr) << name;
            EXPECT_EQ(getConditionAnswerer(info->mIndex), ConditionAnswerer::Factions) << name;
        }
    }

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

    struct Census
    {
        std::size_t mConditions = 0;
        std::size_t mRejected = 0;
        std::map<std::size_t, std::size_t> mSizes;
        std::map<std::uint16_t, std::size_t> mByFunction;
        // record type -> answerer -> conditions
        std::map<std::string, std::map<ConditionAnswerer, std::size_t>> mByType;
        // record type -> (lists, lists the engine answers whole)
        std::map<std::string, std::pair<std::size_t, std::size_t>> mLists;
    };

    Census readConditions(const std::filesystem::path& path)
    {
        Census census;
        ESM4::Reader reader(Files::openBinaryInputFileStream(path), path, nullptr, nullptr);
        ESM4::ReaderUtils::readAll(
            reader,
            [&census](ESM4::Reader& r) {
                const std::uint32_t type = r.hdr().record.typeId;
                r.getRecordData();
                std::size_t inRecord = 0;
                bool whole = true;
                while (r.getSubRecordHeader())
                {
                    if (r.subRecordHeader().typeId != ESM::fourCC("CTDA"))
                    {
                        r.skipSubRecordData();
                        continue;
                    }
                    const std::size_t size = r.subRecordHeader().dataSize;
                    ESM4::Condition condition;
                    if (!condition.load(r))
                    {
                        ++census.mRejected;
                        continue;
                    }
                    ++census.mConditions;
                    ++inRecord;
                    ++census.mSizes[size];
                    ++census.mByFunction[condition.mFunction];
                    const ConditionAnswerer answerer = getConditionAnswerer(condition.mFunction);
                    whole = whole && answerer != ConditionAnswerer::Nobody;
                    ++census.mByType[ESM::printName(type)][answerer];
                }
                if (inRecord > 0)
                {
                    auto& lists = census.mLists[ESM::printName(type)];
                    ++lists.first;
                    lists.second += whole;
                }
                return true;
            },
            [](ESM4::Reader&) {});
        return census;
    }

    double percent(std::size_t part, std::size_t whole)
    {
        return whole == 0 ? 0.0 : 100.0 * static_cast<double>(part) / static_cast<double>(whole);
    }

    TEST(FalloutConditionsCensusTest, shouldReadAndCountEveryConditionOfTheBaseGame)
    {
        const auto path = findEsm("FalloutNV.esm");
        if (!path)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

        const Census census = readConditions(*path);

        // The workspace census (tools/fnv-conditions-table.py and friends)
        // counts 68,005 CTDA over 144 functions: 67,880 of 28 bytes, 123 of
        // 20 and 2 of 24.
        EXPECT_EQ(census.mConditions, 68005u);
        EXPECT_EQ(census.mRejected, 0u);
        EXPECT_EQ(census.mByFunction.size(), 144u);
        EXPECT_EQ(census.mSizes.at(28), 67880u);
        EXPECT_EQ(census.mSizes.at(20), 123u);
        EXPECT_EQ(census.mSizes.at(24), 2u);

        // Every function the game uses is in the table.
        for (const auto& [function, count] : census.mByFunction)
            EXPECT_NE(ESM4::findConditionFunction(function), nullptr) << function << " used " << count << " times";

        std::ostringstream out;
        out << std::fixed << std::setprecision(1);
        out << "\nCondition census, FalloutNV.esm (share of conditions by who answers them)\n";
        out << "type       conditions  engine  quests  actor-values  factions  nobody   lists  answered-whole\n";
        std::map<ConditionAnswerer, std::size_t> total;
        std::size_t lists = 0, whole = 0;
        for (const auto& [type, byAnswerer] : census.mByType)
        {
            std::size_t sum = 0;
            for (const auto& [answerer, count] : byAnswerer)
            {
                sum += count;
                total[answerer] += count;
            }
            auto get = [&](ConditionAnswerer a) {
                const auto found = byAnswerer.find(a);
                return found == byAnswerer.end() ? std::size_t(0) : found->second;
            };
            const auto& [typeLists, typeWhole] = census.mLists.at(type);
            lists += typeLists;
            whole += typeWhole;
            out << std::left << std::setw(10) << type << std::right << std::setw(11) << sum << std::setw(7)
                << percent(get(ConditionAnswerer::Engine), sum) << "%" << std::setw(7)
                << percent(get(ConditionAnswerer::Quests), sum) << "%" << std::setw(13)
                << percent(get(ConditionAnswerer::ActorValues), sum) << "%" << std::setw(9)
                << percent(get(ConditionAnswerer::Factions), sum) << "%" << std::setw(7)
                << percent(get(ConditionAnswerer::Nobody), sum) << "%" << std::setw(8) << typeLists << std::setw(15)
                << percent(typeWhole, typeLists) << "%\n";
        }
        out << std::left << std::setw(10) << "all" << std::right << std::setw(11) << census.mConditions << std::setw(7)
            << percent(total[ConditionAnswerer::Engine], census.mConditions) << "%" << std::setw(7)
            << percent(total[ConditionAnswerer::Quests], census.mConditions) << "%" << std::setw(13)
            << percent(total[ConditionAnswerer::ActorValues], census.mConditions) << "%" << std::setw(9)
            << percent(total[ConditionAnswerer::Factions], census.mConditions) << "%" << std::setw(7)
            << percent(total[ConditionAnswerer::Nobody], census.mConditions) << "%" << std::setw(8) << lists
            << std::setw(15) << percent(whole, lists) << "%\n";

        out << "Unanswered functions by use:\n";
        std::multimap<std::size_t, std::uint16_t, std::greater<>> byUse;
        for (const auto& [function, count] : census.mByFunction)
            if (getConditionAnswerer(function) == ConditionAnswerer::Nobody)
                byUse.emplace(count, function);
        for (const auto& [count, function] : byUse)
            out << "  " << std::setw(6) << count << "  " << ESM4::findConditionFunction(function)->mName << " ("
                << function << ")\n";
        std::cout << out.str();
    }
}
