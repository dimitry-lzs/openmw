#ifndef COMPILER_FALLOUTFRAGMENT_H_INCLUDED
#define COMPILER_FALLOUTFRAGMENT_H_INCLUDED

#include <string_view>

#include <components/interpreter/program.hpp>

#include "locals.hpp"

namespace Compiler
{
    class Context;
    class ErrorHandler;

    /// A Fallout 3/New Vegas result script: statements with no `scn` header
    /// and no `begin` blocks. Quest stages carry them (737 in FalloutNV.esm),
    /// and so do dialogue responses, packages and terminal entries.
    struct FalloutFragment
    {
        /// What the fragment declares itself. None of the game's stage result
        /// scripts declare anything; they name quest variables through the
        /// quest (`set VMQ01.bDone to 1`).
        Locals mLocals;
        Interpreter::Program mProgram;
    };

    /// Compile \a source as one statement list, in the Fallout dialect of
    /// \a context. Errors go to \a errorHandler; \return false when the source
    /// could not be read at all (the handler says why). Check
    /// ErrorHandler::isGood for the softer errors, as the whole-script parser
    /// does.
    bool compileFalloutFragment(
        std::string_view source, ErrorHandler& errorHandler, const Context& context, FalloutFragment& out);
}

#endif
