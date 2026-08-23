#ifndef COMPILER_LOCALS_H_INCLUDED
#define COMPILER_LOCALS_H_INCLUDED

#include <iosfwd>
#include <string>
#include <string_view>
#include <vector>

namespace Compiler
{
    /// \brief Local variable declarations

    class Locals
    {
        std::vector<std::string> mShorts;
        std::vector<std::string> mLongs;
        std::vector<std::string> mFloats;
        // Fallout's `ref` locals, which are stored as longs: a FormId fits in
        // one, and the compiler only needs to know which longs name a
        // reference so that `rTarget.Enable` can find its target.
        std::vector<std::string> mReferences;

        std::vector<std::string>& get(char type);

    public:
        char getType(std::string_view name) const;
        ///< 's': short, 'l': long, 'f': float, ' ': does not exist.

        int getIndex(std::string_view name) const;
        ///< return index for local variable \a name (-1: does not exist).

        bool search(char type, std::string_view name) const;

        /// Return index for local variable \a name of type \a type (-1: variable does not
        /// exit).
        int searchIndex(char type, std::string_view name) const;

        const std::vector<std::string>& get(char type) const;

        void write(std::ostream& localFile) const;
        ///< write declarations to file.

        void declare(char type, std::string_view name);
        ///< declares a variable.

        void declareReference(std::string_view name);
        ///< declares a Fallout `ref` local: a long that holds a reference.

        bool isReference(std::string_view name) const;
        ///< is \a name a Fallout `ref` local? Always false for Morrowind.

        void clear();
        ///< remove all declarations.
    };
}

#endif
