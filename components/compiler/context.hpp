#ifndef COMPILER_CONTEXT_H_INCLUDED
#define COMPILER_CONTEXT_H_INCLUDED

#include <string>
#include <string_view>
namespace ESM
{
    class RefId;
}

namespace Compiler
{
    class Extensions;

    /// Which flavour of the language is being compiled. Fallout 3/New Vegas
    /// Obscript is a descendant of the Morrowind script language: same
    /// comments, control flow, assignments and typed locals, but a `.` where
    /// Morrowind writes `->`, its own type words, and a script made of named
    /// blocks rather than one body.
    enum class Dialect
    {
        Morrowind,
        Fallout,
    };

    class Context
    {
        const Extensions* mExtensions;

    public:
        Context()
            : mExtensions(nullptr)
        {
        }

        virtual ~Context() = default;

        virtual bool canDeclareLocals() const = 0;
        ///< Is the compiler allowed to declare local variables?

        virtual Dialect getDialect() const { return Dialect::Morrowind; }
        ///< Which language flavour is being compiled.

        virtual void reportMissingFunction(std::string_view name) const {}
        ///< A call the extensions table does not know, which compiled to a
        /// no-op. Fallout scripts name 1785 distinct functions with a long
        /// tail, so this is the normal case rather than an error, and the
        /// list of names is how the next batch to implement is chosen.

        void setExtensions(const Extensions* extensions = nullptr) { mExtensions = extensions; }

        const Extensions* getExtensions() const { return mExtensions; }

        virtual char getGlobalType(const std::string& name) const = 0;
        ///< 'l: long, 's': short, 'f': float, ' ': does not exist.

        virtual std::pair<char, bool> getMemberType(const std::string& name, const ESM::RefId& id) const = 0;
        ///< Return type of member variable \a name in script \a id or in script of reference of
        /// \a id
        /// \return first: 'l: long, 's': short, 'f': float, ' ': does not exist.
        /// second: true: script of reference

        virtual bool isId(const ESM::RefId& name) const = 0;
        ///< Does \a name match an ID, that can be referenced?
    };
}

#endif
