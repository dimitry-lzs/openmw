#include "bhkshape.hpp"

#include <BulletCollision/CollisionShapes/btBoxShape.h>
#include <BulletCollision/CollisionShapes/btCapsuleShape.h>
#include <BulletCollision/CollisionShapes/btCompoundShape.h>
#include <BulletCollision/CollisionShapes/btConvexHullShape.h>
#include <BulletCollision/CollisionShapes/btCylinderShape.h>
#include <BulletCollision/CollisionShapes/btMultiSphereShape.h>
#include <BulletCollision/CollisionShapes/btSphereShape.h>
#include <BulletCollision/CollisionShapes/btTriangleMesh.h>

#include <components/misc/convert.hpp>
#include <components/nif/data.hpp>
#include <components/nif/physics.hpp>
#include <components/resource/bulletshape.hpp>

namespace
{
    [[maybe_unused]] std::unique_ptr<btCompoundShape> wrapShape(
        std::unique_ptr<btCollisionShape> shape, const btTransform& transform)
    {
        auto compound = std::make_unique<btCompoundShape>();
        compound->addChildShape(transform, shape.release());
        return compound;
    }
}

namespace NifBullet
{
    std::unique_ptr<btCollisionShape> makeBhkShape(const Nif::bhkShape* shape)
    {
        if (shape == nullptr)
            return nullptr;

        switch (shape->mRecordType)
        {
            case Nif::RC_bhkBoxShape:
            {
                const auto& box = static_cast<const Nif::bhkBoxShape&>(*shape);
                return std::make_unique<btBoxShape>(Misc::Convert::toBullet(box.mExtents) * sHavokScale);
            }
            default:
                return nullptr;
        }
    }
}
