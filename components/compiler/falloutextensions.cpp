#include "falloutextensions.hpp"

#include "extensions.hpp"
#include "opcodes.hpp"

namespace Compiler
{
    void registerFalloutExtensions(Extensions& extensions)
    {
        // Counts below are how many of the 2576 base-game scripts name the
        // function, from tools/scptcensus.py --sources.
        extensions.registerInstruction("enable", "", Fallout::opcodeEnable, Fallout::opcodeEnableExplicit); // 364
        extensions.registerInstruction("disable", "", Fallout::opcodeDisable, Fallout::opcodeDisableExplicit); // 446
        extensions.registerInstruction(
            "markfordelete", "", Fallout::opcodeMarkForDelete, Fallout::opcodeMarkForDeleteExplicit); // 173
        extensions.registerInstruction(
            "activate", "/xx", Fallout::opcodeActivate, Fallout::opcodeActivateExplicit); // 365
        extensions.registerInstruction("moveto", "c/fff", Fallout::opcodeMoveTo, Fallout::opcodeMoveToExplicit); // 176

        extensions.registerFunction(
            "getdisabled", 'l', "", Fallout::opcodeGetDisabled, Fallout::opcodeGetDisabledExplicit); // 106
        extensions.registerFunction("getdead", 'l', "", Fallout::opcodeGetDead, Fallout::opcodeGetDeadExplicit); // 284
        extensions.registerFunction("getself", 'l', "", Fallout::opcodeGetSelf); // 109
        extensions.registerFunction(
            "getisreference", 'l', "c", Fallout::opcodeGetIsReference, Fallout::opcodeGetIsReferenceExplicit); // 73
        extensions.registerFunction("getactionref", 'l', "", Fallout::opcodeGetActionRef); // 173
        extensions.registerFunction("isactionref", 'l', "c", Fallout::opcodeIsActionRef); // 273
        extensions.registerFunction(
            "getdistance", 'f', "c", Fallout::opcodeGetDistance, Fallout::opcodeGetDistanceExplicit); // 102
        extensions.registerFunction("getsecondspassed", 'f', "", Fallout::opcodeGetSecondsPassed); // 255
        extensions.registerFunction(
            "getlinkedref", 'l', "", Fallout::opcodeGetLinkedRef, Fallout::opcodeGetLinkedRefExplicit); // 157
        extensions.registerFunction(
            "getincell", 'l', "c", Fallout::opcodeGetInCell, Fallout::opcodeGetInCellExplicit); // 81
        extensions.registerFunction("getrandompercent", 'l', "", Fallout::opcodeGetRandomPercent); // 61

        // A locked door the trigger script opens: the verification scene's
        // GSGasStationDoorRef.Unlock. Lock takes an optional level.
        extensions.registerInstruction("unlock", "", Fallout::opcodeUnlock, Fallout::opcodeUnlockExplicit); // 57
        extensions.registerInstruction("lock", "/l", Fallout::opcodeLock, Fallout::opcodeLockExplicit); // 41

        // Actor values. The name argument ('c') reaches the opcode as a string
        // literal. Counts are call sites in the base game's scripts, dialogue
        // results and quest stages (tools/fnv-actor-values-census.py calls).
        const auto actorValueGetter = [&](const char* name, int opcode, int opcodeExplicit) {
            extensions.registerFunction(name, 'f', "c", opcode, opcodeExplicit);
        };
        const auto actorValueSetter = [&](const char* name, int opcode, int opcodeExplicit) {
            extensions.registerInstruction(name, "cf", opcode, opcodeExplicit);
        };
        actorValueGetter("getactorvalue", Fallout::opcodeGetActorValue, Fallout::opcodeGetActorValueExplicit); // 50
        actorValueGetter("getav", Fallout::opcodeGetActorValue, Fallout::opcodeGetActorValueExplicit); // 281
        actorValueGetter(
            "getbaseactorvalue", Fallout::opcodeGetBaseActorValue, Fallout::opcodeGetBaseActorValueExplicit); // 1
        actorValueGetter("getbaseav", Fallout::opcodeGetBaseActorValue, Fallout::opcodeGetBaseActorValueExplicit); // 2
        actorValueGetter("getpermanentactorvalue", Fallout::opcodeGetPermanentActorValue,
            Fallout::opcodeGetPermanentActorValueExplicit); // 7
        actorValueGetter(
            "getpermav", Fallout::opcodeGetPermanentActorValue, Fallout::opcodeGetPermanentActorValueExplicit);
        actorValueSetter("setactorvalue", Fallout::opcodeSetActorValue, Fallout::opcodeSetActorValueExplicit); // 34
        actorValueSetter("setav", Fallout::opcodeSetActorValue, Fallout::opcodeSetActorValueExplicit); // 404
        actorValueSetter("modactorvalue", Fallout::opcodeModActorValue, Fallout::opcodeModActorValueExplicit); // 21
        actorValueSetter("modav", Fallout::opcodeModActorValue, Fallout::opcodeModActorValueExplicit); // 28
        actorValueSetter(
            "forceactorvalue", Fallout::opcodeForceActorValue, Fallout::opcodeForceActorValueExplicit); // 15
        actorValueSetter("forceav", Fallout::opcodeForceActorValue, Fallout::opcodeForceActorValueExplicit); // 16
        actorValueSetter(
            "damageactorvalue", Fallout::opcodeDamageActorValue, Fallout::opcodeDamageActorValueExplicit); // 56
        actorValueSetter("damageav", Fallout::opcodeDamageActorValue, Fallout::opcodeDamageActorValueExplicit); // 52
        actorValueSetter(
            "restoreactorvalue", Fallout::opcodeRestoreActorValue, Fallout::opcodeRestoreActorValueExplicit); // 35
        actorValueSetter(
            "restoreav", Fallout::opcodeRestoreActorValue, Fallout::opcodeRestoreActorValueExplicit); // 108
        extensions.registerFunction("getlevel", 'l', "", Fallout::opcodeGetLevel, Fallout::opcodeGetLevelExplicit); // 5
        extensions.registerInstruction(
            "rewardxp", "l", Fallout::opcodeRewardXP, Fallout::opcodeRewardXPExplicit); // 903
        extensions.registerInstruction(
            "rewardkarma", "f", Fallout::opcodeRewardKarma, Fallout::opcodeRewardKarmaExplicit); // 137
        extensions.registerFunction("getxpfornextlevel", 'l', "", Fallout::opcodeGetXPForNextLevel,
            Fallout::opcodeGetXPForNextLevelExplicit); // 1
    }
}
