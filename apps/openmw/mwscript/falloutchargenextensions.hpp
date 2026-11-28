#ifndef GAME_SCRIPT_FALLOUTCHARGENEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTCHARGENEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// GetPlayerName, ShowRaceMenu, ShowLoveTesterMenuParams, SetSPECIALPoints,
    /// AddSPECIALPoints, SetTagSkills, AddTagSkills, ShowTraitMenu, SexChange.
    void installFalloutChargenOpcodes(Interpreter::Interpreter& interpreter);

    /// fnvchargen, fnvchargenopen, fnvchargentext, fnvchargenselect,
    /// fnvchargenup, fnvchargendown, fnvchargenset, fnvchargenconfirm,
    /// fnvchargenback, fnvchargenreset, fnvchargencancel (console,
    /// --script-console).
    void installFalloutChargenDebugOpcodes(Interpreter::Interpreter& interpreter);
}

#endif
