#include "falloutperkextensions.hpp"

#include "extensions.hpp"
#include "opcodes.hpp"

namespace Compiler
{
    void registerFalloutPerkExtensions(Extensions& extensions)
    {
        // Call sites in FalloutNV.esm's SCPT sources, stage and dialogue
        // results (workspace tools/fnv-perks-census.py --calls).
        //
        // AddPerk, RemovePerk and HasPerk take the perk and an optional flag:
        // non-zero names the companion list (perks for the player's teammates).
        extensions.registerInstruction("addperk", "c/l", Fallout::opcodeAddPerk, Fallout::opcodeAddPerkExplicit); // 128
        extensions.registerInstruction(
            "removeperk", "c/l", Fallout::opcodeRemovePerk, Fallout::opcodeRemovePerkExplicit); // 211
        extensions.registerFunction(
            "hasperk", 'l', "c/l", Fallout::opcodeHasPerk, Fallout::opcodeHasPerkExplicit); // 49
        // SetPlayerTagSkill <skill> <slot 0..3>; IsPlayerTagSkill <skill>. The
        // skill reaches the opcode as a string literal, as GetAV's does.
        extensions.registerInstruction("setplayertagskill", "cl", Fallout::opcodeSetPlayerTagSkill,
            Fallout::opcodeSetPlayerTagSkillExplicit); // 23
        extensions.registerFunction("isplayertagskill", 'l', "c", Fallout::opcodeIsPlayerTagSkill,
            Fallout::opcodeIsPlayerTagSkillExplicit); // 23
        // The character menus with points to add (quest stage results).
        extensions.registerInstruction("addspecialpoints", "l", Fallout::opcodeAddSpecialPoints,
            Fallout::opcodeAddSpecialPointsExplicit); // 10
        extensions.registerInstruction(
            "addtagskills", "l", Fallout::opcodeAddTagSkills, Fallout::opcodeAddTagSkillsExplicit); // 1
    }
}
