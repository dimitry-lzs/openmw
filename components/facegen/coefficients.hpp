#ifndef OPENMW_COMPONENTS_FACEGEN_COEFFICIENTS_HPP
#define OPENMW_COMPONENTS_FACEGEN_COEFFICIENTS_HPP

#include <cstddef>
#include <span>
#include <vector>

namespace FaceGen
{
    // The coordinates a face is built from, for one basis (FGGS, FGGA or FGTS).
    //
    // An FO3/FNV NPC record does not store them: it stores how far the NPC is
    // from its race's own face for that sex, and the race record stores that
    // face. The four human races share one head mesh and one set of basis
    // files, so the race coordinates are all that makes them differ. Measured on
    // the game's own data: the face tint textures it ships under
    // textures/characters/facemods match the texture basis weighted by race +
    // NPC coordinates to within DXT noise (Joe Cobb: mean error 2.8 of 255),
    // and by the NPC's alone not at all (32.3) -- his own coordinates lighten
    // the skin his race darkens.
    //
    // Either side may be missing or shorter (a record without the subrecord);
    // what is absent counts as zero.
    std::vector<float> combineCoefficients(std::span<const float> race, std::span<const float> npc);

    // How many symmetric texture modes the game reads. Records store 50 and
    // the .egt files hold 50, but the textures the game ships are built from
    // the first 30 alone: fitting the basis to 60 shipped face textures across
    // every race and sex, the coordinate that reproduces the texture follows
    // race + NPC with a slope of 0.86 to 1.05 for each of modes 0-29 and of
    // 0.00 (+-0.04) for each of modes 30-49. The unread coordinates are not
    // small -- Joe Cobb's reach -11.5 -- so reading them paints a different
    // face (his lips come out red instead of brown).
    inline constexpr std::size_t sTextureModeCount = 30;

    // combineCoefficients() for the texture basis (FGTS): the sum, cut down to
    // the modes the game reads.
    std::vector<float> combineTextureCoefficients(std::span<const float> race, std::span<const float> npc);
}

#endif
