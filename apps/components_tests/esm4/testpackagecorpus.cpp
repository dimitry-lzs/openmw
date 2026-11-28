// Reads FalloutNV.esm when OPENFALLOUT_DATA_DIR points at it and checks the
// PACK loader against what the census (workspace
// tools/fnv-packages-census.py) counts in the file. Skips itself otherwise.
#include <components/esm4/loadpack.hpp>
#include <components/esm4/reader.hpp>
#include <components/esm4/readerutils.hpp>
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
        std::map<std::string, ESM4::AIPackage> mPackages;
        std::size_t mRecords = 0;
        std::map<int, int> mTypes;
        int mSchedules = 0;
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
                    if (r.hdr().record.typeId != ESM4::REC_PACK)
                        return false;
                    r.getRecordData();
                    ESM4::AIPackage package;
                    package.load(r);
                    ++c.mRecords;
                    ++c.mTypes[package.mData.type];
                    c.mSchedules += package.mHasSchedule ? 1 : 0;
                    c.mPackages.emplace(package.mEditorId, std::move(package));
                    return true;
                },
                [](ESM4::Reader&) {});
            c.mLoaded = true;
            return c;
        }();
        return result;
    }

    const ESM4::AIPackage& find(std::string_view editorId)
    {
        static const ESM4::AIPackage none{};
        const auto found = corpus().mPackages.find(std::string(editorId));
        return found == corpus().mPackages.end() ? none : found->second;
    }

    TEST(FalloutPackageCorpusTest, every_package_loads_with_a_known_type)
    {
        if (!corpus().mLoaded)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR not set";
        EXPECT_EQ(corpus().mRecords, 4163u);
        std::map<int, int> types = corpus().mTypes;
        EXPECT_EQ(corpus().mSchedules, 4163);
        EXPECT_EQ(types.rbegin()->first, ESM4::AIPackage::Type_UseWeapon);
        EXPECT_EQ(types[ESM4::AIPackage::Type_Travel], 1260);
        EXPECT_EQ(types[ESM4::AIPackage::Type_Sandbox], 753);
        EXPECT_EQ(types[ESM4::AIPackage::Type_Patrol], 505);
        EXPECT_EQ(types[ESM4::AIPackage::Type_Sleep], 390);
        EXPECT_EQ(types[ESM4::AIPackage::Type_Dialogue], 332);
        EXPECT_EQ(types[ESM4::AIPackage::Type_Escort], 12);
    }

    TEST(FalloutPackageCorpusTest, doc_mitchells_packages)
    {
        if (!corpus().mLoaded)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR not set";
        // His fallback: travel to the chair beside the bed (Chair01F 0x1059b0).
        const ESM4::AIPackage& first = find("VCG01DocMitchellFirstPosition");
        EXPECT_EQ(first.mData.type, ESM4::AIPackage::Type_Travel);
        EXPECT_EQ(first.mLocation.type, ESM4::AIPackage::Location_NearReference);
        EXPECT_EQ(first.mLocation.location, 0x1059b0u);
        EXPECT_TRUE(first.hasFlag(ESM4::AIPackage::Flag_MustComplete));
        EXPECT_TRUE(first.mConditions.empty());
        // Stage 55: GetStage VCG01 >= 55.
        const ESM4::AIPackage& tester = find("VCG01DocMitchellTravelToPlayerAtTester");
        ASSERT_EQ(tester.mConditions.size(), 1u);
        EXPECT_EQ(tester.mConditions[0].mFunction, 58);
        EXPECT_FLOAT_EQ(tester.mConditions[0].mValue, 55.f);
        // The skull test spot's end script.
        EXPECT_EQ(find("VCG01DocMitchellTravelToSkullTestSpot").mOnEnd.mScriptSource, "DocMitchellREF.Look player");
        const ESM4::AIPackage& sandbox = find("VCG01DocMitchellSandbox");
        EXPECT_EQ(sandbox.mLocation.type, ESM4::AIPackage::Location_NearCurrentLocation);
        EXPECT_EQ(sandbox.mLocation.radius, 1024);
        EXPECT_TRUE(sandbox.hasFlag(ESM4::AIPackage::Flag_ContinueIfPcNear));
    }

    TEST(FalloutPackageCorpusTest, schedules_and_targets)
    {
        if (!corpus().mLoaded)
            GTEST_SKIP() << "OPENFALLOUT_DATA_DIR not set";
        const ESM4::AIPackage& bar = find("GSTrudyAtBarPackage8x12");
        EXPECT_EQ(bar.mSchedule.time, 8);
        EXPECT_EQ(bar.mSchedule.duration, 12u);
        EXPECT_EQ(bar.mSchedule.month, 0xff);
        const ESM4::AIPackage& ringo = find("GSRingoSleepPackage22x8");
        EXPECT_EQ(ringo.mData.type, ESM4::AIPackage::Type_Sleep);
        EXPECT_EQ(ringo.mSchedule.time, 22);
        EXPECT_EQ(ringo.mSchedule.duration, 8u);
        EXPECT_EQ(ringo.mLocation.type, ESM4::AIPackage::Location_InCell);
        // Dialogue packages aim at the player (PlayerRef, 0x14).
        const ESM4::AIPackage& sunny = find("SunnyMeetPlayerDialoguePackage");
        EXPECT_EQ(sunny.mTarget.type, ESM4::AIPackage::Target_Reference);
        EXPECT_EQ(sunny.mTarget.target, 0x14u);
        EXPECT_TRUE(sunny.mHasDialogueData);
        // Eat packages name an object type, kept raw.
        const ESM4::AIPackage& eat = find("EasyPeteEat12x2");
        EXPECT_EQ(eat.mTarget.type, ESM4::AIPackage::Target_ObjectType);
    }
}
