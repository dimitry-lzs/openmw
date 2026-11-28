#include "falloutqueries.hpp"

#include <array>
#include <cmath>
#include <utility>

#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/aisequence.hpp"
#include "../mwmechanics/creaturestats.hpp"

#include "../mwworld/cell.hpp"
#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/datetimemanager.hpp"
#include "../mwworld/globals.hpp"
#include "../mwworld/timestamp.hpp"

namespace MWScript::FalloutQueries
{
    namespace
    {
        constexpr std::array<std::pair<std::string_view, std::string_view>, 6> sCalendar = {
            std::pair{ "gamehour", "gamehour" },
            std::pair{ "gamedayspassed", "dayspassed" },
            std::pair{ "gameday", "day" },
            std::pair{ "gamemonth", "month" },
            std::pair{ "gameyear", "year" },
            std::pair{ "timescale", "timescale" },
        };

        MWBase::World* world()
        {
            return MWBase::Environment::get().getWorld();
        }
    }

    std::optional<std::string_view> engineCalendarGlobal(std::string_view falloutName)
    {
        for (const auto& [fallout, engine] : sCalendar)
            if (Misc::StringUtils::ciEqual(fallout, falloutName))
                return engine;
        return std::nullopt;
    }

    float gameDaysPassed(int wholeDays, float hour)
    {
        return static_cast<float>(wholeDays) + hour / 24.f;
    }

    int dayOfWeek(float gameDaysPassed)
    {
        if (gameDaysPassed < 0.f)
            return 0;
        return static_cast<int>(static_cast<unsigned>(gameDaysPassed) % 7u);
    }

    std::optional<float> readCalendarGlobal(std::string_view falloutName)
    {
        const std::optional<std::string_view> engine = engineCalendarGlobal(falloutName);
        if (!engine || world() == nullptr)
            return std::nullopt;
        if (*engine == "dayspassed")
        {
            const MWWorld::TimeStamp now = world()->getTimeManager()->getTimeStamp();
            return gameDaysPassed(now.getDay(), now.getHour());
        }
        const MWWorld::GlobalVariableName name(*engine);
        if (world()->getGlobalVariableType(name) == 'f')
            return world()->getGlobalFloat(name);
        return static_cast<float>(world()->getGlobalInt(name));
    }

    bool writeCalendarGlobal(std::string_view falloutName, float value)
    {
        const std::optional<std::string_view> engine = engineCalendarGlobal(falloutName);
        if (!engine || world() == nullptr)
            return false;
        const MWWorld::GlobalVariableName name(*engine);
        if (world()->getGlobalVariableType(name) == 'f')
            world()->setGlobalFloat(name, value);
        else
            world()->setGlobalInt(name, static_cast<int>(std::floor(value)));
        return true;
    }

    float getCurrentTime()
    {
        return readCalendarGlobal("GameHour").value_or(12.f);
    }

    int getDayOfWeek()
    {
        return dayOfWeek(readCalendarGlobal("GameDaysPassed").value_or(1.f));
    }

    bool isInInterior(const MWWorld::Ptr& ptr)
    {
        if (ptr.isEmpty() || !ptr.isInCell())
            return false;
        return !ptr.getCell()->getCell()->isExterior();
    }

    bool isInWorldspace(const MWWorld::Ptr& ptr, const ESM::RefId& worldspace)
    {
        if (ptr.isEmpty() || !ptr.isInCell() || worldspace.empty())
            return false;
        const MWWorld::Cell& cell = *ptr.getCell()->getCell();
        return cell.isExterior() && cell.getWorldSpace() == worldspace;
    }

    bool isInSameCell(const MWWorld::Ptr& ptr, const MWWorld::Ptr& other)
    {
        if (ptr.isEmpty() || other.isEmpty() || !ptr.isInCell() || !other.isInCell())
            return false;
        return ptr.getCell() == other.getCell();
    }

    bool isInCombat(const MWWorld::Ptr& ptr)
    {
        if (ptr.isEmpty() || !ptr.getClass().isActor())
            return false;
        if (ptr == world()->getPlayerPtr())
            return !MWBase::Environment::get().getMechanicsManager()->getActorsFighting(ptr).empty();
        return ptr.getClass().getCreatureStats(ptr).getAiSequence().isInCombat();
    }
}
