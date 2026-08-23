#ifndef COMPILER_FALLOUTEXTENSIONS_H_INCLUDED
#define COMPILER_FALLOUTEXTENSIONS_H_INCLUDED

namespace Compiler
{
    class Extensions;

    /// Register the Fallout 3/New Vegas functions the engine implements.
    ///
    /// The list is deliberately short. Measured over the 2576 scripts of
    /// FalloutNV.esm (workspace tools/scptcensus.py), the corpus names 1785
    /// distinct functions and 829 of them are used by a single script, so no
    /// table short of the whole game's API makes every script compile. What
    /// the table decides is which calls *do* something; everything else
    /// compiles to a no-op that names itself, and the census of those names is
    /// what picks the next batch.
    void registerFalloutExtensions(Extensions& extensions);
}

#endif
