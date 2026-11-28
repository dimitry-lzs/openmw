#include "falloutfragment.hpp"

#include <sstream>
#include <string>

#include "context.hpp"
#include "errorhandler.hpp"
#include "exception.hpp"
#include "scanner.hpp"
#include "scriptparser.hpp"

namespace Compiler
{
    bool compileFalloutFragment(
        std::string_view source, ErrorHandler& errorHandler, const Context& context, FalloutFragment& out)
    {
        out = FalloutFragment();
        // A fragment is exactly the body of a block, so it goes through the
        // same statement parser the blocks of a whole script do -- only
        // without an `end` to stop at: the end of the text is the end.
        ScriptParser parser(errorHandler, context, out.mLocals, /*end=*/false);
        // Most stage result scripts end without a newline, and a statement
        // the end of the text cuts short is still a whole statement.
        std::string text(source);
        if (text.empty() || text.back() != '\n')
            text.push_back('\n');
        std::istringstream input{ text };
        Scanner scanner(errorHandler, input, context.getExtensions());
        try
        {
            scanner.scan(parser);
        }
        catch (const SourceException&)
        {
            // Already reported through the error handler.
            return false;
        }
        out.mProgram = parser.getProgram();
        return true;
    }
}
