#ifndef GAME_SCRIPT_FALLOUTMENUMODE_H
#define GAME_SCRIPT_FALLOUTMENUMODE_H

#include <charconv>
#include <optional>
#include <string_view>

namespace MWScript
{
    /// Which blocks Fallout scripts run on a frame: GameMode while no menu is
    /// open, MenuMode while one is. Menus are the original's ids (1001 the
    /// message menu, 1009 the dialogue menu).
    class FalloutMenuMode
    {
    public:
        /// Called once a frame, before the scripts run, with the menu open now.
        /// Answers the menu the scripts see: the game closes a menu after the
        /// frame's scripts have run, so on the frame a menu closes they still
        /// see it, and a `begin MenuMode 1001` block can read the button that
        /// closed the box.
        std::optional<int> update(std::optional<int> open)
        {
            const std::optional<int> seen = open ? open : mOpenLastFrame;
            mOpenLastFrame = open;
            return seen;
        }

        /// Does `begin MenuMode <parameter>` run while @p menu is open? A block
        /// without a number runs under any menu.
        static bool blockRuns(std::string_view parameter, int menu)
        {
            if (parameter.empty())
                return true;
            int wanted = 0;
            const auto [end, error] = std::from_chars(parameter.data(), parameter.data() + parameter.size(), wanted);
            return error == std::errc() && end == parameter.data() + parameter.size() && wanted == menu;
        }

    private:
        std::optional<int> mOpenLastFrame;
    };
}

#endif
