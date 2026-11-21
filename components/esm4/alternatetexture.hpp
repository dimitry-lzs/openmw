#ifndef OPENMW_COMPONENTS_ESM4_ALTERNATETEXTURE_H
#define OPENMW_COMPONENTS_ESM4_ALTERNATETEXTURE_H

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace ESM4
{
    // One entry of a FO3/FNV MODS subrecord ("alternate textures"): the record
    // reuses a mesh and swaps the texture set of one of its shapes. This is how
    // a handful of beard meshes become twice as many beards -- Joe Cobb's
    // "Chin Scruff" is the long goatee's mesh wearing the circle beard's
    // textures.
    struct AlternateTexture
    {
        std::string mShapeName; // the shape in the mesh, e.g. "BeardGoatee:0"
        std::uint32_t mTextureSet = 0; // TXST form id as stored; the caller maps it to the load order
        std::int32_t mIndex = 0;
    };

    /// Decodes a MODS subrecord: a count, then per entry a length-prefixed, unterminated shape name, a
    /// form id and an index. Returns nothing at all unless the data is exactly that: other games store
    /// something else under the same name (a lone form id in FO4), and half a list is worse than none.
    std::vector<AlternateTexture> decodeAlternateTextures(std::span<const char> data);
}

#endif
