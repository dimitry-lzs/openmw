#ifndef GAME_SCRIPT_FALLOUTEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// Install the implementations of the Fallout function set. Kept apart
    /// from installOpcodes: these run against FalloutInterpreterContext and
    /// would be meaningless in a Morrowind script.
    void installFalloutOpcodes(Interpreter::Interpreter& interpreter);
}

#endif
