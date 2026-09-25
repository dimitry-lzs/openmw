#ifndef GAME_SCRIPT_FALLOUTDEBUGEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTDEBUGEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// Console-only access to the Fallout script runtime: read and write a
    /// script's variables, and print what the runtime has compiled and run.
    /// The console compiles in the Morrowind dialect, so these are ordinary
    /// Morrowind instructions that reach across.
    namespace FalloutDebug
    {
        void installOpcodes(Interpreter::Interpreter& interpreter);
    }
}

#endif
