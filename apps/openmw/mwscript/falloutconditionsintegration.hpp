#ifndef GAME_SCRIPT_FALLOUTCONDITIONSINTEGRATION_H
#define GAME_SCRIPT_FALLOUTCONDITIONSINTEGRATION_H

#include <optional>

#include <components/esm/refid.hpp>

#include "../mwworld/ptr.hpp"

namespace MWScript
{
    class FalloutScripts;

    /// Condition functions answered by the quests and actor values runtimes.
    /// nullopt: not wired yet. Codes are the original's actor value numbers.
    namespace ConditionIntegration
    {
        std::optional<double> getStage(FalloutScripts& scripts, const ESM::RefId& quest);
        std::optional<double> getStageDone(FalloutScripts& scripts, const ESM::RefId& quest, int stage);
        std::optional<double> getQuestRunning(FalloutScripts& scripts, const ESM::RefId& quest);
        std::optional<double> getQuestCompleted(FalloutScripts& scripts, const ESM::RefId& quest);
        std::optional<double> getObjectiveDisplayed(FalloutScripts& scripts, const ESM::RefId& quest, int objective);
        std::optional<double> getObjectiveCompleted(FalloutScripts& scripts, const ESM::RefId& quest, int objective);

        std::optional<double> getActorValue(const MWWorld::Ptr& actor, int code);
        std::optional<double> getBaseActorValue(const MWWorld::Ptr& actor, int code);
        std::optional<double> getPermanentActorValue(const MWWorld::Ptr& actor, int code);
        std::optional<double> getLevel(const MWWorld::Ptr& actor);
        std::optional<double> getHealthPercentage(const MWWorld::Ptr& actor);
    }
}

#endif
