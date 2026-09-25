#include "reference.hpp"

#include <cmath>

namespace ESM4
{
    bool primitiveContains(
        const Primitive& primitive, const osg::Vec3f& origin, const osg::Quat& rotation, const osg::Vec3f& point)
    {
        const osg::Vec3f offset = point - origin;

        switch (primitive.mType)
        {
            case Primitive::Type_Box:
            {
                const osg::Vec3f local = rotation.inverse() * offset;
                return std::abs(local.x()) <= primitive.mBounds.x() && std::abs(local.y()) <= primitive.mBounds.y()
                    && std::abs(local.z()) <= primitive.mBounds.z();
            }
            case Primitive::Type_Sphere:
            {
                // The GECK writes the radius into all three bounds for a
                // sphere; read the first and do not assume the others agree.
                const float radius = primitive.mBounds.x();
                return offset.length2() <= radius * radius;
            }
            default:
                return false;
        }
    }
}
