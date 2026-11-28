#ifndef GAME_MWMECHANICS_FALLOUTACTORVALUES_H
#define GAME_MWMECHANICS_FALLOUTACTORVALUES_H

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include <components/falloutav/profile.hpp>
#include <components/falloutav/sheet.hpp>

namespace MWWorld
{
    class Ptr;
}

/// Fallout 3/New Vegas actor values for the actors in the world: the NPCs and
/// creatures of ESM4 records, and the player.
///
/// Codes are the game's actor value numbers (FalloutAV::Code), the ones CTDA
/// condition parameters use. The player is not an ESM4 reference in this
/// engine: their values come from the game's own player record (NPC_
/// 00000007, "Player") and live here, for the whole session.
namespace MWMechanics::FalloutActorValues
{
    /// The actor value code a script or condition name stands for.
    std::optional<int> findCode(std::string_view name);

    /// The sheet of an ESM4 NPC, an ESM4 creature or the player; null for
    /// anything else.
    FalloutAV::Sheet* getSheet(const MWWorld::Ptr& ptr);

    /// GetActorValue: base and modifiers. Zero for something with no actor values.
    float getCurrent(const MWWorld::Ptr& ptr, int code);
    /// GetBaseActorValue: the base, a whole number as the game gives it.
    float getBase(const MWWorld::Ptr& ptr, int code);
    /// GetPermanentActorValue: the base and the permanent modifier.
    float getPermanent(const MWWorld::Ptr& ptr, int code);
    /// GetLevel. Zero for something with no actor values.
    int getLevel(const MWWorld::Ptr& ptr);
    /// GetHealthPercentage: current health over base health, 1 when the base is
    /// 0 (the game's Actor::GetHealthPercentage). Zero for something with no
    /// actor values.
    float getHealthFraction(const MWWorld::Ptr& ptr);

    /// The game settings the formulas read, from the loaded game files.
    const FalloutAV::Settings& getSettings();

    FalloutAV::Sheet& getPlayerSheet();
    int getPlayerLevel();
    /// RewardXP: experience for the player, through the perks' Adjust
    /// Experience Points. Reaching the next threshold levels the player up and
    /// leaves a level-up pending in MWMechanics::FalloutPerks (skill points, a
    /// perk) for the level-up menu.
    void rewardExperience(int amount);
    /// RewardKarma: karma for the player, which scripts may not set directly.
    void rewardKarma(float amount);
    /// A new game or a load: the player's values start again from the record.
    void resetPlayer();

    /// Built when an actor's custom data is: the sheet of an NPC or a creature.
    FalloutAV::Sheet makeNpcSheet(const FalloutAV::NpcRecords& records);
    FalloutAV::Sheet makeCreatureSheet(const FalloutAV::CreatureRecords& records);

    /// Every value of \a ptr's sheet with its base, modifiers and current
    /// value, one line each, for the console and the log.
    std::string describe(const MWWorld::Ptr& ptr);

    struct Stats
    {
        std::size_t mSheets = 0;
        double mMicroseconds = 0;
    };
    /// How many sheets were built and what building them cost.
    const Stats& getStats();
}

#endif
