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
            case Nif::RC_bhkSphereShape:
            {
                const auto& sphere = static_cast<const Nif::bhkSphereShape&>(*shape);
                if (sphere.mRadius <= 0)
                    return nullptr;
                return std::make_unique<btSphereShape>(sphere.mRadius * sHavokScale);
            }
            case Nif::RC_bhkMultiSphereShape:
            {
                const auto& multiSphere = static_cast<const Nif::bhkMultiSphereShape&>(*shape);
                if (multiSphere.mSpheres.empty())
                    return nullptr;
                std::vector<btVector3> positions;
                std::vector<btScalar> radii;
                positions.reserve(multiSphere.mSpheres.size());
                radii.reserve(multiSphere.mSpheres.size());
                for (const osg::BoundingSpheref& sphere : multiSphere.mSpheres)
                {
                    positions.push_back(Misc::Convert::toBullet(sphere.center()) * sHavokScale);
                    radii.push_back(sphere.radius() * sHavokScale);
                }
                return std::make_unique<btMultiSphereShape>(
                    positions.data(), radii.data(), static_cast<int>(radii.size()));
            }
            default:
                return nullptr;
        }
    }
}
