// Reads FalloutNV.esm when OPENFALLOUT_DATA_DIR points at it and checks the
// PERK loader against what the census (workspace tools/fnv-perks-census.py)
// counts in the file. Skips itself otherwise.
#include <components/esm4/loadperk.hpp>
#include <components/esm4/reader.hpp>
#include <components/esm4/readerutils.hpp>
#include <components/falloutperk/entrypoints.hpp>
#include <components/files/openfile.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

namespace
{
    struct Corpus
    {
        std::map<std::uint32_t, ESM4::Perk> mPerks;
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
                    if (r.hdr().record.typeId != ESM4::REC_PERK)
                        return false;
                    r.getRecordData();
                    ESM4::Perk perk;
                    perk.load(r);
                    c.mPerks.emplace(perk.mId.toUint32(), std::move(perk));
                    return true;
                },
                [](ESM4::Reader&) {});
            c.mLoaded = true;
            return c;
        }();
        return result;
    }

    const ESM4::Perk* find(std::string_view editorId)
    {
        for (const auto& [id, perk] : corpus().mPerks)
            if (perk.mEditorId == editorId)
                return &perk;
        return nullptr;
    }

    TEST(FalloutPerkCorpusTest, counts_match_the_census)
    {
        if (!corpus().mLoaded)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR not set";
        EXPECT_EQ(corpus().mPerks.size(), 176u);
        std::size_t traits = 0, playable = 0, hidden = 0, entries = 0, entryPoints = 0, failed = 0, empty = 0;
        for (const auto& [id, perk] : corpus().mPerks)
        {
            traits += perk.mTrait;
            playable += perk.mPlayable;
            hidden += perk.mHidden;
            failed += perk.mLoadFailed;
            empty += perk.mEntries.empty();
            entries += perk.mEntries.size();
            for (const ESM4::PerkEntry& entry : perk.mEntries)
                if (entry.mType == ESM4::PerkEntry::Type::EntryPoint)
                {
                    ++entryPoints;
                    // Every entry has as many tabs as its entry point has filters.
                    const FalloutPerk::EntryPointInfo* info = FalloutPerk::getEntryPoint(entry.mEntryPoint);
                    ASSERT_NE(info, nullptr) << perk.mEditorId;
                    EXPECT_EQ(entry.mTabs.size(), info->mTabs.size()) << perk.mEditorId;
                }
        }
        EXPECT_EQ(traits, 10u);
        EXPECT_EQ(playable, 101u);
        EXPECT_EQ(hidden, 5u);
        EXPECT_EQ(failed, 0u);
        EXPECT_EQ(empty, 16u);
        EXPECT_EQ(entries, 212u);
        EXPECT_EQ(entryPoints, 143u);
    }

    TEST(FalloutPerkCorpusTest, known_perks)
    {
        if (!corpus().mLoaded)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR not set";
        const ESM4::Perk* toughness = find("Toughness");
        ASSERT_NE(toughness, nullptr);
        EXPECT_EQ(toughness->mRanks, 2);
        EXPECT_EQ(toughness->mLevel, 6);
        ASSERT_EQ(toughness->mEntries.size(), 2u);
        EXPECT_EQ(toughness->mEntries[0].mValue1, 3.f);
        EXPECT_EQ(toughness->mEntries[1].mValue1, 6.f);

        const ESM4::Perk* training = find("IntenseTraining");
        ASSERT_NE(training, nullptr);
        EXPECT_EQ(training->mRanks, 10);
        ASSERT_EQ(training->mEntries.size(), 10u);
        for (std::size_t i = 0; i < 10; ++i)
        {
            EXPECT_EQ(training->mEntries[i].mType, ESM4::PerkEntry::Type::Quest);
            EXPECT_EQ(training->mEntries[i].mRank, i);
            EXPECT_EQ(training->mEntries[i].mStage, 101 + i);
        }

        const ESM4::Perk* widow = find("BlackWidow");
        ASSERT_NE(widow, nullptr);
        EXPECT_EQ(widow->mFullName, "Black Widow");
        ASSERT_EQ(widow->mEntries.size(), 1u);
        EXPECT_EQ(widow->mEntries[0].mEntryPoint, FalloutPerk::EntryPoint::CalculateWeaponDamage);
        EXPECT_FLOAT_EQ(widow->mEntries[0].mValue1, 1.1f);
        ASSERT_EQ(widow->mEntries[0].mTabs.size(), 3u);
        EXPECT_EQ(widow->mEntries[0].mTabs[2].size(), 1u);
    }
}
