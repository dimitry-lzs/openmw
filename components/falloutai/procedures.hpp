#ifndef OPENMW_COMPONENTS_FALLOUTAI_PROCEDURES_H
#define OPENMW_COMPONENTS_FALLOUTAI_PROCEDURES_H

#include <span>
#include <string_view>

namespace FalloutAI
{
    /// A package runs as a procedure: a short list of steps taken in order
    /// (walk to the location, then sit or sleep or wander there...), ending
    /// on sStepDone. The step codes are the game's.
    constexpr int sStepTravel = 0;
    constexpr int sStepWander = 1;
    constexpr int sStepActivate = 2;
    constexpr int sStepAcquire = 3;
    constexpr int sStepSleep = 4;
    constexpr int sStepEat = 5;
    constexpr int sStepFollow = 6;
    constexpr int sStepDialogue = 12;
    constexpr int sStepAccompany = 27;
    constexpr int sStepUseItemAt = 28;
    constexpr int sStepAmbush = 30;
    constexpr int sStepFleeNotCombat = 34;
    constexpr int sStepSandbox = 42;
    constexpr int sStepPatrol = 44;
    constexpr int sStepGuard = 47;
    constexpr int sStepDone = 54;

    /// The procedure the game runs a package of \a packageType as
    /// (TESPackage::CalculateProcedureType). Follow and Escort depend on
    /// whether there is a target; Find is reduced to "travel" without one
    /// and "acquire" with one. -1 when the package cannot run.
    int getProcedureType(int packageType, bool hasTarget, bool hasSecondLocation);

    /// The steps of procedure \a procedureType, ending on sStepDone; empty
    /// for an unknown one. From the game's own table (FalloutNV.exe
    /// 0x011a3ff0: one row per procedure type).
    std::span<const int> getProcedureSteps(int procedureType);

    /// GetCurrentAIPackage's answer for a package of \a packageType: the
    /// game numbers its packages differently from the PKDT type. -1 for an
    /// unknown type.
    int getCurrentAIPackageValue(int packageType);

    /// GetCurrentAIProcedure's answer for step \a step. -1 for an unknown one.
    int getCurrentAIProcedureValue(int step);

    /// "Travel", "Sandbox" ...: the PKDT type's name, as the game's own
    /// table spells it.
    std::string_view getPackageTypeName(int packageType);
}

#endif
