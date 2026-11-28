#include "falloutpackageextensions.hpp"

#include "extensions.hpp"
#include "opcodes.hpp"

namespace Compiler
{
    void registerFalloutPackageExtensions(Extensions& extensions)
    {
        // Call sites in FalloutNV.esm's SCPT sources, stage, dialogue, PACK
        // and TERM results (workspace tools/fnv-packages-census.py --calls),
        // with the argument counts the sources pass. A few sources name a
        // package after EvaluatePackage, RemoveScriptPackage or StopLook; the
        // game's own functions read no argument there, so it is optional
        // and ignored.
        using namespace Fallout;
        extensions.registerInstruction(
            "evaluatepackage", "/c", opcodeEvaluatePackage, opcodeEvaluatePackageExplicit); // 11
        extensions.registerInstruction("evp", "/c", opcodeEvaluatePackage, opcodeEvaluatePackageExplicit); // 2012
        extensions.registerInstruction("resetai", "", opcodeResetAI, opcodeResetAIExplicit); // 429
        extensions.registerInstruction(
            "addscriptpackage", "c", opcodeAddScriptPackage, opcodeAddScriptPackageExplicit); // 958
        extensions.registerInstruction(
            "removescriptpackage", "/c", opcodeRemoveScriptPackage, opcodeRemoveScriptPackageExplicit); // 129
        extensions.registerFunction("getiscurrentpackage", 'l', "c", opcodeGetIsCurrentPackage,
            opcodeGetIsCurrentPackageExplicit); // 27
        extensions.registerFunction(
            "getcurrentaipackage", 'l', "", opcodeGetCurrentAIPackage, opcodeGetCurrentAIPackageExplicit); // 13
        extensions.registerFunction("getcurrentaiprocedure", 'l', "", opcodeGetCurrentAIProcedure,
            opcodeGetCurrentAIProcedureExplicit); // 11
        extensions.registerInstruction("setrestrained", "l", opcodeSetRestrained, opcodeSetRestrainedExplicit); // 199
        extensions.registerFunction("getrestrained", 'l', "", opcodeGetRestrained, opcodeGetRestrainedExplicit); // 3
        // Look <reference> [face]: the second argument turns the body.
        extensions.registerInstruction("look", "c/l", opcodeLook, opcodeLookExplicit); // 108
        extensions.registerInstruction("stoplook", "/c", opcodeStopLook, opcodeStopLookExplicit); // 233
        extensions.registerFunction("getsitting", 'l', "", opcodeGetSitting, opcodeGetSittingExplicit); // 23
        extensions.registerFunction("getsleeping", 'l', "", opcodeGetSleeping, opcodeGetSleepingExplicit); // 5
        extensions.registerFunction("getfurnituremarkerid", 'l', "", opcodeGetFurnitureMarkerID,
            opcodeGetFurnitureMarkerIDExplicit); // 8
        extensions.registerFunction("iscurrentfurnitureref", 'l', "c", opcodeIsCurrentFurnitureRef,
            opcodeIsCurrentFurnitureRefExplicit); // 7
        extensions.registerFunction("iscurrentfurnitureobj", 'l', "c", opcodeIsCurrentFurnitureObj,
            opcodeIsCurrentFurnitureObjExplicit); // 1
    }
}
