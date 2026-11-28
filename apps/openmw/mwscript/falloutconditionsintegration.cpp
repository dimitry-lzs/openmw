#include "falloutconditionsintegration.hpp"

#include <components/falloutav/actorvalue.hpp>
#include <components/falloutav/sheet.hpp>

#include "../mwmechanics/falloutactorvalues.hpp"

#include "falloutquests.hpp"
#include "falloutscripts.hpp"

// The condition functions the quests runtime (apps/openmw/mwscript/falloutquests.hpp)
// and the actor values runtime (apps/openmw/mwmechanics/falloutactorvalues.hpp)
// answer.

namespace MWScript::ConditionIntegration
{
    std::optional<double> getStage(FalloutScripts& scripts, const ESM::RefId& quest)
    {
        return scripts.getQuests().getCurrentStage(quest);
    }

    std::optional<double> getStageDone(FalloutScripts& scripts, const ESM::RefId& quest, int stage)
    {
        return scripts.getQuests().isStageDone(quest, stage) ? 1.0 : 0.0;
    }

    std::optional<double> getQuestRunning(FalloutScripts& scripts, const ESM::RefId& quest)
    {
        return scripts.getQuests().isRunning(quest) ? 1.0 : 0.0;
    }

    std::optional<double> getQuestCompleted(FalloutScripts& scripts, const ESM::RefId& quest)
    {
        return scripts.getQuests().isCompleted(quest) ? 1.0 : 0.0;
    }

    std::optional<double> getObjectiveDisplayed(FalloutScripts& scripts, const ESM::RefId& quest, int objective)
    {
        return scripts.getQuests().isObjectiveDisplayed(quest, objective) ? 1.0 : 0.0;
    }

    std::optional<double> getObjectiveCompleted(FalloutScripts& scripts, const ESM::RefId& quest, int objective)
    {
        return scripts.getQuests().isObjectiveCompleted(quest, objective) ? 1.0 : 0.0;
    }

    // The actor value functions answer every reference: something that is not
    // an actor reads as 0, as in the game. A disabled actor answers from its
    // record (the game reads the actor base then).
    std::optional<double> getActorValue(const MWWorld::Ptr& actor, int code)
    {
        const FalloutAV::Sheet* sheet = MWMechanics::FalloutActorValues::getSheet(actor);
        if (sheet == nullptr)
            return 0.0;
        return actor.getRefData().isEnabled() ? sheet->getCurrent(code) : sheet->getRecordValue(code);
    }

    std::optional<double> getBaseActorValue(const MWWorld::Ptr& actor, int code)
    {
        return MWMechanics::FalloutActorValues::getBase(actor, code);
    }

    std::optional<double> getPermanentActorValue(const MWWorld::Ptr& actor, int code)
    {
        return MWMechanics::FalloutActorValues::getPermanent(actor, code);
    }

    std::optional<double> getLevel(const MWWorld::Ptr& actor)
    {
        return MWMechanics::FalloutActorValues::getLevel(actor);
    }

    std::optional<double> getHealthPercentage(const MWWorld::Ptr& actor)
    {
        return MWMechanics::FalloutActorValues::getHealthFraction(actor);
    }
}
