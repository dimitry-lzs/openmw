#ifndef ESM4_WANDERPACKAGE_H
#define ESM4_WANDERPACKAGE_H

#include <cstdint>
#include <optional>
#include <vector>

namespace ESM4
{
    struct AIPackage;

    struct WanderSelection
    {
        int mRadius;
        // AIPackage::SandboxFlags ("No X" mask) for Sandbox packages; 0 for
        // plain Wander packages, which have no behavior restrictions.
        std::uint16_t mSandboxFlags = 0;
        // true when the selected package is Type_Sandbox: the actor may use
        // furniture and idle markers, not just stroll
        bool mIsSandbox = false;
    };

    // The wander parameters of one Wander or Sandbox package, if it has a
    // usable radius: what selectWanderPackage takes from the first such
    // package, and what the FNV package runtime hands the engine's wander
    // AI for the package it chose.
    std::optional<WanderSelection> getWanderParameters(const AIPackage& package);

    // Walks an actor's AI packages in priority order (position 0 = highest)
    // and returns the parameters of the first Wander or Sandbox package with
    // a positive radius, if any. Schedules and conditions are ignored — this
    // backs the milestone-2 approximation where such NPCs wander around
    // their current position all day.
    std::optional<WanderSelection> selectWanderPackage(const std::vector<const AIPackage*>& packages);
}

#endif
