/*
  Copyright (C) 2020 cc9cii

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.

  cc9cii cc9c@iinet.net.au

  Much of the information on the data structures are based on the information
  from Tes4Mod:Mod_File_Format and Tes5Mod:File_Formats but also refined by
  trial & error.  See http://en.uesp.net/wiki for details.

*/
#ifndef ESM4_REFERENCE_H
#define ESM4_REFERENCE_H

#include <cstdint>
#include <string>

#include <osg/Quat>
#include <osg/Vec3f>

#include <components/esm/formid.hpp>
#include <components/esm/position.hpp>

namespace ESM4
{
    /// XPRM: the volume a reference occupies in its own right, with no mesh
    /// behind it. This is what gives a trigger its shape -- FalloutNV.esm
    /// ships 5677 of them, 2436 boxes, 130 spheres and 3111 of type 3.
    struct Primitive
    {
        enum Type
        {
            Type_Box = 1,
            Type_Sphere = 2,
        };

        /// Half-extents, in the reference's own rotated frame. Every FNV
        /// reference that carries XPRM also carries XMBO -- "bound half
        /// extents" -- and the two hold bit-identical floats.
        osg::Vec3f mBounds;
        /// Kept as read rather than as an enum: type 3 outnumbers the box in
        /// the base game, and an unknown type must be visible as itself.
        std::uint32_t mType = 0;
    };

    /// Is \a point inside \a primitive, placed at \a origin and turned by
    /// \a rotation? Bounds are half-extents in the reference's own frame, so
    /// a box reaches from -bounds to +bounds around its origin. A primitive
    /// whose type is neither box nor sphere contains nothing: 3111 of the base
    /// game's 5677 are type 3, and what that type means is not yet known.
    bool primitiveContains(
        const Primitive& primitive, const osg::Vec3f& origin, const osg::Quat& rotation, const osg::Vec3f& point);

    // REFR, ACHR, ACRE
    struct EnableParent
    {
        ESM::FormId parent;
        std::uint32_t flags;

        enum Flags
        {
            Flag_Inversed = 0x1, // Set enable state opposite to the parent
            Flag_PopIn = 0x2,
        };
    };

    struct LODReference
    {
        ESM::FormId baseObj;
        ESM::Position placement;
        float scale;
    };
}

#endif // ESM4_REFERENCE_H
