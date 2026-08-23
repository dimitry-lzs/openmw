#include "settings.hpp"

#include <components/detournavigator/agentbounds.hpp>
#include <components/detournavigator/makenavmesh.hpp>
#include <components/detournavigator/preparednavmeshdata.hpp>
#include <components/detournavigator/recastmesh.hpp>
#include <components/detournavigator/recastmeshbuilder.hpp>
#include <components/detournavigator/settings.hpp>
#include <components/detournavigator/tilebounds.hpp>

#include <BulletCollision/CollisionShapes/btBvhTriangleMeshShape.h>
#include <BulletCollision/CollisionShapes/btTriangleMesh.h>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace
{
    using namespace DetourNavigator;

    struct DetourNavigatorMakeNavMeshTest : ::testing::Test
    {
        Settings mSettings = Tests::makeSettings();
        TileBounds mBounds;
        const Version mVersion{ 0, 0 };
        const AgentBounds mAgentBounds{ CollisionShapeType::Aabb, osg::Vec3f(29, 29, 66) };
        const ESM::RefId mWorldspace = ESM::RefId::stringRefId("worldspace");

        DetourNavigatorMakeNavMeshTest()
        {
            mBounds.mMin = osg::Vec2f(-1000, -1000);
            mBounds.mMax = osg::Vec2f(1000, 1000);
        }

        // a slab of ground, tilted by the given angle about the y axis
        static void makeSlab(std::vector<float>& vertices, std::vector<int>& indices, float degrees, float size)
        {
            const float rise = 2 * size * std::tan(degrees * osg::PIf / 180.0f);
            vertices = {
                -size, -size, 0, // vertex 0
                size, -size, rise, // vertex 1
                -size, size, 0, // vertex 2
                size, size, rise, // vertex 3
            };
            indices = { 0, 1, 2, 1, 3, 2 };
        }

        static btBvhTriangleMeshShape* makeSlabShape(btTriangleMesh& mesh, float degrees, float size)
        {
            const float rise = 2 * size * std::tan(degrees * osg::PIf / 180.0f);
            mesh.addTriangle(btVector3(-size, -size, 0), btVector3(size, -size, rise), btVector3(-size, size, 0));
            mesh.addTriangle(btVector3(size, -size, rise), btVector3(size, size, rise), btVector3(-size, size, 0));
            return new btBvhTriangleMeshShape(&mesh, true);
        }

        std::unique_ptr<PreparedNavMeshData> prepare(const std::shared_ptr<RecastMesh>& recastMesh) const
        {
            return prepareNavMeshTileData(
                *recastMesh, mWorldspace, TilePosition(0, 0), mAgentBounds, mSettings.mRecast);
        }
    };

    TEST_F(DetourNavigatorMakeNavMeshTest, authored_surface_alone_should_produce_a_tile)
    {
        std::vector<float> vertices;
        std::vector<int> indices;
        makeSlab(vertices, indices, 0, 300);

        RecastMeshBuilder builder(mBounds);
        builder.addNavMeshSurface(vertices, indices);
        const auto data = prepare(std::move(builder).create(mVersion));

        ASSERT_NE(data, nullptr);
        EXPECT_GT(data->mPolyMesh.npolys, 0);
    }

    TEST_F(DetourNavigatorMakeNavMeshTest, steep_authored_surface_should_survive_the_slope_filter)
    {
        // Bethesda marked 3.04% of FalloutNV.esm's navmesh steeper than the
        // engine's slope limit; putting an authored surface through that filter
        // would silently drop the ramps and steep stairs actors are meant to use
        std::vector<float> vertices;
        std::vector<int> indices;
        makeSlab(vertices, indices, 60, 300);

        RecastMeshBuilder builder(mBounds);
        builder.addNavMeshSurface(vertices, indices);
        const auto data = prepare(std::move(builder).create(mVersion));

        ASSERT_NE(data, nullptr);
        EXPECT_GT(data->mPolyMesh.npolys, 0);
    }

    TEST_F(DetourNavigatorMakeNavMeshTest, steep_collision_geometry_should_still_be_discarded)
    {
        // the same slope offered as collision must keep being rejected: the
        // filter is right about geometry that was only guessed to be walkable
        btTriangleMesh mesh;
        std::unique_ptr<btBvhTriangleMeshShape> shape(makeSlabShape(mesh, 60, 300));

        RecastMeshBuilder builder(mBounds);
        builder.addObject(static_cast<const btCollisionShape&>(*shape), btTransform::getIdentity(), AreaType_ground,
            osg::ref_ptr<const Resource::BulletShape>(nullptr),
            ObjectTransform{ ESM::Position{ { 0, 0, 0 }, { 0, 0, 0 } }, 0.0f });
        const auto data = prepare(std::move(builder).create(mVersion));

        EXPECT_TRUE(data == nullptr || data->mPolyMesh.npolys == 0);
    }

    TEST_F(DetourNavigatorMakeNavMeshTest, gentle_collision_geometry_should_still_produce_a_tile)
    {
        btTriangleMesh mesh;
        std::unique_ptr<btBvhTriangleMeshShape> shape(makeSlabShape(mesh, 0, 300));

        RecastMeshBuilder builder(mBounds);
        builder.addObject(static_cast<const btCollisionShape&>(*shape), btTransform::getIdentity(), AreaType_ground,
            osg::ref_ptr<const Resource::BulletShape>(nullptr),
            ObjectTransform{ ESM::Position{ { 0, 0, 0 }, { 0, 0, 0 } }, 0.0f });
        const auto data = prepare(std::move(builder).create(mVersion));

        ASSERT_NE(data, nullptr);
        EXPECT_GT(data->mPolyMesh.npolys, 0);
    }

    TEST_F(DetourNavigatorMakeNavMeshTest, empty_recast_mesh_is_empty)
    {
        RecastMeshBuilder builder(mBounds);
        EXPECT_TRUE(isEmpty(*std::move(builder).create(mVersion)));
    }

    TEST_F(DetourNavigatorMakeNavMeshTest, recast_mesh_with_only_an_authored_surface_is_not_empty)
    {
        std::vector<float> vertices;
        std::vector<int> indices;
        makeSlab(vertices, indices, 0, 300);

        RecastMeshBuilder builder(mBounds);
        builder.addNavMeshSurface(vertices, indices);
        EXPECT_FALSE(isEmpty(*std::move(builder).create(mVersion)));
    }
}
