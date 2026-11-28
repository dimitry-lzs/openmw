#ifndef GAME_SCRIPT_FALLOUTPACKAGEEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTPACKAGEEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// EvaluatePackage, ResetAI, AddScriptPackage, RemoveScriptPackage,
    /// GetIsCurrentPackage, GetCurrentAIPackage, GetCurrentAIProcedure,
    /// SetRestrained, GetRestrained, Look, StopLook, GetSitting, GetSleeping,
    /// GetFurnitureMarkerID, IsCurrentFurnitureRef, IsCurrentFurnitureObj.
    void installFalloutPackageOpcodes(Interpreter::Interpreter& interpreter);
    /// fnvpackages, fnvevp (console, --script-console).
    void installFalloutPackageDebugOpcodes(Interpreter::Interpreter& interpreter);
}

#endif
