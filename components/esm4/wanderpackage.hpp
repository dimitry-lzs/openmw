#ifndef ESM4_WANDERPACKAGE_H
#define ESM4_WANDERPACKAGE_H

#include <optional>
#include <vector>

namespace ESM4
{
    struct AIPackage;

    struct WanderSelection
    {
        int mRadius;
    };

    // Walks an actor's AI packages in priority order (position 0 = highest)
    // and returns the parameters of the first Wander or Sandbox package with
    // a positive radius, if any. Schedules and conditions are ignored — this
    // backs the milestone-2 approximation where such NPCs wander around
    // their current position all day.
    std::optional<WanderSelection> selectWanderPackage(const std::vector<const AIPackage*>& packages);
}

#endif
