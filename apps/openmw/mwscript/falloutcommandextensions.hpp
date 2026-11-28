#ifndef GAME_SCRIPT_FALLOUTCOMMANDEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTCOMMANDEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// World and actor commands (falloutcommands.hpp), and the compiler's
    /// "operands left over" stop.
    void installFalloutCommandOpcodes(Interpreter::Interpreter& interpreter);

    /// fnvcommandstate, fnvcontrols, fnvplaceatme.
    void installFalloutCommandDebugOpcodes(Interpreter::Interpreter& interpreter);
}

#endif
