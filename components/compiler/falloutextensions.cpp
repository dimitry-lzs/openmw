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
        // VCGTutorialSCRIPT, running from the first frame, reads both on the
        // player: answered 0 they set the hurt and broken-weapon tutorial stages.
        extensions.registerFunction("gethealthpercentage", 'f', "", Fallout::opcodeGetHealthPercentage,
            Fallout::opcodeGetHealthPercentageExplicit);
        extensions.registerFunction("getweaponhealthperc", 'f', "", Fallout::opcodeGetWeaponHealthPerc,
            Fallout::opcodeGetWeaponHealthPercExplicit);
        // Quests. Counts are call sites in FalloutNV.esm's SCPT sources, stage
        // result scripts and dialogue result scripts together (workspace
        // tools/fnv-quests-census.py --calls). Every call site the game ships
        // passes every argument, so none is optional.
        extensions.registerInstruction("setstage", "cl", Fallout::opcodeSetStage); // 1710
        extensions.registerFunction("getstage", 'l', "c", Fallout::opcodeGetStage); // 450
        extensions.registerFunction("getstagedone", 'l', "cl", Fallout::opcodeGetStageDone); // 226
        extensions.registerInstruction("setobjectivedisplayed", "cll", Fallout::opcodeSetObjectiveDisplayed); // 2620
        extensions.registerFunction("getobjectivedisplayed", 'l', "cl", Fallout::opcodeGetObjectiveDisplayed); // 972
        extensions.registerInstruction("setobjectivecompleted", "cll", Fallout::opcodeSetObjectiveCompleted); // 2060
        extensions.registerFunction("getobjectivecompleted", 'l', "cl", Fallout::opcodeGetObjectiveCompleted); // 981
        extensions.registerInstruction("startquest", "c", Fallout::opcodeStartQuest); // 251
        extensions.registerInstruction("stopquest", "c", Fallout::opcodeStopQuest); // 249
        extensions.registerInstruction("completequest", "c", Fallout::opcodeCompleteQuest); // 110
        extensions.registerFunction("getquestrunning", 'l', "c", Fallout::opcodeGetQuestRunning); // 162
        extensions.registerFunction("getqr", 'l', "c", Fallout::opcodeGetQuestRunning); // 97
        extensions.registerFunction("getquestcompleted", 'l', "c", Fallout::opcodeGetQuestCompleted); // 153
        extensions.registerFunction("getqc", 'l', "c", Fallout::opcodeGetQuestCompleted); // 28
        extensions.registerInstruction("setquestdelay", "cf", Fallout::opcodeSetQuestDelay); // 120
        extensions.registerInstruction("completeallobjectives", "c", Fallout::opcodeCompleteAllObjectives); // 48
        extensions.registerInstruction("resetquest", "c", Fallout::opcodeResetQuest); // 4
        extensions.registerInstruction("forceactivequest", "c", Fallout::opcodeForceActiveQuest); // 7

        // Queries the scripts of the quests running at the start branch on
        // (tools/fnv-quests-census.py --startcalls: scripts of those quests
        // using each). Unimplemented they answered 0 -- midnight, outdoors,
        // never in combat, "button 0 pressed" -- and sent scripts the wrong way.
        extensions.registerFunction("getcurrenttime", 'f', "", Fallout::opcodeGetCurrentTime); // 8
        extensions.registerFunction("getdayofweek", 'l', "", Fallout::opcodeGetDayOfWeek); // 3
        extensions.registerFunction(
            "isininterior", 'l', "", Fallout::opcodeIsInInterior, Fallout::opcodeIsInInteriorExplicit); // 6
        extensions.registerFunction(
            "getinworldspace", 'l', "c", Fallout::opcodeGetInWorldspace, Fallout::opcodeGetInWorldspaceExplicit); // 9
        extensions.registerFunction(
            "getinsamecell", 'l', "c", Fallout::opcodeGetInSameCell, Fallout::opcodeGetInSameCellExplicit); // 4
        extensions.registerFunction("getglobalvalue", 'f', "c", Fallout::opcodeGetGlobalValue); // 4
        extensions.registerFunction(
            "isincombat", 'l', "", Fallout::opcodeIsInCombat, Fallout::opcodeIsInCombatExplicit); // 13
        extensions.registerFunction("getbuttonpressed", 'l', "", Fallout::opcodeGetButtonPressed); // 2

        // Dialogue. Counts are call sites in FalloutNV.esm's SCPT sources,
        // stage and INFO result scripts (tools/fnv-dialogue-census.py --calls).
        // SayTo <target> <topic> [force subtitle] [no head tracking]
        extensions.registerInstruction("sayto", "cc/ll", Fallout::opcodeSayTo, Fallout::opcodeSayToExplicit); // 693
        // Say <topic> [force subtitle] [actor] [no head tracking]
        extensions.registerInstruction("say", "c/lcl", Fallout::opcodeSay, Fallout::opcodeSayExplicit); // 155
        // StartConversation <target> [topic] [speaker location] [target location] [head track] [move]
        extensions.registerInstruction("startconversation", "c/cccll", Fallout::opcodeStartConversation,
            Fallout::opcodeStartConversationExplicit); // 93
        extensions.registerInstruction("addtopic", "c", Fallout::opcodeAddTopic); // 9
        extensions.registerFunction(
            "gettalkedtopc", 'l', "", Fallout::opcodeGetTalkedToPC, Fallout::opcodeGetTalkedToPCExplicit); // 12
        extensions.registerFunction(
            "istalking", 'l', "", Fallout::opcodeIsTalking, Fallout::opcodeIsTalkingExplicit); // 23
    }
}
