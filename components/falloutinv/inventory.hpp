#ifndef OPENMW_COMPONENTS_FALLOUTINV_INVENTORY_H
#define OPENMW_COMPONENTS_FALLOUTINV_INVENTORY_H

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <components/esm/formid.hpp>

namespace FalloutInv
{
    /// Where a stack came from, for the debug dump.
    enum class Origin : std::uint8_t
    {
        /// The base record's own list.
        Record,
        /// A levelled list in the base record's list, resolved for this reference.
        Levelled,
        /// A script call (AddItem and its kind) or a console command.
        Script,
        /// Moved here from another inventory (RemoveAllItems with a target).
        Moved,
    };

    std::string_view toString(Origin origin);

    /// Some of one item that is alike: the same condition, owner and equipped state.
    struct Stack
    {
        ESM::FormId mItem;
        int mCount = 0;
        /// Health as a fraction of the item's full health.
        float mCondition = 1.f;
        ESM::FormId mOwner;
        std::uint32_t mGlobalOrRank = 0;
        bool mEquipped = false;
        /// EquipItem's "no unequip": the actor may not take it off by itself.
        bool mNoUnequip = false;
        /// UnequipItem's "no equip": the actor may not put it on by itself.
        bool mNoEquip = false;
        Origin mOrigin = Origin::Record;
        /// The levelled list it was picked from, for Origin::Levelled.
        ESM::FormId mList;
    };

    /// The contents of one actor or container. Pure bookkeeping: what may be equipped and what
    /// equipping displaces are decided by the caller, which knows the records.
    class Inventory
    {
    public:
        std::span<const Stack> getStacks() const { return mStacks; }
        std::span<Stack> getStacks() { return mStacks; }
        bool empty() const { return mStacks.empty(); }

        /// How many of @p item, across stacks.
        int count(ESM::FormId item) const;

        /// Adds @p stack, merged into an unequipped stack alike in item, condition, owner and
        /// origin. Non-positive counts are ignored.
        void add(const Stack& stack);

        /// Removes up to @p count of @p item, the equipped stack first (as RemoveItem on an actor
        /// wearing the item does), and unequips what is gone. @return how many were removed.
        int remove(ESM::FormId item, int count);

        /// Takes every stack out, in order. @p keep says which stacks stay.
        template <class Keep>
        std::vector<Stack> takeAll(Keep&& keep)
        {
            std::vector<Stack> taken;
            std::vector<Stack> kept;
            for (Stack& stack : mStacks)
                (keep(stack) ? kept : taken).push_back(stack);
            mStacks = std::move(kept);
            return taken;
        }

        bool isEquipped(ESM::FormId item) const;
        /// The equipped stack of @p item, or null.
        Stack* findEquipped(ESM::FormId item);
        const Stack* findEquipped(ESM::FormId item) const;

        /// Marks one of @p item equipped, splitting it off its stack (the best condition first).
        /// @return the equipped stack, or null when the inventory has none.
        Stack* equip(ESM::FormId item);
        /// Takes @p item off, merging it back where it is alike. @return was it equipped?
        bool unequip(ESM::FormId item);

        void clear() { mStacks.clear(); }

    private:
        void mergeUnequipped();

        std::vector<Stack> mStacks;
    };
}

#endif
