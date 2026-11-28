#ifndef OPENMW_COMPONENTS_FALLOUTINV_EQUIPMENT_H
#define OPENMW_COMPONENTS_FALLOUTINV_EQUIPMENT_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <components/esm/formid.hpp>

namespace FalloutInv
{
    /// FO3/FNV biped slots (ARMO BMDT bits). 20 of them.
    constexpr int sBipedSlots = 20;
    constexpr int sUpperBodySlot = 2;

    /// An armour piece an actor could wear, as the choice of what to wear sees it.
    struct ArmorCandidate
    {
        ESM::FormId mItem;
        std::uint32_t mSlots = 0;
        float mDamageThreshold = 0.f;
        float mArmorRating = 0.f;
        /// Health as a fraction of full health.
        float mCondition = 1.f;
        /// UnequipItem's "no equip" is set on it.
        bool mNoEquip = false;
    };

    /// The armour rating's share of a piece's worth at @p condition: whole above half health,
    /// falling off linearly below.
    float armorConditionFactor(float condition);

    /// How much an actor wants to wear a piece.
    float armorDesirability(const ArmorCandidate& candidate);

    /// What an actor puts on from @p candidates when its outfit is set up: for each biped slot in
    /// order the most desirable piece filling it (in a tie, the first), skipping slots the chosen
    /// upper-body piece already fills and pieces that fill the upper body when chosen for another
    /// slot. Putting on a piece takes off what it overlaps. @return the items worn, each once.
    std::vector<ESM::FormId> chooseStartingArmor(std::span<const ArmorCandidate> candidates);

    /// Do two slot masks share a slot?
    inline bool overlaps(std::uint32_t a, std::uint32_t b)
    {
        return (a & b) != 0;
    }

    struct WeaponCandidate
    {
        ESM::FormId mItem;
        float mDamage = 0.f;
        float mCondition = 1.f;
        /// It fires nothing, or the inventory holds something it fires.
        bool mUsable = true;
        bool mNoEquip = false;
    };

    /// The damage share of a weapon at @p condition: whole above 75%, 0.67 less per unit below.
    float weaponConditionFactor(float condition);

    /// GetWeaponAnimType's answer for a weapon of DNAM type @p weaponType: the original's table
    /// (DAT_0118a838) folds the 14 types onto 11 animation groups; 1 for anything outside it.
    int weaponAnimationGroup(std::uint32_t weaponType);

    /// The weapon an actor draws: a usable one before one with no ammunition, then the most damage
    /// for its condition; broken weapons never. Nothing when there is none.
    std::optional<ESM::FormId> chooseWeapon(std::span<const WeaponCandidate> candidates);
}

#endif
