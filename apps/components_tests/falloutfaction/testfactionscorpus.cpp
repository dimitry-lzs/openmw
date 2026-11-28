// Reads FalloutNV.esm when OPENFALLOUT_DATA_DIR points at it and checks the
// FACT and REPU loaders against what the census (workspace
// tools/fnv-factions-census.py) counts in the file. Skips itself otherwise.
#include <components/esm4/loadfact.hpp>
#include <components/esm4/loadrepu.hpp>
#include <components/esm4/reader.hpp>
#include <components/esm4/readerutils.hpp>
#include <components/falloutfaction/factions.hpp>
#include <components/files/openfile.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace
{
    struct Corpus
    {
        std::map<std::uint32_t, ESM4::Faction> mFactions;
        std::map<std::uint32_t, ESM4::Reputation> mReputations;
        bool mLoaded = false;
    };

    const Corpus& corpus()
    {
        static Corpus result = [] {
            Corpus c;
            const char* dir = std::getenv("OPENFALLOUT_DATA_DIR");
            if (dir == nullptr)
                return c;
            const std::filesystem::path path = std::filesystem::path(dir) / "FalloutNV.esm";
            if (!std::filesystem::exists(path))
                return c;
            ESM4::Reader reader(Files::openBinaryInputFileStream(path), path, nullptr, nullptr);
            ESM4::ReaderUtils::readAll(
                reader,
                [&c](ESM4::Reader& r) {
                    const std::uint32_t type = r.hdr().record.typeId;
                    if (type == ESM4::REC_FACT)
                    {
                        r.getRecordData();
                        ESM4::Faction faction;
                        faction.load(r);
                        c.mFactions.emplace(faction.mId.toUint32(), std::move(faction));
                        return true;
                    }
                    if (type == ESM4::REC_REPU)
                    {
                        r.getRecordData();
                        ESM4::Reputation reputation;
                        reputation.load(r);
                        c.mReputations.emplace(reputation.mId.toUint32(), std::move(reputation));
                        return true;
                    }
                    return false;
                },
                [](ESM4::Reader&) {});
            c.mLoaded = true;
            return c;
        }();
        return result;
    }

    const ESM4::Faction* findFaction(std::string_view editorId)
    {
        for (const auto& [id, faction] : corpus().mFactions)
            if (faction.mEditorId == editorId)
                return &faction;
        return nullptr;
    }

    TEST(FalloutFactionCorpusTest, counts_match_the_census)
    {
        if (!corpus().mLoaded)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR not set";
        EXPECT_EQ(corpus().mFactions.size(), 682u);
        EXPECT_EQ(corpus().mReputations.size(), 13u);
        std::size_t relations = 0;
        std::size_t ranks = 0;
        std::size_t withReputation = 0;
        std::size_t combat[4] = {};
        for (const auto& [id, faction] : corpus().mFactions)
        {
            relations += faction.mRelations.size();
            ranks += faction.mRanks.size();
            withReputation += faction.mReputation.isSet() ? 1 : 0;
            for (const ESM4::FactionRelation& relation : faction.mRelations)
                if (relation.mCombatReaction < 4)
                    ++combat[relation.mCombatReaction];
        }
        EXPECT_EQ(relations, 1314u);
        EXPECT_EQ(ranks, 111u);
        EXPECT_EQ(withReputation, 46u);
        EXPECT_EQ(combat[0], 179u);
        EXPECT_EQ(combat[1], 264u);
        EXPECT_EQ(combat[2], 472u);
        EXPECT_EQ(combat[3], 399u);
    }

    TEST(FalloutFactionCorpusTest, reputations_and_their_factions)
    {
        if (!corpus().mLoaded)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR not set";
        const auto goodsprings = corpus().mReputations.find(0x00104c22);
        ASSERT_NE(goodsprings, corpus().mReputations.end());
        EXPECT_EQ(goodsprings->second.mEditorId, "RepNVGoodsprings");
        EXPECT_EQ(goodsprings->second.mFullName, "Goodsprings");
        EXPECT_EQ(goodsprings->second.mMaximum, 15.f);
        const auto legion = corpus().mReputations.find(0x000f43dd);
        ASSERT_NE(legion, corpus().mReputations.end());
        EXPECT_EQ(legion->second.mMaximum, 100.f);

        // Every WMI1 names one of the thirteen.
        for (const auto& [id, faction] : corpus().mFactions)
            if (faction.mReputation.isSet())
                EXPECT_TRUE(corpus().mReputations.count(faction.mReputation.toUint32()) == 1) << faction.mEditorId;
    }

    TEST(FalloutFactionCorpusTest, friendships_are_mutual_after_the_load_check)
    {
        if (!corpus().mLoaded)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR not set";
        std::map<ESM::FormId, FalloutFaction::Reactions> reactions;
        std::vector<ESM::FormId> ids;
        for (const auto& [id, faction] : corpus().mFactions)
        {
            ids.push_back(faction.mId);
            FalloutFaction::Reactions& own = reactions[faction.mId];
            for (const ESM4::FactionRelation& relation : faction.mRelations)
                own.add({ relation.mOther, relation.mModifier, FalloutFaction::toCombat(relation.mCombatReaction) });
        }
        const auto changed = FalloutFaction::makeFriendshipsMutual(ids, [&](const ESM::FormId& f) {
            const auto it = reactions.find(f);
            return it == reactions.end() ? nullptr : &it->second;
        });
        // Whatever the count, after the pass every friendship is returned.
        for (const ESM::FormId& id : ids)
            for (const FalloutFaction::Relation& relation : reactions[id].getRelations())
            {
                if (relation.mCombat != FalloutFaction::Combat::Friend
                    && relation.mCombat != FalloutFaction::Combat::Ally)
                    continue;
                const auto other = reactions.find(relation.mOther);
                if (other == reactions.end())
                    continue;
                const FalloutFaction::Combat back = other->second.getCombat(id);
                EXPECT_TRUE(back == FalloutFaction::Combat::Friend || back == FalloutFaction::Combat::Ally);
            }
        RecordProperty("mutual", static_cast<int>(changed.size()));
        const ESM4::Faction* ncr = findFaction("NCRFactionNV");
        ASSERT_NE(ncr, nullptr);
        EXPECT_FALSE(ncr->mRelations.empty());
    }
}
