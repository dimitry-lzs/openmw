#ifndef COMPILER_FALLOUTPACKAGEEXTENSIONS_H
#define COMPILER_FALLOUTPACKAGEEXTENSIONS_H

namespace Compiler
{
    class Extensions;

    /// EvaluatePackage, ResetAI, AddScriptPackage, RemoveScriptPackage,
    /// GetIsCurrentPackage, GetCurrentAIPackage, GetCurrentAIProcedure,
    /// SetRestrained, GetRestrained, Look, StopLook and the sitting queries.
    void registerFalloutPackageExtensions(Extensions& extensions);
}

#endif
