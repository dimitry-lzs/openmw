#include "falloutactorvalues.hpp"

#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <variant>

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadclas.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loadgmst.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"

#include "../mwclass/esm4creature.hpp"
#include "../mwclass/esm4npc.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/ptr.hpp"

#include "falloutperks.hpp"

namespace MWMechanics::FalloutActorValues
{
    namespace
    {
        /// The game's own player record. Its level is the player's level, which
        /// is what PC-level-multiplied records scale with.
        constexpr std::uint32_t sPlayerRecord = 0x00000007;

        struct State
        {
            const MWWorld::ESMStore* mStore = nullptr;
            FalloutAV::Settings mSettings;
            bool mSettingsRead = false;
            FalloutAV::Sheet mPlayer;
            bool mPlayerMade = false;
            /// What the other sheets read the player's level from.
            int mPlayerLevel = 1;
            Stats mStats;
        };

        State& state()
        {
            static State instance;
            const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();
            if (instance.mStore != store)
            {
                // A different set of game files: nothing read from the old one holds.
                instance.mStore = store;
                instance.mSettingsRead = false;
                instance.mPlayerMade = false;
            }
            return instance;
        }

        void readSettings(State& s)
        {
            if (s.mSettingsRead)
                return;
            s.mSettingsRead = true;
            s.mSettings = FalloutAV::Settings();
            if (s.mStore == nullptr)
                return;
            std::unordered_map<std::string, float, Misc::StringUtils::CiHash, Misc::StringUtils::CiEqual> values;
            for (const ESM4::GameSetting& setting : s.mStore->get<ESM4::GameSetting>())
            {
                if (const float* f = std::get_if<float>(&setting.mData))
                    values[setting.mEditorId] = *f;
                else if (const std::int32_t* i = std::get_if<std::int32_t>(&setting.mData))
                    values[setting.mEditorId] = static_cast<float>(*i);
                else if (const std::uint32_t* u = std::get_if<std::uint32_t>(&setting.mData))
                    values[setting.mEditorId] = static_cast<float>(*u);
            }
            const int found = s.mSettings.load([&](std::string_view name) -> std::optional<float> {
                const auto it = values.find(std::string(name));
                if (it == values.end())
                    return std::nullopt;
                return it->second;
            });
            Log(Debug::Info) << "Fallout actor values: " << found << " of the formulas' settings from " << values.size()
                             << " numeric game settings, the executable's defaults for the rest";
        }

        void makePlayer(State& s)
        {
            if (s.mPlayerMade)
                return;
            s.mPlayerMade = true;
            readSettings(s);
            s.mPlayer = FalloutAV::Sheet();
            s.mPlayerLevel = 1;
            if (s.mStore == nullptr)
                return;
            // FormId 00000007 of the first master, whichever content file index it was
            // given in this load order.
            const ESM4::Npc* record = nullptr;
            for (const ESM4::Npc& npc : s.mStore->get<ESM4::Npc>())
                if (npc.mId.mIndex == sPlayerRecord
                    && (record == nullptr || npc.mId.mContentFile < record->mId.mContentFile))
                    record = &npc;
            if (record == nullptr)
            {
                Log(Debug::Warning) << "Fallout actor values: no player record (NPC_ 00000007), the player has none";
                return;
            }
            FalloutAV::NpcRecords records{ record, record, record, nullptr };
            records.mClass = s.mStore->get<ESM4::Class>().search(record->mClass);
            s.mPlayer = FalloutAV::Sheet(FalloutAV::makeNpcProfile(records, true, 1, s.mSettings), s.mSettings);
            s.mPlayerLevel = std::max(s.mPlayer.getLevel(), 1);
            Log(Debug::Info) << "Fallout actor values: the player's from " << record->mEditorId << " ("
                             << ESM::RefId(record->mId) << "), level " << s.mPlayerLevel << ", health "
                             << s.mPlayer.getCurrent(FalloutAV::Health);
        }

        bool isPlayer(const MWWorld::Ptr& ptr)
        {
            return !ptr.isEmpty() && ptr == MWBase::Environment::get().getWorld()->getPlayerPtr();
        }

        template <class Make>
        FalloutAV::Sheet timed(Make&& make)
        {
            State& s = state();
            readSettings(s);
            makePlayer(s);
            const auto start = std::chrono::steady_clock::now();
            FalloutAV::Sheet sheet = make(s);
            sheet.setPlayerLevelSource(&s.mPlayerLevel);
            s.mStats.mMicroseconds
                += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
            ++s.mStats.mSheets;
            return sheet;
        }

        std::string formatValue(float value)
        {
            std::ostringstream out;
            if (value == std::floor(value) && std::abs(value) < 1e7f)
                out << static_cast<long long>(value);
            else
                out << std::setprecision(4) << value;
            return out.str();
        }
    }

    std::optional<int> findCode(std::string_view name)
    {
        if (const std::optional<FalloutAV::Code> code = FalloutAV::findByName(name))
            return *code;
        return std::nullopt;
    }

    FalloutAV::Sheet* getSheet(const MWWorld::Ptr& ptr)
    {
        if (ptr.isEmpty())
            return nullptr;
        if (isPlayer(ptr))
            return &getPlayerSheet();
        const unsigned int type = ptr.getType();
        if (type == ESM4::Npc::sRecordId)
            return &MWClass::ESM4Npc::getActorValues(ptr);
        if (type == ESM4::Creature::sRecordId)
            return &MWClass::ESM4Creature::getActorValues(ptr);
        return nullptr;
    }

    float getCurrent(const MWWorld::Ptr& ptr, int code)
    {
        const FalloutAV::Sheet* sheet = getSheet(ptr);
        return sheet == nullptr ? 0.f : sheet->getCurrent(code);
    }

    float getBase(const MWWorld::Ptr& ptr, int code)
    {
        const FalloutAV::Sheet* sheet = getSheet(ptr);
        return sheet == nullptr ? 0.f : std::floor(sheet->getBase(code));
    }

    float getPermanent(const MWWorld::Ptr& ptr, int code)
    {
        const FalloutAV::Sheet* sheet = getSheet(ptr);
        return sheet == nullptr ? 0.f : sheet->getPermanent(code);
    }

    int getLevel(const MWWorld::Ptr& ptr)
    {
        const FalloutAV::Sheet* sheet = getSheet(ptr);
        return sheet == nullptr ? 0 : sheet->getLevel();
    }

    float getHealthFraction(const MWWorld::Ptr& ptr)
    {
        const FalloutAV::Sheet* sheet = getSheet(ptr);
        if (sheet == nullptr)
            return 0.f;
        // The base is the whole number the game reads with GetBaseActorValue.
        const float base = std::floor(sheet->getBase(FalloutAV::Health));
        if (base == 0.f)
            return 1.f;
        return sheet->getCurrent(FalloutAV::Health) / base;
    }

    const FalloutAV::Settings& getSettings()
    {
        State& s = state();
        readSettings(s);
        return s.mSettings;
    }

    FalloutAV::Sheet& getPlayerSheet()
    {
        State& s = state();
        makePlayer(s);
        return s.mPlayer;
    }

    int getPlayerLevel()
    {
        return getPlayerSheet().getLevel();
    }

    void rewardExperience(int amount)
    {
        State& s = state();
        makePlayer(s);
        FalloutAV::Sheet& player = s.mPlayer;
        // Adjust Experience Points, rounded up, nothing at the last level and
        // never past its experience (CharacterProgression::RewardExperience).
        const int gained = FalloutPerks::get().rewardedExperience(
            amount, static_cast<int>(player.getCurrent(FalloutAV::XP)), player.getLevel());
        // Experience lives in the permanent layer, where scripts cannot reach
        // (XP is locked to SetAV and the rest).
        player.modify(FalloutAV::XP, static_cast<float>(gained));
        const int experience = static_cast<int>(player.getCurrent(FalloutAV::XP));
        Log(Debug::Info) << "Fallout actor values: the player gains " << gained << " XP, now " << experience
                         << " at level " << player.getLevel();
        while (player.getLevel() < s.mSettings.mMaxCharacterLevel
            && experience >= FalloutAV::requiredExperience(player.getLevel() + 1, s.mSettings))
        {
            const int level = player.getLevel() + 1;
            player.setLevel(level);
            s.mPlayerLevel = level;
            Log(Debug::Info) << "Fallout actor values: the player reaches level " << level << " ("
                             << FalloutAV::requiredExperience(level, s.mSettings) << " XP), health "
                             << player.getCurrent(FalloutAV::Health);
            // The level-up (skill points, a perk) waits for the level-up menu.
            FalloutPerks::get().onPlayerLevelUp(level);
        }
    }

    void rewardKarma(float amount)
    {
        FalloutAV::Sheet& player = getPlayerSheet();
        player.modify(FalloutAV::Karma, amount);
        Log(Debug::Info) << "Fallout actor values: the player's karma changes by " << amount << " to "
                         << player.getCurrent(FalloutAV::Karma);
    }

    void resetPlayer()
    {
        state().mPlayerMade = false;
    }

    FalloutAV::Sheet makeNpcSheet(const FalloutAV::NpcRecords& records)
    {
        return timed([&](State& s) {
            return FalloutAV::Sheet(
                FalloutAV::makeNpcProfile(records, false, s.mPlayerLevel, s.mSettings), s.mSettings);
        });
    }

    FalloutAV::Sheet makeCreatureSheet(const FalloutAV::CreatureRecords& records)
    {
        return timed([&](State& s) {
            return FalloutAV::Sheet(FalloutAV::makeCreatureProfile(records, s.mPlayerLevel), s.mSettings);
        });
    }

    std::string describe(const MWWorld::Ptr& ptr)
    {
        const FalloutAV::Sheet* sheet = getSheet(ptr);
        if (sheet == nullptr)
            return "no actor values";
        std::ostringstream out;
        const char* kind = sheet->getProfile().mKind == FalloutAV::ActorKind::Player
            ? "player"
            : (sheet->getProfile().mKind == FalloutAV::ActorKind::Creature ? "creature" : "npc");
        out << kind << ", level " << sheet->getLevel() << (sheet->getProfile().mAutoCalc ? ", auto-calculated" : "");
        for (int code = 0; code < FalloutAV::sCount; ++code)
        {
            const float base = sheet->getBase(code);
            const float permanent = sheet->getModifier(FalloutAV::Layer::Permanent, code);
            const float temporary = sheet->getModifier(FalloutAV::Layer::Temporary, code);
            const float damage = sheet->getModifier(FalloutAV::Layer::Damage, code);
            const float current = sheet->getCurrent(code);
            // The values every actor has are listed; the rest only once they move.
            const bool always = code <= FalloutAV::DamageThreshold
                && (FalloutAV::isAttribute(code) || FalloutAV::isSkill(code)
                    || (code >= FalloutAV::ActionPoints && code <= FalloutAV::XP) || code == FalloutAV::UnarmedDamage
                    || code <= FalloutAV::Mood || code == FalloutAV::Assistance);
            if (!always && base == 0.f && permanent == 0.f && temporary == 0.f && damage == 0.f)
                continue;
            out << "\n" << code << " " << FalloutAV::getName(code) << ": base " << formatValue(base);
            const std::optional<float> derived = sheet->isDerivedFor(code)
                    && !(sheet->getProfile().mKind == FalloutAV::ActorKind::Creature
                        && FalloutAV::hasFlag(code, FalloutAV::Flag::CreatureRecordValue))
                ? sheet->derive(code)
                : std::nullopt;
            if (derived)
                out << " (derived " << formatValue(*derived) << ", record " << formatValue(sheet->getRecordValue(code))
                    << ")";
            if (permanent != 0.f)
                out << " permanent " << formatValue(permanent);
            if (temporary != 0.f)
                out << " temporary " << formatValue(temporary);
            if (damage != 0.f)
                out << " damage " << formatValue(damage);
            out << " = " << formatValue(current);
        }
        return out.str();
    }

    const Stats& getStats()
    {
        return state().mStats;
    }
}
