#include "paths.hpp"

#include <string>

#include <components/vfs/manager.hpp>

namespace FaceGen
{
    namespace
    {
        VFS::Path::Normalized replaceExtension(
            VFS::Path::NormalizedView mesh, std::string_view suffix, std::string_view extension)
        {
            std::string value(mesh.value());
            const std::size_t dot = value.rfind('.');
            const std::size_t slash = value.rfind('/');
            if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
                return {};
            value.resize(dot);
            value += suffix;
            value += '.';
            value += extension;
            return VFS::Path::Normalized(value);
        }
    }

    VFS::Path::Normalized getShapeBasisPath(VFS::Path::NormalizedView mesh, std::string_view variant)
    {
        return replaceExtension(mesh, variant, "egm");
    }

    VFS::Path::Normalized getTextureBasisPath(VFS::Path::NormalizedView mesh)
    {
        return replaceExtension(mesh, {}, "egt");
    }

    bool hasShapeBasis(VFS::Path::NormalizedView mesh, const VFS::Manager& vfs)
    {
        for (std::string_view variant : { std::string_view(), sNoHatVariant, sHatVariant })
        {
            const VFS::Path::Normalized path = getShapeBasisPath(mesh, variant);
            if (!path.value().empty() && vfs.exists(path))
                return true;
        }
        return false;
    }
}
