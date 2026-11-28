#ifndef GAME_MWMECHANICS_FALLOUTINVENTORY_H
#define GAME_MWMECHANICS_FALLOUTINVENTORY_H

#include <cstddef>
#include <optional>
#include <string>

#include <components/esm/formid.hpp>
#include <components/falloutinv/inventory.hpp>

namespace MWWorld
{
    class Ptr;
}

/// Fallout 3/New Vegas inventories: what the ESM4 NPCs, creatures and containers in the world, and
/// the player, carry and wear.
///
/// An inventory is built the first time anything asks about it, from the base record's list (the
/// NPC's through its "use inventory" template, the creature's through its template chain, the
/// player's from the game's player record), with levelled lists resolved for the owner's level by a
/// pick seeded by the reference, so a run can be repeated. Actors then put on their outfit as the
/// game does. Inventories are kept by reference FormId for the whole session (nothing is saved
/// yet) and dropped by reset().
///
/// Items are FormIds: a form list where the original accepts one stands for each item in it.
/// Messages to the player ("Stimpak added") go through the Morrowind message box until the FNV
/// notification exists.
namespace MWMechanics::FalloutInventory
{
    /// Does @p ptr carry an FNV inventory: an ESM4 NPC, creature or container, or the player?
    bool hasInventory(const MWWorld::Ptr& ptr);

    /// The inventory of @p ptr, built on first ask; null when it has none.
    FalloutInv::Inventory* get(const MWWorld::Ptr& ptr);

    /// GetItemCount: how many of @p item @p ptr carries; with a form list, of everything in it.
    /// 0 for something with no inventory.
    int getItemCount(const MWWorld::Ptr& ptr, ESM::FormId item);

    /// GetEquipped: does @p ptr wear or hold @p item (with a form list, anything in it)?
    bool isEquipped(const MWWorld::Ptr& ptr, ESM::FormId item);

    /// The weapon @p ptr holds, if any.
    std::optional<ESM::FormId> getEquippedWeapon(const MWWorld::Ptr& ptr);
    /// The health of the weapon @p ptr holds as a fraction of its full health; nullopt when it
    /// holds none.
    std::optional<float> getEquippedWeaponHealth(const MWWorld::Ptr& ptr);

    /// GetWeaponAnimType: the animation group of the weapon @p ptr holds, 1 (hand to hand) for none;
    /// 0 for something that is no actor.
    int getWeaponAnimationGroup(const MWWorld::Ptr& ptr);

    /// AddItem / AddItemHealthPercent: @p count of @p form (an item, a levelled list resolved for
    /// the player's level, or a form list: @p count of each item in it). With @p condition, every
    /// stack added has that health. @return how many items were added.
    int addItem(const MWWorld::Ptr& ptr, ESM::FormId form, int count, bool silent,
        std::optional<float> condition = std::nullopt);
    /// RemoveItem: up to @p count of @p form (an item, or a form list: of each item in it), the
    /// worn one first. @return how many were removed.
    int removeItem(const MWWorld::Ptr& ptr, ESM::FormId form, int count, bool silent);
    /// RemoveAllItems: everything @p ptr carries but the player's quest items and the actors'
    /// unplayable outfit pieces, into @p target if it has an inventory. With @p retainOwnership the
    /// items keep @p ptr as their owner.
    void removeAllItems(const MWWorld::Ptr& ptr, const MWWorld::Ptr& target, bool retainOwnership, bool silent);
    /// EquipItem: puts on or draws @p item if @p ptr has it, taking off what it displaces; an item
    /// already worn only gets its lock set. @return is it worn afterwards?
    bool equipItem(const MWWorld::Ptr& ptr, ESM::FormId item, bool noUnequip, bool silent);
    /// UnequipItem. @return was it worn?
    bool unequipItem(const MWWorld::Ptr& ptr, ESM::FormId item, bool noEquip, bool silent);

    /// Every stack of @p ptr's inventory with where it came from, for the console and the log.
    std::string describe(const MWWorld::Ptr& ptr);

    /// The name the game shows for @p item.
    std::string getItemName(ESM::FormId item);

    /// A new game: every inventory is built again from the records when next asked.
    void reset();

    struct Stats
    {
        std::size_t mBuilt = 0;
        std::size_t mLevelledResolved = 0;
        /// NPCs whose worn armour is not what the renderer draws (see compareWithRendering).
        std::size_t mRenderingDiffers = 0;
        double mMicroseconds = 0;
    };
    const Stats& getStats();
}

#endif
