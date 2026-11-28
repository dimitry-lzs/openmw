#include "falloutchargenservices.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <istream>
#include <map>
#include <set>

#include <zlib.h>

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadgmst.hpp>
#include <components/esm4/loadperk.hpp>
#include <components/falloutav/actorvalue.hpp>
#include <components/falloutav/formulas.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/falloutactorvalues.hpp"

#include "../mwscript/falloutchargen.hpp"
#include "../mwscript/falloutscripts.hpp"

#include "../mwworld/esmstore.hpp"

namespace MWGui::FalloutChargenServices
{
    namespace
    {
        namespace AV = MWMechanics::FalloutActorValues;

        /// What the provisional bodies read of a PERK record, which the ESM4
        /// loader does not keep yet (the perks target extends it): DATA and
        /// the GetIsSex items of its conditions.
        struct PerkData
        {
            bool mTrait = false;
            int mLevel = 0;
            int mRanks = 1;
            bool mPlayable = false;
            bool mHidden = false;
            /// GetIsSex items: the sex asked about, the comparison, the value.
            struct SexTest
            {
                int mSex = 0;
                int mOperator = 0;
                float mValue = 1.f;
            };
            std::vector<SexTest> mSexTests;
        };

        /// Provisional state: what the perks runtime will keep.
        struct State
        {
            bool mPerkDataRead = false;
            std::map<std::string, PerkData, Misc::StringUtils::CiComp> mPerkData;
            std::map<ESM::RefId, int> mRanks;
            bool mTagsRead = false;
            std::set<int> mTags;
            std::optional<int> mLevelsDone;
        };

        State& state()
        {
            static State s;
            return s;
        }

        const MWWorld::ESMStore& store()
        {
            return MWBase::Environment::get().getWorld()->getStore();
        }

        std::optional<std::int32_t> intSetting(std::string_view name)
        {
            for (const ESM4::GameSetting& setting : store().get<ESM4::GameSetting>())
                if (Misc::StringUtils::ciEqual(setting.mEditorId, name))
                {
                    if (const auto* value = std::get_if<std::int32_t>(&setting.mData))
                        return *value;
                    if (const auto* value = std::get_if<std::uint32_t>(&setting.mData))
                        return static_cast<std::int32_t>(*value);
                    if (const auto* value = std::get_if<bool>(&setting.mData))
                        return *value ? 1 : 0;
                    if (const auto* value = std::get_if<float>(&setting.mData))
                        return static_cast<std::int32_t>(*value);
                }
            return std::nullopt;
        }

        std::uint32_t readU32(const char* data)
        {
            std::uint32_t value;
            std::memcpy(&value, data, sizeof(value));
            return value;
        }

        std::uint16_t readU16(const char* data)
        {
            std::uint16_t value;
            std::memcpy(&value, data, sizeof(value));
            return value;
        }

        void readPerkRecord(std::string_view data, State& s)
        {
            std::string editorId;
            PerkData perk;
            std::size_t pos = 0;
            std::optional<std::uint32_t> bigSize;
            while (pos + 6 <= data.size())
            {
                const std::string_view type = data.substr(pos, 4);
                std::size_t size = readU16(data.data() + pos + 4);
                pos += 6;
                if (bigSize)
                {
                    size = *bigSize;
                    bigSize.reset();
                }
                if (pos + size > data.size())
                    break;
                const char* sub = data.data() + pos;
                if (type == "XXXX" && size >= 4)
                    bigSize = readU32(sub);
                else if (type == "EDID")
                    editorId.assign(sub, strnlen(sub, size));
                else if (type == "DATA" && size >= 5)
                {
                    perk.mTrait = sub[0] != 0;
                    perk.mLevel = static_cast<unsigned char>(sub[1]);
                    perk.mRanks = static_cast<unsigned char>(sub[2]);
                    perk.mPlayable = sub[3] != 0;
                    perk.mHidden = sub[4] != 0;
                }
                // Only DATA of the perk itself: the entries' own DATA come
                // after a PRKE.
                else if (type == "PRKE")
                    break;
                else if (type == "CTDA" && size >= 16 && readU16(sub + 8) == 70) // GetIsSex
                {
                    float value;
                    std::memcpy(&value, sub + 4, sizeof(value));
                    perk.mSexTests.push_back(
                        { static_cast<int>(readU32(sub + 12)), static_cast<unsigned char>(sub[0]) >> 5, value });
                }
                pos += size;
            }
            if (!editorId.empty())
                s.mPerkData[editorId] = perk;
        }

        /// Provisional: reads the PERK group of each ESM4 content file in the
        /// VFS. Only the top-level groups are walked, so this touches little
        /// of the file.
        void readPerkData(State& s)
        {
            s.mPerkDataRead = true;
            const VFS::Manager* vfs = MWBase::Environment::get().getResourceSystem()->getVFS();
            for (const std::string& name : MWBase::Environment::get().getWorld()->getContentFiles())
            {
                const VFS::Path::Normalized path(name);
                if (!vfs->exists(path))
                    continue;
                Files::IStreamPtr stream = vfs->get(path);
                char header[24];
                if (!stream->read(header, sizeof(header)) || std::memcmp(header, "TES4", 4) != 0)
                    continue;
                stream->seekg(readU32(header + 4), std::ios::cur);
                while (stream->read(header, sizeof(header)))
                {
                    if (std::memcmp(header, "GRUP", 4) != 0)
                        break;
                    const std::uint32_t groupSize = readU32(header + 4);
                    if (groupSize < sizeof(header))
                        break;
                    if (std::memcmp(header + 8, "PERK", 4) != 0)
                    {
                        stream->seekg(groupSize - sizeof(header), std::ios::cur);
                        continue;
                    }
                    std::uint32_t left = groupSize - sizeof(header);
                    while (left >= sizeof(header) && stream->read(header, sizeof(header)))
                    {
                        const std::uint32_t size = readU32(header + 4);
                        const std::uint32_t flags = readU32(header + 8);
                        std::string data(size, '\0');
                        if (!stream->read(data.data(), size))
                            break;
                        left -= std::min<std::uint32_t>(left, sizeof(header) + size);
                        if (flags & 0x00040000 && size >= 4)
                        {
                            uLongf length = readU32(data.data());
                            std::string inflated(length, '\0');
                            if (uncompress(reinterpret_cast<Bytef*>(inflated.data()), &length,
                                    reinterpret_cast<const Bytef*>(data.data() + 4), size - 4)
                                != Z_OK)
                                continue;
                            data = std::move(inflated);
                        }
                        readPerkRecord(data, s);
                    }
                    break;
                }
            }
            Log(Debug::Info) << "Fallout chargen: provisional PERK data read for " << s.mPerkData.size() << " perks";
        }

        const PerkData* perkData(const ESM4::Perk& perk)
        {
            State& s = state();
            if (!s.mPerkDataRead)
                readPerkData(s);
            const auto found = s.mPerkData.find(perk.mEditorId);
            return found == s.mPerkData.end() ? nullptr : &found->second;
        }

        bool sexTestsPass(const PerkData& data)
        {
            const int sex = static_cast<int>(
                MWBase::Environment::get().getScriptManager()->getFalloutScripts().getChargen().getPlayerSex());
            for (const PerkData::SexTest& test : data.mSexTests)
            {
                const float result = sex == test.mSex ? 1.f : 0.f;
                bool pass = false;
                switch (test.mOperator)
                {
                    case 0:
                        pass = result == test.mValue;
                        break;
                    case 1:
                        pass = result != test.mValue;
                        break;
                    case 2:
                        pass = result > test.mValue;
                        break;
                    case 3:
                        pass = result >= test.mValue;
                        break;
                    case 4:
                        pass = result < test.mValue;
                        break;
                    case 5:
                        pass = result <= test.mValue;
                        break;
                }
                if (!pass)
                    return false;
            }
            return true;
        }

        /// The perks a menu lists: those of the kind asked for that the
        /// player could take another rank of, playable, of the player's sex
        /// where they ask; each available when the player's level reaches
        /// its own. Provisional: the rest of each perk's conditions is not
        /// evaluated here (the perks runtime will).
        std::vector<PerkInfo> listPerks(bool traits)
        {
            std::vector<PerkInfo> list;
            const int level = AV::getPlayerLevel();
            const bool hideUnavailable = intSetting("bHideUnavailablePerks").value_or(0) != 0;
            for (const ESM4::Perk& perk : store().get<ESM4::Perk>())
            {
                const PerkData* data = perkData(perk);
                if (data == nullptr || data->mTrait != traits || data->mLevel <= 0 || !data->mPlayable)
                    continue;
                const ESM::RefId id = ESM::RefId::formIdRefId(perk.mId);
                const int rank = getPerkRank(id);
                if (rank >= data->mRanks || !sexTestsPass(*data))
                    continue;
                PerkInfo info{ id, perk.mFullName, data->mLevel, rank, data->mRanks, data->mLevel <= level, {} };
                if (!info.mAvailable)
                    info.mWhyNot = "needs level " + std::to_string(data->mLevel);
                if (hideUnavailable && !info.mAvailable)
                    continue;
                list.push_back(std::move(info));
            }
            return list;
        }

        void readTags(State& s)
        {
            if (s.mTagsRead)
                return;
            s.mTagsRead = true;
            const FalloutAV::Profile& profile = AV::getPlayerSheet().getProfile();
            for (int i = 0; i < FalloutAV::sSkillCount; ++i)
                if (profile.mTagSkills[i])
                    s.mTags.insert(FalloutAV::sFirstSkill + i);
        }
    }

    float getBase(int code)
    {
        return AV::getPlayerSheet().getBase(code);
    }

    float getPermanent(int code)
    {
        return AV::getPlayerSheet().getPermanent(code);
    }

    void setBase(int code, float value)
    {
        AV::getPlayerSheet().setBase(code, value);
    }

    std::vector<PerkInfo> listTraits()
    {
        return listPerks(true);
    }

    std::vector<PerkInfo> listLevelUpPerks()
    {
        return listPerks(false);
    }

    void addPerk(const ESM::RefId& perk)
    {
        const int rank = ++state().mRanks[perk];
        Log(Debug::Info) << "Fallout chargen: the player takes " << perk.toDebugString() << " (rank " << rank
                         << "; provisional: its effects belong to the perks runtime)";
    }

    void removePerk(const ESM::RefId& perk)
    {
        state().mRanks.erase(perk);
        Log(Debug::Info) << "Fallout chargen: the player loses " << perk.toDebugString() << " (provisional)";
    }

    int getPerkRank(const ESM::RefId& perk)
    {
        const auto found = state().mRanks.find(perk);
        return found == state().mRanks.end() ? 0 : found->second;
    }

    void setTagSkill(int skill, bool tagged)
    {
        State& s = state();
        readTags(s);
        if (tagged)
            s.mTags.insert(skill);
        else
            s.mTags.erase(skill);
        Log(Debug::Info) << "Fallout chargen: " << FalloutAV::getName(skill) << (tagged ? " tagged" : " untagged")
                         << " (provisional: the tag bonus on the value belongs to the perks runtime)";
    }

    bool isTagSkill(int skill)
    {
        State& s = state();
        readTags(s);
        return s.mTags.count(skill) != 0;
    }

    int getTagSkillCount()
    {
        State& s = state();
        readTags(s);
        return static_cast<int>(s.mTags.size());
    }

    std::optional<PendingLevelUp> getPendingLevelUp()
    {
        // Provisional: the actor values runtime raises the level as soon as
        // the experience is there; the levels it has raised that no menu has
        // seen yet are the pending level-ups, one menu each.
        State& s = state();
        const int level = AV::getPlayerLevel();
        if (!s.mLevelsDone)
            s.mLevelsDone = level;
        if (level <= *s.mLevelsDone)
            return std::nullopt;
        PendingLevelUp pending;
        pending.mLevel = *s.mLevelsDone + 1;
        const int intelligence = static_cast<int>(getPermanent(FalloutAV::Intelligence));
        pending.mSkillPoints = FalloutAV::levelUpSkillPoints(intelligence, pending.mLevel);
        const int perLevel = std::max(intSetting("iLevelsPerPerk").value_or(2), 1);
        pending.mPerkDue = pending.mLevel % perLevel == 0;
        return pending;
    }

    void completeLevelUp(const LevelUpChoices& choices)
    {
        for (const auto& [skill, value] : choices.mSkills)
            setBase(skill, getBase(skill) + (static_cast<float>(value) - getPermanent(skill)));
        if (choices.mPerk)
            addPerk(*choices.mPerk);
        State& s = state();
        if (s.mLevelsDone)
            ++*s.mLevelsDone;
    }

    void reset()
    {
        State& s = state();
        s.mRanks.clear();
        s.mTags.clear();
        s.mTagsRead = false;
        s.mLevelsDone.reset();
    }
}
