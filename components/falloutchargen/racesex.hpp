#ifndef OPENMW_COMPONENTS_FALLOUTCHARGEN_RACESEX_H
#define OPENMW_COMPONENTS_FALLOUTCHARGEN_RACESEX_H

#include <cstdint>

#include "menu.hpp"

namespace FalloutChargen
{
    struct RaceChoice
    {
        std::uint32_t mKey = 0;
        std::string mName;
    };

    enum class Sex : int
    {
        Male = 0,
        Female = 1,
    };

    /// ShowRaceMenu: the race and sex menu (1036). One row per playable race,
    /// then Male and Female; Done is always allowed.
    class RaceSexMenu final : public Menu
    {
    public:
        RaceSexMenu(std::vector<RaceChoice> races, std::uint32_t currentRace, Sex sex, Texts texts);

        int getMenuId() const override { return RaceSexMenuId; }
        View view() const override;
        bool select(std::size_t row) override;
        bool confirm() override;

        /// nullopt when there were no races to choose from.
        std::optional<std::uint32_t> getRace() const;
        Sex getSex() const { return mSex; }

    private:
        std::vector<RaceChoice> mRaces;
        std::size_t mRace = 0;
        Sex mSex;
        Texts mTexts;
    };
}

#endif
