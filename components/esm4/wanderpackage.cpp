#include "wanderpackage.hpp"

#include "loadpack.hpp"

namespace ESM4
{
    std::optional<WanderSelection> selectWanderPackage(const std::vector<const AIPackage*>& packages)
    {
        for (const AIPackage* package : packages)
        {
            if (package == nullptr)
                continue;
            if (package->mData.type != AIPackage::Type_Wander && package->mData.type != AIPackage::Type_Sandbox)
                continue;
            if (package->mLocation.radius <= 0)
                continue;
            return WanderSelection{ static_cast<int>(package->mLocation.radius) };
        }
        return std::nullopt;
    }
}
