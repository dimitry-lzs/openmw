#ifndef COMPILER_FALLOUTPERKEXTENSIONS_H
#define COMPILER_FALLOUTPERKEXTENSIONS_H

namespace Compiler
{
    class Extensions;

    /// AddPerk, RemovePerk, HasPerk, SetPlayerTagSkill, IsPlayerTagSkill,
    /// AddSPECIALPoints, AddTagSkills.
    void registerFalloutPerkExtensions(Extensions& extensions);
}

#endif
