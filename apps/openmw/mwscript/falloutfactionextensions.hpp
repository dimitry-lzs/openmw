#ifndef GAME_SCRIPT_FALLOUTFACTIONEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTFACTIONEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// FNV script functions of the faction and reputation family
    /// (MWMechanics::FalloutFactions).
    void installFalloutFactionOpcodes(Interpreter::Interpreter& interpreter);

    /// The fnvfactions, fnvfaction, fnvfactioncall, fnvreputations, fnvrepcall
    /// and fnvfactionrelation console commands.
    void installFalloutFactionDebugOpcodes(Interpreter::Interpreter& interpreter);
}

#endif
