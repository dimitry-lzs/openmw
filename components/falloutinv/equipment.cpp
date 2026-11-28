#include "equipment.hpp"

#include <algorithm>
#include <iterator>
#include <limits>

namespace FalloutInv
{
    float armorConditionFactor(float condition)
    {
        return condition > 0.5f ? 1.f : 1.f - (0.5f - condition);
    }

    float armorDesirability(const ArmorCandidate& candidate)
    {
        return candidate.mDamageThreshold + candidate.mArmorRating * armorConditionFactor(candidate.mCondition);
    }

    std::vector<ESM::FormId> chooseStartingArmor(std::span<const ArmorCandidate> candidates)
    {
        std::vector<const ArmorCandidate*> worn;
        const ArmorCandidate* body = nullptr;
        for (int slot = 0; slot < sBipedSlots; ++slot)
        {
            const std::uint32_t bit = 1u << slot;
            const ArmorCandidate* best = nullptr;
            float bestDesire = std::numeric_limits<float>::lowest();
            for (const ArmorCandidate& candidate : candidates)
            {
                if (!(candidate.mSlots & bit) || candidate.mCondition <= 0.f || candidate.mNoEquip)
                    continue;
                const float desire = armorDesirability(candidate);
                if (desire > bestDesire)
                {
                    bestDesire = desire;
                    best = &candidate;
                }
            }
            if (best == nullptr)
                continue;
            if (body != nullptr && (body->mSlots & bit))
                continue;
            if (std::find(worn.begin(), worn.end(), best) != worn.end())
                continue;
            if (slot == sUpperBodySlot)
                body = best;
            else if (best->mSlots & (1u << sUpperBodySlot))
                continue;
            std::erase_if(worn, [&](const ArmorCandidate* other) { return overlaps(other->mSlots, best->mSlots); });
            worn.push_back(best);
        }
        std::vector<ESM::FormId> result;
        for (const ArmorCandidate* candidate : worn)
            result.push_back(candidate->mItem);
        return result;
    }

    float weaponConditionFactor(float condition)
    {
        return condition > 0.75f ? 1.f : 1.f - (0.75f - condition) * 0.67f;
    }

    int weaponAnimationGroup(std::uint32_t weaponType)
    {
        // hand to hand, 1-hand melee, 2-hand melee, pistol, energy pistol, rifle, automatic rifle,
        // energy rifle, heavy, launcher, grenade, mine, lunch box mine, 1-hand thrown
        constexpr int groups[] = { 1, 2, 3, 4, 4, 5, 6, 5, 7, 8, 9, 10, 11, 9 };
        if (weaponType >= std::size(groups))
            return 1;
        return groups[weaponType];
    }

    std::optional<ESM::FormId> chooseWeapon(std::span<const WeaponCandidate> candidates)
    {
        const WeaponCandidate* best = nullptr;
        float bestScore = 0.f;
        for (const WeaponCandidate& candidate : candidates)
        {
            if (candidate.mCondition <= 0.f || candidate.mNoEquip)
                continue;
            const float score = candidate.mDamage * weaponConditionFactor(candidate.mCondition);
            if (best == nullptr || (candidate.mUsable && !best->mUsable)
                || (candidate.mUsable == best->mUsable && score > bestScore))
            {
                best = &candidate;
                bestScore = score;
            }
        }
        if (best == nullptr)
            return std::nullopt;
        return best->mItem;
    }
}
