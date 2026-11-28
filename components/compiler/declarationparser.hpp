#ifndef COMPILER_DECLARATIONPARSER_H_INCLUDED
#define COMPILER_DECLARATIONPARSER_H_INCLUDED

#include "parser.hpp"

namespace Compiler
{
    class Locals;

    class DeclarationParser : public Parser
    {
        enum State
        {
            State_Begin,
            State_Name,
            State_End
        };

        Locals& mLocals;
        State mState;
        char mType;
        bool mReference;

        /// Fallout: a number after the declared name starts text the GECK
        /// ignores. \return was it skipped?
        bool skipFalloutTrailingText(const TokenLoc& loc, Scanner& scanner);

    public:
        DeclarationParser(ErrorHandler& errorHandler, const Context& context, Locals& locals);

        /// Start parsing a declaration whose type word the caller has already
        /// read. Fallout spells two of its types (`int`, `ref`) with words the
        /// scanner does not know as keywords.
        void startWithType(char type);

        bool parseName(const std::string& name, const TokenLoc& loc, Scanner& scanner) override;
        ///< Handle a name token.
        /// \return fetch another token?

        bool parseKeyword(int keyword, const TokenLoc& loc, Scanner& scanner) override;
        ///< Handle a keyword token.
        /// \return fetch another token?

        bool parseSpecial(int code, const TokenLoc& loc, Scanner& scanner) override;
        ///< Handle a special character token.
        /// \return fetch another token?

        bool parseInt(int value, const TokenLoc& loc, Scanner& scanner) override;

        bool parseFloat(float value, const TokenLoc& loc, Scanner& scanner) override;
        ///< Handle an int token.
        /// \return fetch another token?

        void parseEOF(Scanner& scanner) override;
        ///< A finished declaration at the end of the file is complete: 81 of
        /// FalloutNV.esm's scripts are nothing but declarations and stop right
        /// after the last one.

        void reset() override;
    };
}

#endif
