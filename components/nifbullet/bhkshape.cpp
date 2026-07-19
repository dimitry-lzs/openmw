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
#include <components/nif/niffile.hpp>
#include <components/nif/physics.hpp>
#include <components/resource/bulletshape.hpp>

namespace
{
    std::unique_ptr<btCompoundShape> wrapShape(
        std::unique_ptr<btCollisionShape> shape, const btTransform& transform)
    {
        auto compound = std::make_unique<btCompoundShape>();
        compound->addChildShape(transform, shape.release());
        return compound;
    }
}

namespace NifBullet
{
    bool isCollidableHavokLayer(std::uint8_t layer, std::uint32_t bethVersion)
    {
        // Layer semantics per the GECK wiki ("Collision layer") and niftools
        // nif.xml enums. Values up to 15 mean the same in Oblivion and FO3/FNV;
        // higher values diverge between OblivionLayer and Fallout3Layer.
        switch (layer)
        {
            case 3: // OL/FOL_TRANSPARENT: "Actors can pass through this layer"
            case 8: // OL/FOL_BIPED: actor ragdoll bodies, not world collision
            case 11: // OL/FOL_WATER
            case 12: // OL/FOL_TRIGGER
            case 15: // OL/FOL_NONCOLLIDABLE: "Nothing collides with this"
                return false;
            default:
                break;
        }
        if (bethVersion >= Nif::NIFFile::BethVersion::BETHVER_FO3)
        {
            switch (layer)
            {
                case 19: // FOL_DEBRIS_SMALL
                case 20: // FOL_DEBRIS_LARGE
                case 25: // FOL_SHELLCASING
                case 26: // FOL_TRANSPARENT_SMALL: same as TRANSPARENT for actors
                case 28: // FOL_TRANSPARENT_SMALL_ANIM
                case 29: // FOL_DEADBIP
                    return false;
                default:
                    break;
            }
        }
        return true;
    }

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
            case Nif::RC_bhkCapsuleShape:
            {
                const auto& capsule = static_cast<const Nif::bhkCapsuleShape&>(*shape);
                if (capsule.mRadius <= 0)
                    return nullptr;
                const btVector3 point1 = Misc::Convert::toBullet(capsule.mPoint1) * sHavokScale;
                const btVector3 point2 = Misc::Convert::toBullet(capsule.mPoint2) * sHavokScale;
                const btScalar radius = capsule.mRadius * sHavokScale;
                const btVector3 axis = point2 - point1;
                const btScalar height = axis.length();
                if (height < SIMD_EPSILON)
                    return wrapShape(std::make_unique<btSphereShape>(radius),
                        btTransform(btQuaternion::getIdentity(), point1));
                return wrapShape(std::make_unique<btCapsuleShapeZ>(radius, height),
                    btTransform(shortestArcQuat(btVector3(0, 0, 1), axis / height), (point1 + point2) * 0.5f));
            }
            case Nif::RC_bhkCylinderShape:
            {
                const auto& cylinder = static_cast<const Nif::bhkCylinderShape&>(*shape);
                if (cylinder.mCylinderRadius <= 0)
                    return nullptr;
                const btVector3 pointA(cylinder.mVertexA.x() * sHavokScale, cylinder.mVertexA.y() * sHavokScale,
                    cylinder.mVertexA.z() * sHavokScale);
                const btVector3 pointB(cylinder.mVertexB.x() * sHavokScale, cylinder.mVertexB.y() * sHavokScale,
                    cylinder.mVertexB.z() * sHavokScale);
                const btScalar radius = cylinder.mCylinderRadius * sHavokScale;
                const btVector3 axis = pointB - pointA;
                const btScalar height = axis.length();
                if (height < SIMD_EPSILON)
                    return nullptr;
                return wrapShape(std::make_unique<btCylinderShapeZ>(btVector3(radius, radius, height * 0.5f)),
                    btTransform(shortestArcQuat(btVector3(0, 0, 1), axis / height), (pointA + pointB) * 0.5f));
            }
            case Nif::RC_bhkConvexVerticesShape:
            {
                const auto& convex = static_cast<const Nif::bhkConvexVerticesShape&>(*shape);
                if (convex.mVertices.empty())
                    return nullptr;
                auto hull = std::make_unique<btConvexHullShape>();
                for (const osg::Vec4f& vertex : convex.mVertices)
                    hull->addPoint(btVector3(vertex.x(), vertex.y(), vertex.z()) * sHavokScale, false);
                hull->recalcLocalAabb();
                return hull;
            }
            case Nif::RC_bhkConvexTransformShape:
            {
                // Also covers bhkTransformShape: both parse into bhkConvexTransformShape.
                const auto& transformShape = static_cast<const Nif::bhkConvexTransformShape&>(*shape);
                if (transformShape.mShape.empty())
                    return nullptr;
                std::unique_ptr<btCollisionShape> child = makeBhkShape(transformShape.mShape.getPtr());
                if (child == nullptr)
                    return nullptr;
                const osg::Matrixf& matrix = transformShape.mTransform;
                btTransform transform;
                transform.setOrigin(Misc::Convert::toBullet(matrix.getTrans()) * sHavokScale);
                for (int row = 0; row < 3; ++row)
                    for (int column = 0; column < 3; ++column)
                        transform.getBasis()[row][column] = matrix(column, row);
                return wrapShape(std::move(child), transform);
            }
            case Nif::RC_bhkListShape:
            {
                const auto& list = static_cast<const Nif::bhkListShape&>(*shape);
                auto compound = std::make_unique<btCompoundShape>();
                for (const auto& subShape : list.mSubshapes)
                {
                    if (subShape.empty())
                        continue;
                    if (std::unique_ptr<btCollisionShape> child = makeBhkShape(subShape.getPtr()))
                        compound->addChildShape(btTransform::getIdentity(), child.release());
                }
                if (compound->getNumChildShapes() == 0)
                    return nullptr;
                return compound;
            }
            case Nif::RC_bhkMoppBvTreeShape:
            {
                // The MOPP acceleration structure is Havok-specific; Bullet builds its own BVH.
                const auto& mopp = static_cast<const Nif::bhkMoppBvTreeShape&>(*shape);
                if (mopp.mShape.empty())
                    return nullptr;
                return makeBhkShape(mopp.mShape.getPtr());
            }
            case Nif::RC_bhkPackedNiTriStripsShape:
            {
                const auto& packed = static_cast<const Nif::bhkPackedNiTriStripsShape&>(*shape);
                if (packed.mData.empty())
                    return nullptr;
                const Nif::hkPackedNiTriStripsData& data = *packed.mData.getPtr();
                if (data.mTriangles.empty() || data.mVertices.empty())
                    return nullptr;
                auto mesh = std::make_unique<btTriangleMesh>(false);
                for (const Nif::TriangleData& triangle : data.mTriangles)
                {
                    if (triangle.mTriangle[0] >= data.mVertices.size()
                        || triangle.mTriangle[1] >= data.mVertices.size()
                        || triangle.mTriangle[2] >= data.mVertices.size())
                        continue;
                    mesh->addTriangle(Misc::Convert::toBullet(data.mVertices[triangle.mTriangle[0]]) * sHavokScale,
                        Misc::Convert::toBullet(data.mVertices[triangle.mTriangle[1]]) * sHavokScale,
                        Misc::Convert::toBullet(data.mVertices[triangle.mTriangle[2]]) * sHavokScale);
                }
                if (mesh->getNumTriangles() == 0)
                    return nullptr;
                return std::make_unique<Resource::TriangleMeshShape>(mesh.release(), true);
            }
            case Nif::RC_bhkNiTriStripsShape:
            {
                const auto& strips = static_cast<const Nif::bhkNiTriStripsShape&>(*shape);
                // Unlike other bhk shapes this reuses render-style NiTriStripsData:
                // vertices are in game units, scaled by the record's own factor.
                const osg::Vec3f scale(strips.mScale.x(), strips.mScale.y(), strips.mScale.z());
                auto mesh = std::make_unique<btTriangleMesh>(false);
                for (const auto& dataPtr : strips.mData)
                {
                    if (dataPtr.empty())
                        continue;
                    const Nif::NiTriStripsData& data = *dataPtr.getPtr();
                    for (const std::vector<unsigned short>& strip : data.mStrips)
                    {
                        if (strip.size() < 3)
                            continue;
                        unsigned short a;
                        unsigned short b = strip[0];
                        unsigned short c = strip[1];
                        for (std::size_t i = 2; i < strip.size(); ++i)
                        {
                            a = b;
                            b = c;
                            c = strip[i];
                            if (a == b || b == c || a == c)
                                continue;
                            if (a >= data.mVertices.size() || b >= data.mVertices.size()
                                || c >= data.mVertices.size())
                                continue;
                            const btVector3 v0
                                = Misc::Convert::toBullet(osg::componentMultiply(data.mVertices[a], scale));
                            const btVector3 v1
                                = Misc::Convert::toBullet(osg::componentMultiply(data.mVertices[b], scale));
                            const btVector3 v2
                                = Misc::Convert::toBullet(osg::componentMultiply(data.mVertices[c], scale));
                            if (i % 2 == 0)
                                mesh->addTriangle(v0, v1, v2);
                            else
                                mesh->addTriangle(v0, v2, v1);
                        }
                    }
                }
                if (mesh->getNumTriangles() == 0)
                    return nullptr;
                return std::make_unique<Resource::TriangleMeshShape>(mesh.release(), true);
            }
            default:
                return nullptr;
        }
    }
}
