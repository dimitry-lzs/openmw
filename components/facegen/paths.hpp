#ifndef OPENMW_COMPONENTS_FACEGEN_PATHS_HPP
#define OPENMW_COMPONENTS_FACEGEN_PATHS_HPP

#include <string_view>

#include <components/vfs/pathutil.hpp>

namespace VFS
{
    class Manager;
}

namespace FaceGen
{
    // Where the game keeps the FaceGen files of a mesh: next to it, under the
    // mesh's own name.
    //
    //   head/headhuman.nif  ->  head/headhuman.egm (shape), head/headhuman.egt (texture)
    //
    // A hair mesh holds two shapes, the whole style and what is left of it
    // under headgear, and ships a shape basis for each instead of one for the
    // file: hair/hairbase.nif -> hair/hairbasenohat.egm, hair/hairbasehat.egm.
    inline constexpr std::string_view sNoHatVariant = "nohat";
    inline constexpr std::string_view sHatVariant = "hat";

    /// The shape basis of a mesh, or of one variant of a hair mesh. Empty if the mesh path has no extension.
    VFS::Path::Normalized getShapeBasisPath(VFS::Path::NormalizedView mesh, std::string_view variant = {});

    /// The texture basis of a mesh. Empty if the mesh path has no extension.
    VFS::Path::Normalized getTextureBasisPath(VFS::Path::NormalizedView mesh);

    /// Whether the game ships a shape basis for this mesh, under any of the three names. Such a mesh is
    /// reshaped per actor, vertex by vertex in the order and the frame the file stores them in, so
    /// nothing may reorder, merge or transform its vertices beforehand.
    bool hasShapeBasis(VFS::Path::NormalizedView mesh, const VFS::Manager& vfs);
}

#endif
