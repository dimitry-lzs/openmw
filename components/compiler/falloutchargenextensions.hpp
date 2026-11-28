#ifndef COMPILER_FALLOUTCHARGENEXTENSIONS_H
#define COMPILER_FALLOUTCHARGENEXTENSIONS_H

namespace Compiler
{
    class Extensions;

    /// GetPlayerName, ShowRaceMenu, ShowLoveTesterMenuParams,
    /// SetSPECIALPoints, AddSPECIALPoints, SetTagSkills, AddTagSkills,
    /// ShowTraitMenu, SexChange.
    void registerFalloutChargenExtensions(Extensions& extensions);
}

#endif
