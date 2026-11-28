#include "falloutchargenextensions.hpp"

#include "extensions.hpp"
#include "opcodes.hpp"

namespace Compiler
{
    void registerFalloutChargenExtensions(Extensions& extensions)
    {
        // Call sites in FalloutNV.esm (SCPT sources and stage results, workspace
        // tools/fnv-chargen-census.py). Argument forms are the original's:
        // the menus' point counts are whole numbers.
        using namespace Fallout;
        extensions.registerInstruction("getplayername", "", opcodeGetPlayerName); // 2
        extensions.registerInstruction("showracemenu", "", opcodeShowRaceMenu); // 2
        // The Vigor Tester; without its total the menu takes 35.
        extensions.registerInstruction("showlovetestermenuparams", "/l", opcodeShowLoveTesterMenu); // 1
        extensions.registerInstruction("setspecialpoints", "l", opcodeSetSpecialPoints); // 1
        extensions.registerInstruction("addspecialpoints", "l", opcodeAddSpecialPoints); // 0
        // SetTagSkills <count> [show the tags the player has: 1, the default].
        extensions.registerInstruction("settagskills", "l/l", opcodeSetTagSkills); // 2
        extensions.registerInstruction("addtagskills", "l", opcodeAddTagSkills); // 0
        extensions.registerInstruction("showtraitmenu", "", opcodeShowTraitMenu); // 2
        // SexChange <male|female> [use the race's default face].
        extensions.registerInstruction("sexchange", "c/l", opcodeSexChange, opcodeSexChangeExplicit); // 12
    }
}
