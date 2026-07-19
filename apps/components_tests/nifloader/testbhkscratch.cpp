// TEMPORARY debug harness (not for commit): loads real NIF files through
// BulletNifLoader and prints the resulting compound children and AABBs.
// Enable by setting BHK_SCRATCH_DIR to a directory containing .nif files.
#include <components/files/constrainedfilestream.hpp>
#include <components/nif/niffile.hpp>
#include <components/nifbullet/bulletnifloader.hpp>
#include <components/resource/bulletshape.hpp>

#include <BulletCollision/CollisionShapes/btCompoundShape.h>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <iostream>

namespace
{
    void printShape(const btCollisionShape* shape, int depth)
    {
        std::string pad(depth * 2, ' ');
        if (shape == nullptr)
        {
            std::cout << pad << "null shape\n";
            return;
        }
        btVector3 aabbMin, aabbMax;
        shape->getAabb(btTransform::getIdentity(), aabbMin, aabbMax);
        std::cout << pad << shape->getName() << " aabb min(" << aabbMin.x() << ", " << aabbMin.y() << ", "
                  << aabbMin.z() << ") max(" << aabbMax.x() << ", " << aabbMax.y() << ", " << aabbMax.z() << ")\n";
        if (shape->getShapeType() == COMPOUND_SHAPE_PROXYTYPE)
        {
            const auto* compound = static_cast<const btCompoundShape*>(shape);
            for (int i = 0; i < compound->getNumChildShapes(); ++i)
            {
                const btTransform& t = compound->getChildTransform(i);
                const btQuaternion q = t.getRotation();
                std::cout << pad << "  child " << i << " origin(" << t.getOrigin().x() << ", " << t.getOrigin().y()
                          << ", " << t.getOrigin().z() << ") quat(" << q.x() << ", " << q.y() << ", " << q.z() << ", "
                          << q.w() << ")\n";
                printShape(compound->getChildShape(i), depth + 2);
            }
        }
    }
}

TEST(BhkScratch, dump_real_files)
{
    const char* dir = std::getenv("BHK_SCRATCH_DIR");
    if (dir == nullptr)
        GTEST_SKIP() << "BHK_SCRATCH_DIR not set";
    for (const auto& entry : std::filesystem::directory_iterator(dir))
    {
        if (entry.path().extension() != ".nif")
            continue;
        Nif::NIFFile file(VFS::Path::Normalized(entry.path().filename().string()));
        Nif::Reader reader(file, nullptr);
        reader.parse(Files::openConstrainedFileStream(entry.path()));

        NifBullet::BulletNifLoader loader;
        osg::ref_ptr<Resource::BulletShape> shape = loader.load(file);
        std::cout << "==== " << entry.path().filename().string() << "\n";
        if (shape->mCollisionShape == nullptr)
            std::cout << "  NO COLLISION SHAPE\n";
        else
            printShape(shape->mCollisionShape.get(), 1);
    }
}
