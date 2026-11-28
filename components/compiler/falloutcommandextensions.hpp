#ifndef COMPONENTS_COMPILER_FALLOUTCOMMANDEXTENSIONS_H
#define COMPONENTS_COMPILER_FALLOUTCOMMANDEXTENSIONS_H

namespace Compiler
{
    class Extensions;

    /// World and actor commands of the FNV script language: player controls,
    /// destroyed and open state, placing objects, animation, sound, actor flags,
    /// game settings.
    void registerFalloutCommandExtensions(Extensions& extensions);
}

#endif
