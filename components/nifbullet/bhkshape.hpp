#ifndef OPENMW_COMPONENTS_NIFBULLET_BHKSHAPE_HPP
#define OPENMW_COMPONENTS_NIFBULLET_BHKSHAPE_HPP

#include <cstdint>
#include <memory>

class btCollisionShape;

namespace Nif
{
    struct bhkShape;
}

namespace NifBullet
{
    // Bethesda Havok data in Oblivion/FO3/FNV is authored in Havok units,
    // 1 Havok unit = 7 game units.
    constexpr float sHavokScale = 7.f;

    // Translates a parsed Bethesda Havok shape tree into an equivalent Bullet
    // shape in the coordinate frame of the owning bhkWorldObject.
    // Returns nullptr for unsupported or degenerate shapes.
    std::unique_ptr<btCollisionShape> makeBhkShape(const Nif::bhkShape* shape);

    // Whether a body on the given Havok collision layer blocks actor movement
    // in the original engines. Foliage, debris and ragdoll layers do not.
    bool isCollidableHavokLayer(std::uint8_t layer, std::uint32_t bethVersion);
}

#endif
