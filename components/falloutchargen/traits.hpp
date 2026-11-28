#ifndef OPENMW_COMPONENTS_FALLOUTCHARGEN_TRAITS_H
#define OPENMW_COMPONENTS_FALLOUTCHARGEN_TRAITS_H

#include "menu.hpp"

namespace FalloutChargen
{
    /// A perk or trait the menu may offer.
    struct PerkEntry
    {
        /// The caller's own handle for it.
        std::size_t mKey = 0;
        std::string mName;
        /// Its requirements are met: it can be picked. One that is not stays
        /// in the list, dimmed.
        bool mAvailable = false;
        /// The level it needs (the PERK's DATA), which orders the list.
        int mLevel = 0;
        /// The rank the player has now, and how many there are.
        int mRank = 0;
        int mRanks = 1;
    };

    /// "Name" or, for a perk of several ranks the player has one of, "Name (n)"
    /// with the rank picking it gives.
    std::string perkLabel(const PerkEntry& perk);

    /// The original's order: available first, then by the level each needs,
    /// then by name.
    void sortPerks(std::vector<PerkEntry>& perks);

    /// ShowTraitMenu (1084): up to iTraitMenuMaxNumTraits traits, or none.
    class TraitMenu final : public Menu
    {
    public:
        TraitMenu(std::vector<PerkEntry> traits, int maxTraits, Texts texts);

        int getMenuId() const override { return TraitMenuId; }
        View view() const override;
        bool select(std::size_t row) override;
        bool reset() override;
        bool confirm() override;

        std::vector<std::size_t> getChosen() const;

    private:
        std::vector<PerkEntry> mTraits;
        std::vector<bool> mSelected;
        int mMax;
        Texts mTexts;
    };
}

#endif
