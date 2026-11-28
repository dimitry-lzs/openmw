// Reads FalloutNV.esm when OPENFALLOUT_DATA_DIR points at it, and checks the
// stat loaders, the actor value names and the auto-calculation against what the
// game's own records say. Skips itself when the data is absent.
#include <components/esm4/loadclas.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loadgmst.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/reader.hpp>
#include <components/esm4/readerutils.hpp>
#include <components/falloutav/actorvalue.hpp>
#include <components/falloutav/formulas.hpp>
#include <components/falloutav/profile.hpp>
#include <components/falloutav/sheet.hpp>
#include <components/files/openfile.hpp>
#include <components/misc/strings/lower.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <variant>

namespace
{
    using namespace FalloutAV;

    struct Corpus
    {
        std::map<std::uint32_t, ESM4::Npc> mNpcs;
        std::map<std::uint32_t, ESM4::Creature> mCreatures;
        std::map<std::uint32_t, ESM4::Class> mClasses;
        std::map<std::string, float, std::less<>> mSettings;
        std::map<std::uint32_t, std::string> mAvif;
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
                    if (type == ESM4::REC_NPC_)
                    {
                        r.getRecordData();
                        ESM4::Npc npc;
                        npc.load(r);
                        c.mNpcs.emplace(npc.mId.toUint32(), std::move(npc));
                        return true;
                    }
                    if (type == ESM4::REC_CREA)
                    {
                        r.getRecordData();
                        ESM4::Creature creature;
                        creature.load(r);
                        c.mCreatures.emplace(creature.mId.toUint32(), std::move(creature));
                        return true;
                    }
                    if (type == ESM4::REC_CLAS)
                    {
                        r.getRecordData();
                        ESM4::Class cls;
                        cls.load(r);
                        c.mClasses.emplace(cls.mId.toUint32(), std::move(cls));
                        return true;
                    }
                    if (type == ESM4::REC_GMST)
                    {
                        r.getRecordData();
                        ESM4::GameSetting setting;
                        setting.load(r);
                        if (const float* f = std::get_if<float>(&setting.mData))
                            c.mSettings[setting.mEditorId] = *f;
                        else if (const std::int32_t* i = std::get_if<std::int32_t>(&setting.mData))
                            c.mSettings[setting.mEditorId] = static_cast<float>(*i);
                        return true;
                    }
                    if (type == ESM4::REC_AVIF)
                    {
                        r.getRecordData();
                        while (r.getSubRecordHeader())
                        {
                            if (r.subRecordHeader().typeId == ESM::fourCC("EDID"))
                                r.getZString(c.mAvif[r.getFormIdFromHeader().toUint32()]);
                            else
                                r.skipSubRecordData();
                        }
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

    Settings settings()
    {
        Settings s;
        s.load([](std::string_view name) -> std::optional<float> {
            const auto it = corpus().mSettings.find(name);
            if (it == corpus().mSettings.end())
                return std::nullopt;
            return it->second;
        });
        return s;
    }

#define REQUIRE_CORPUS()                                                                                               \
    if (!corpus().mLoaded)                                                                                             \
    GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm"

    TEST(FalloutAVCorpusTest, everyStatSubrecordIsRead)
    {
        REQUIRE_CORPUS();
        // tools/fnv-actor-values-census.py sizes: every NPC_ and CREA carries all of them
        EXPECT_EQ(corpus().mNpcs.size(), 3816u);
        EXPECT_EQ(corpus().mCreatures.size(), 1578u);
        EXPECT_EQ(corpus().mClasses.size(), 74u);
        for (const auto& [id, npc] : corpus().mNpcs)
        {
            EXPECT_TRUE(npc.mHasFo3Data) << npc.mEditorId;
            EXPECT_TRUE(npc.mHasFo3Skills) << npc.mEditorId;
            EXPECT_TRUE(npc.mHasFo3AIData) << npc.mEditorId;
        }
        for (const auto& [id, creature] : corpus().mCreatures)
        {
            EXPECT_TRUE(creature.mHasFo3Data) << creature.mEditorId;
            EXPECT_TRUE(creature.mHasFo3AIData) << creature.mEditorId;
        }
        for (const auto& [id, cls] : corpus().mClasses)
            EXPECT_TRUE(cls.mHasFo3Data) << cls.mEditorId;
    }

    TEST(FalloutAVCorpusTest, theNamesAreTheMasterFilesAvifEditorIds)
    {
        REQUIRE_CORPUS();
        ASSERT_EQ(corpus().mAvif.size(), 64u);
        int matched = 0;
        for (int code = 0; code < sCount; ++code)
        {
            const auto it = corpus().mAvif.find(getAvifFormId(code));
            if (it == corpus().mAvif.end())
                continue;
            // The executable renamed three of Fallout 3's: its names are the ones scripts use.
            if (code == Guns)
                EXPECT_EQ(it->second, "AVSmallGuns");
            else if (code == Survival)
                EXPECT_EQ(it->second, "AVThrowing");
            else if (code == Turbo)
                EXPECT_EQ(it->second, "AVDetectLifeRange");
            else
            {
                EXPECT_EQ(it->second, "AV" + std::string(getName(code))) << code;
                ++matched;
            }
        }
        EXPECT_EQ(matched, 61);
    }

    TEST(FalloutAVCorpusTest, theSettingsAreTheMasterFiles)
    {
        REQUIRE_CORPUS();
        const Settings s = settings();
        EXPECT_EQ(s.mHealthEnduranceMult, 20.f);
        EXPECT_EQ(s.mActionPointsMult, 3.f);
        EXPECT_EQ(s.mCarryWeightMult, 10.f);
        EXPECT_EQ(s.mTagSkillBonus, 15.f);
        EXPECT_EQ(s.mXPBumpBase, 150);
        EXPECT_EQ(s.mMaxCharacterLevel, 30);
        // not in the master file: the executable's
        EXPECT_EQ(s.mXPBase, 200);
        EXPECT_EQ(s.mSkillPrimaryBonusMult, 2.f);
    }

    TEST(FalloutAVCorpusTest, autoCalcReproducesTheEditorsSkills)
    {
        REQUIRE_CORPUS();
        const Settings s = settings();
        // Every auto-calculated NPC that has its own stats, a level of its own and a
        // class. The game recalculates them when it loads the record; what the
        // editor stored is the same calculation, except for Survival, whose stored
        // values disagree with the executable's Endurance in most records.
        int candidates = 0, specialMatches = 0, skillMatches = 0;
        for (const auto& [id, npc] : corpus().mNpcs)
        {
            const ESM4::ACBS_FO3& acbs = npc.mBaseConfig.fo3;
            if ((acbs.flags & ESM4::Npc::FO3_AutoCalcStats) == 0 || (acbs.flags & ESM4::Npc::FO3_PCLevelMult) != 0
                || (acbs.templateFlags & ESM4::Npc::Template_UseStats) != 0)
                continue;
            const auto cls = corpus().mClasses.find(npc.mClass.toUint32());
            if (cls == corpus().mClasses.end())
                continue;
            ++candidates;
            std::array<int, 7> weights{};
            for (int i = 0; i < 7; ++i)
                weights[i] = cls->second.mAttributeWeights[i];
            std::array<int, 14> stored{};
            for (int i = 0; i < 14; ++i)
                stored[i] = npc.mFo3Skills.mValues[i];
            const AutoCalcStats calculated
                = autoCalcStats(weights, cls->second.mFo3Data.mTagSkills, stored, acbs.levelOrMult, false, s);
            bool special = true;
            for (int i = 0; i < 7; ++i)
                special = special && calculated.mSpecial[i] == npc.mFo3Data.mSpecial[i];
            if (!special)
                continue;
            ++specialMatches;
            bool skills = true;
            for (int i = 0; i < 14; ++i)
                if (sFirstSkill + i != Survival)
                    skills = skills && calculated.mSkills[i] == stored[i];
            skillMatches += skills;
        }
        // Counted with the same rules by a prototype of the calculation
        EXPECT_EQ(candidates, 863);
        EXPECT_EQ(specialMatches, 816);
        EXPECT_GE(skillMatches, 790);
    }

    TEST(FalloutAVCorpusTest, realActors)
    {
        REQUIRE_CORPUS();
        const Settings s = settings();
        const auto& npcs = corpus().mNpcs;
        const auto& classes = corpus().mClasses;

        const ESM4::Npc& doc = npcs.at(0x104c0c);
        Sheet docSheet(makeNpcProfile({ &doc, &doc, &doc, &classes.at(doc.mClass.toUint32()) }, false, 1, s), s);
        EXPECT_EQ(docSheet.getBase(Health), 65.f);
        EXPECT_EQ(docSheet.getBase(Medicine), 33.f); // stored, not derived
        EXPECT_EQ(docSheet.getBase(EnergyWeapons), 50.f);
        EXPECT_EQ(docSheet.getBase(Intelligence), 7.f);
        EXPECT_EQ(docSheet.getBase(Karma), 500.f);

        const ESM4::Npc& sunny = npcs.at(0x104e84);
        Sheet sunnySheet(
            makeNpcProfile({ &sunny, &sunny, &sunny, &classes.at(sunny.mClass.toUint32()) }, false, 1, s), s);
        EXPECT_EQ(sunnySheet.getBase(Guns), 35.f);
        EXPECT_EQ(sunnySheet.getBase(Survival), 12.f);
        // auto-calculated: 70 + (4 - 1) * 5 + (2 - 1) * 5
        EXPECT_EQ(sunnySheet.getBase(Health), 90.f);

        const ESM4::Npc& player = npcs.at(0x7);
        Sheet playerSheet(
            makeNpcProfile({ &player, &player, &player, &classes.at(player.mClass.toUint32()) }, true, 1, s), s);
        EXPECT_EQ(playerSheet.getBase(Health), 200.f);
        EXPECT_EQ(playerSheet.getBase(Guns), 15.f);
        EXPECT_EQ(playerSheet.getBase(ActionPoints), 80.f);
        EXPECT_EQ(playerSheet.getLevel(), 1);

        const ESM4::Creature& victor = corpus().mCreatures.at(0x158646);
        Sheet victorSheet(makeCreatureProfile({ &victor, &victor, &victor }, 1), s);
        EXPECT_EQ(victorSheet.getBase(Health), 120.f);
        EXPECT_EQ(victorSheet.getBase(Guns), 80.f);
        EXPECT_EQ(victorSheet.getLevel(), 7);
    }
}
