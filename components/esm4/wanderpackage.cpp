#include "wanderpackage.hpp"

#include "loadpack.hpp"

namespace ESM4
{
    std::optional<WanderSelection> getWanderParameters(const AIPackage& package)
    {
        if (package.mData.type != AIPackage::Type_Wander && package.mData.type != AIPackage::Type_Sandbox)
            return std::nullopt;
        const bool isSandbox = package.mData.type == AIPackage::Type_Sandbox;
        int radius = static_cast<int>(package.mLocation.radius);
        // Sandbox "In cell" (PLDT type 1) packages carry radius 0 and
        // cover the whole cell — e.g. the Prospector Saloon patrons'
        // GSPGSaloonSandboxPackage. Substitute a generous radius.
        if (radius <= 0 && isSandbox && package.mLocation.type == AIPackage::Location_InCell)
            radius = 1536;
        if (radius <= 0)
            return std::nullopt;
        const std::uint16_t sandboxFlags = isSandbox ? package.mTypeSpecificFlags : std::uint16_t(0);
        return WanderSelection{ radius, sandboxFlags, isSandbox };
    }

    std::optional<WanderSelection> selectWanderPackage(const std::vector<const AIPackage*>& packages)
    {
        for (const AIPackage* package : packages)
        {
            if (package == nullptr)
                continue;
            if (std::optional<WanderSelection> selection = getWanderParameters(*package))
                return selection;
        }
        return std::nullopt;
    }
}
