#include "falloutconditionsintegration.hpp"

// The condition functions other runtimes answer. Each body is the one line
// to change when that runtime lands: until then it answers "cannot evaluate"
// (the item is false, the call is counted and logged once), never a guess.
// The query interfaces are the ones the coordination plan names:
// quests in apps/openmw/mwscript/falloutquests.hpp (reached from
// FalloutScripts), actor values in apps/openmw/mwmechanics/falloutactorvalues.hpp.

namespace MWScript::ConditionIntegration
{
    std::optional<double> getStage(FalloutScripts& /*scripts*/, const ESM::RefId& /*quest*/)
    {
        return std::nullopt; // quests: return scripts.getQuests().getStage(quest);
    }

    std::optional<double> getStageDone(FalloutScripts& /*scripts*/, const ESM::RefId& /*quest*/, int /*stage*/)
    {
        return std::nullopt; // quests: return scripts.getQuests().isStageDone(quest, stage);
    }

    std::optional<double> getQuestRunning(FalloutScripts& /*scripts*/, const ESM::RefId& /*quest*/)
    {
        return std::nullopt; // quests: return scripts.getQuests().isRunning(quest);
    }

    std::optional<double> getQuestCompleted(FalloutScripts& /*scripts*/, const ESM::RefId& /*quest*/)
    {
        return std::nullopt; // quests: return scripts.getQuests().isCompleted(quest);
    }

    std::optional<double> getObjectiveDisplayed(
        FalloutScripts& /*scripts*/, const ESM::RefId& /*quest*/, int /*objective*/)
    {
        return std::nullopt; // quests: return scripts.getQuests().isObjectiveDisplayed(quest, objective);
    }

    std::optional<double> getObjectiveCompleted(
        FalloutScripts& /*scripts*/, const ESM::RefId& /*quest*/, int /*objective*/)
    {
        return std::nullopt; // quests: return scripts.getQuests().isObjectiveCompleted(quest, objective);
    }

    std::optional<double> getActorValue(const MWWorld::Ptr& /*actor*/, int /*code*/)
    {
        return std::nullopt; // actor values: return MWMechanics::getFalloutActorValue(actor, code);
    }

    std::optional<double> getBaseActorValue(const MWWorld::Ptr& /*actor*/, int /*code*/)
    {
        return std::nullopt; // actor values: return MWMechanics::getFalloutBaseActorValue(actor, code);
    }

    std::optional<double> getPermanentActorValue(const MWWorld::Ptr& /*actor*/, int /*code*/)
    {
        return std::nullopt; // actor values: return MWMechanics::getFalloutPermanentActorValue(actor, code);
    }

    std::optional<double> getLevel(const MWWorld::Ptr& /*actor*/)
    {
        return std::nullopt; // actor values: return MWMechanics::getFalloutLevel(actor);
    }

    std::optional<double> getHealthPercentage(const MWWorld::Ptr& /*actor*/)
    {
        // actor values: current health over permanent (base plus permanent
        // modifiers) health, as a fraction: return MWMechanics::getFalloutHealthFraction(actor);
        return std::nullopt;
    }
}
