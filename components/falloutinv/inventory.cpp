#include "inventory.hpp"

#include <algorithm>

namespace FalloutInv
{
    namespace
    {
        bool alike(const Stack& a, const Stack& b)
        {
            return a.mItem == b.mItem && a.mCondition == b.mCondition && a.mOwner == b.mOwner
                && a.mGlobalOrRank == b.mGlobalOrRank && a.mOrigin == b.mOrigin && a.mList == b.mList
                && a.mNoEquip == b.mNoEquip && !a.mEquipped && !b.mEquipped;
        }
    }

    std::string_view toString(Origin origin)
    {
        switch (origin)
        {
            case Origin::Record:
                return "record";
            case Origin::Levelled:
                return "levelled";
            case Origin::Script:
                return "script";
            case Origin::Moved:
                return "moved";
        }
        return {};
    }

    int Inventory::count(ESM::FormId item) const
    {
        int total = 0;
        for (const Stack& stack : mStacks)
            if (stack.mItem == item)
                total += stack.mCount;
        return total;
    }

    void Inventory::add(const Stack& stack)
    {
        if (stack.mCount <= 0 || stack.mItem.isZeroOrUnset())
            return;
        for (Stack& existing : mStacks)
            if (alike(existing, stack))
            {
                existing.mCount += stack.mCount;
                return;
            }
        Stack added = stack;
        added.mEquipped = false;
        added.mNoUnequip = false;
        mStacks.push_back(added);
    }

    int Inventory::remove(ESM::FormId item, int count)
    {
        int removed = 0;
        const auto takeFrom = [&](bool equipped) {
            for (Stack& stack : mStacks)
                if (removed < count && stack.mItem == item && stack.mEquipped == equipped)
                {
                    const int taken = std::min(stack.mCount, count - removed);
                    stack.mCount -= taken;
                    removed += taken;
                }
        };
        takeFrom(true);
        takeFrom(false);
        std::erase_if(mStacks, [](const Stack& stack) { return stack.mCount <= 0; });
        return removed;
    }

    bool Inventory::isEquipped(ESM::FormId item) const
    {
        return findEquipped(item) != nullptr;
    }

    Stack* Inventory::findEquipped(ESM::FormId item)
    {
        for (Stack& stack : mStacks)
            if (stack.mItem == item && stack.mEquipped)
                return &stack;
        return nullptr;
    }

    const Stack* Inventory::findEquipped(ESM::FormId item) const
    {
        return const_cast<Inventory*>(this)->findEquipped(item);
    }

    Stack* Inventory::equip(ESM::FormId item)
    {
        if (Stack* equipped = findEquipped(item))
            return equipped;
        Stack* best = nullptr;
        for (Stack& stack : mStacks)
            if (stack.mItem == item && stack.mCount > 0 && (best == nullptr || stack.mCondition > best->mCondition))
                best = &stack;
        if (best == nullptr)
            return nullptr;
        if (best->mCount == 1)
        {
            best->mEquipped = true;
            best->mNoEquip = false;
            return best;
        }
        Stack one = *best;
        --best->mCount;
        one.mCount = 1;
        one.mEquipped = true;
        one.mNoEquip = false;
        mStacks.push_back(one);
        return &mStacks.back();
    }

    bool Inventory::unequip(ESM::FormId item)
    {
        Stack* equipped = findEquipped(item);
        if (equipped == nullptr)
            return false;
        equipped->mEquipped = false;
        equipped->mNoUnequip = false;
        mergeUnequipped();
        return true;
    }

    void Inventory::mergeUnequipped()
    {
        std::vector<Stack> merged;
        for (const Stack& stack : mStacks)
        {
            auto found
                = std::find_if(merged.begin(), merged.end(), [&](const Stack& other) { return alike(other, stack); });
            if (found == merged.end())
                merged.push_back(stack);
            else
                found->mCount += stack.mCount;
        }
        mStacks = std::move(merged);
    }
}
