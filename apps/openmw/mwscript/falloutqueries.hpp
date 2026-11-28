#ifndef GAME_SCRIPT_FALLOUTQUERIES_H
#define GAME_SCRIPT_FALLOUTQUERIES_H

#include <optional>
#include <string_view>

#include <components/esm/refid.hpp>

#include "../mwworld/ptr.hpp"

namespace MWScript::FalloutQueries
{
    // The answers behind a handful of Fallout script functions whose 0 sent
    // quest scripts down the wrong branch while they were unimplemented. Each
    // is a small free function so that the conditions table (CTDA) can answer
    // the condition function of the same name with the same logic.

    /// The engine's own global (Morrowind's names, which drive the sky and
    /// the clock) that a Fallout calendar global is: GameHour, GameDaysPassed,
    /// GameDay, GameMonth, GameYear, TimeScale. The game keeps its calendar
    /// in exactly these globals.
    std::optional<std::string_view> engineCalendarGlobal(std::string_view falloutName);

    /// GameDaysPassed as the game keeps it: the whole days, plus the part of
    /// the current one the hour has used.
    float gameDaysPassed(int wholeDays, float hour);

    /// GetDayOfWeek: the whole days passed, modulo 7.
    int dayOfWeek(float gameDaysPassed);

    /// A Fallout calendar global's value from the engine's clock; nullopt
    /// when \a falloutName is not one.
    std::optional<float> readCalendarGlobal(std::string_view falloutName);
    /// Set the engine's clock through a Fallout calendar global (`set
    /// GameHour to 23`). \return was \a falloutName one?
    bool writeCalendarGlobal(std::string_view falloutName, float value);

    /// GetCurrentTime: the game hour, 0..24.
    float getCurrentTime();
    /// GetDayOfWeek
    int getDayOfWeek();

    /// IsInInterior
    bool isInInterior(const MWWorld::Ptr& ptr);
    /// GetInWorldspace: false in an interior.
    bool isInWorldspace(const MWWorld::Ptr& ptr, const ESM::RefId& worldspace);
    /// GetInSameCell
    bool isInSameCell(const MWWorld::Ptr& ptr, const MWWorld::Ptr& other);
    /// IsInCombat. For the player: is anyone fighting it.
    bool isInCombat(const MWWorld::Ptr& ptr);
}

#endif
