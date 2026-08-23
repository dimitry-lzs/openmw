#include "settings.hpp"

#include <components/detournavigator/agentbounds.hpp>
#include <components/detournavigator/makenavmesh.hpp>
#include <components/detournavigator/preparednavmeshdata.hpp>
#include <components/detournavigator/recastmesh.hpp>
#include <components/detournavigator/recastmeshbuilder.hpp>
#include <components/detournavigator/settings.hpp>
#include <components/detournavigator/tilebounds.hpp>

#include <BulletCollision/CollisionShapes/btBoxShape.h>
#include <BulletCollision/CollisionShapes/btBvhTriangleMeshShape.h>
#include <BulletCollision/CollisionShapes/btTriangleMesh.h>

#include <Recast.h>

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

        // how far above the lowest walkable polygon the highest one sits, in
        // world units: a surface that stayed flat on the floor reads ~0, one
        // that climbed onto an object reads roughly that object's height
        float walkableRelief(const PreparedNavMeshData& data) const
        {
            if (data.mPolyMesh.nverts == 0)
                return 0;
            float min = std::numeric_limits<float>::max();
            float max = -std::numeric_limits<float>::max();
            for (int i = 0; i < data.mPolyMesh.nverts; ++i)
            {
                const float height = data.mPolyMesh.bmin[1] + data.mPolyMesh.verts[i * 3 + 1] * data.mPolyMesh.ch;
                min = std::min(min, height);
                max = std::max(max, height);
            }
            return (max - min) / mSettings.mRecast.mRecastScaleFactor;
        }

        // total walkable ground covered by the tile, in world units squared.
        // An object that was carved out as an obstacle leaves a hole and shrinks
        // this; an object the actor simply steps onto does not, because it stays
        // inside the same walkable region.
        float walkableArea(const PreparedNavMeshData& data) const
        {
            const rcPolyMesh& mesh = data.mPolyMesh;
            float total = 0;
            for (int i = 0; i < mesh.npolys; ++i)
            {
                const unsigned short* poly = &mesh.polys[i * mesh.nvp * 2];
                int count = 0;
                while (count < mesh.nvp && poly[count] != RC_MESH_NULL_IDX)
                    ++count;
                float doubleArea = 0;
                for (int j = 0; j < count; ++j)
                {
                    const unsigned short* a = &mesh.verts[poly[j] * 3];
                    const unsigned short* b = &mesh.verts[poly[(j + 1) % count] * 3];
                    doubleArea += static_cast<float>(a[0]) * b[2] - static_cast<float>(b[0]) * a[2];
                }
                total += std::abs(doubleArea) / 2;
            }
            const float scale = mesh.cs / mSettings.mRecast.mRecastScaleFactor;
            return total * scale * scale;
        }

        // the same floor with nothing standing on it, as the baseline every
        // obstacle case is measured against
        float bareFloorArea(bool exclusive) const
        {
            RecastMeshBuilder builder(mBounds);
            addFloor(builder, exclusive);
            const auto data = prepare(std::move(builder).create(mVersion));
            return data == nullptr ? 0 : walkableArea(*data);
        }

        // a floor big enough that the ring around a centred object survives
        // erosion by the agent radius
        void addFloor(RecastMeshBuilder& builder, bool exclusive) const
        {
            std::vector<float> vertices;
            std::vector<int> indices;
            makeSlab(vertices, indices, 0, 600);
            builder.addNavMeshSurface(vertices, indices, exclusive);
        }

        // an axis-aligned block standing on that floor, offered as collision
        // the way any furniture reference is
        static void addBlock(RecastMeshBuilder& builder, btBoxShape& shape, float height)
        {
            btTransform transform = btTransform::getIdentity();
            transform.setOrigin(btVector3(300, 300, height / 2));
            builder.addObject(static_cast<const btCollisionShape&>(shape), transform, AreaType_ground,
                osg::ref_ptr<const Resource::BulletShape>(nullptr),
                ObjectTransform{ ESM::Position{ { 0, 0, 0 }, { 0, 0, 0 } }, 0.0f });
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

    // Phase 6: in a cell whose navmesh the game authored, collision geometry is
    // only allowed to block. This is the furniture-climbing bug: a bed is 50
    // units tall, the authored mesh has no triangle on top of it, and the only
    // reason a polygon appears there is that collision was treated as floor.
    TEST_F(DetourNavigatorMakeNavMeshTest, tall_furniture_should_not_be_walkable_under_an_exclusive_surface)
    {
        btBoxShape shape(btVector3(100, 100, 25)); // 50 units tall, above maxClimb

        RecastMeshBuilder builder(mBounds);
        addFloor(builder, true);
        addBlock(builder, shape, 50);
        const auto data = prepare(std::move(builder).create(mVersion));

        ASSERT_NE(data, nullptr);
        EXPECT_GT(data->mPolyMesh.npolys, 0) << "the floor around the object must stay walkable";
        EXPECT_LT(walkableRelief(*data), 34) << "no polygon may sit on top of the object";
        EXPECT_LT(walkableArea(*data), 0.95f * bareFloorArea(true)) << "its footprint must be carved out";
    }

    TEST_F(DetourNavigatorMakeNavMeshTest, tall_furniture_stays_walkable_where_the_surface_is_not_exclusive)
    {
        // the differential: identical geometry, exterior rules. A tile out
        // there can straddle a cell with no authored navmesh, so collision
        // still contributes floor and the object top is still climbed.
        btBoxShape shape(btVector3(100, 100, 25));

        RecastMeshBuilder builder(mBounds);
        addFloor(builder, false);
        addBlock(builder, shape, 50);
        const auto data = prepare(std::move(builder).create(mVersion));

        ASSERT_NE(data, nullptr);
        EXPECT_GT(walkableRelief(*data), 34) << "without exclusivity the object top is still walkable";
    }

    TEST_F(DetourNavigatorMakeNavMeshTest, low_clutter_should_stay_walkable_under_an_exclusive_surface)
    {
        // shorter than maxClimb, so physics genuinely steps over it. Nulling it
        // would punch a hole in the floor that the actor can really cross.
        btBoxShape shape(btVector3(100, 100, 10)); // 20 units tall

        RecastMeshBuilder builder(mBounds);
        addFloor(builder, true);
        addBlock(builder, shape, 20);
        const auto data = prepare(std::move(builder).create(mVersion));

        ASSERT_NE(data, nullptr);
        EXPECT_GT(data->mPolyMesh.npolys, 0);
        // it merges into the floor region rather than punching a hole in it, so
        // the walkable footprint is unchanged and the actor walks straight over
        EXPECT_GE(walkableArea(*data), 0.99f * bareFloorArea(true))
            << "a step-over obstacle must not remove walkable ground";
        EXPECT_LT(walkableRelief(*data), 34) << "and must not become an island either";
    }

    TEST_F(DetourNavigatorMakeNavMeshTest, collision_only_tiles_are_never_exclusive)
    {
        // Morrowind, and every FNV cell that ships no NAVM, must be untouched:
        // exclusivity can only ever be turned on by an authored surface
        btTriangleMesh mesh;
        std::unique_ptr<btBvhTriangleMeshShape> shape(makeSlabShape(mesh, 0, 300));

        RecastMeshBuilder builder(mBounds);
        builder.addObject(static_cast<const btCollisionShape&>(*shape), btTransform::getIdentity(), AreaType_ground,
            osg::ref_ptr<const Resource::BulletShape>(nullptr),
            ObjectTransform{ ESM::Position{ { 0, 0, 0 }, { 0, 0, 0 } }, 0.0f });
        const auto recastMesh = std::move(builder).create(mVersion);

        EXPECT_FALSE(recastMesh->isSurfaceExclusive());
        const auto data = prepare(recastMesh);
        ASSERT_NE(data, nullptr);
        EXPECT_GT(data->mPolyMesh.npolys, 0);
    }

    TEST_F(DetourNavigatorMakeNavMeshTest, exclusivity_is_carried_by_the_surface_that_asked_for_it)
    {
        std::vector<float> vertices;
        std::vector<int> indices;
        makeSlab(vertices, indices, 0, 300);

        RecastMeshBuilder exterior(mBounds);
        exterior.addNavMeshSurface(vertices, indices, false);
        EXPECT_FALSE(std::move(exterior).create(mVersion)->isSurfaceExclusive());

        RecastMeshBuilder interior(mBounds);
        interior.addNavMeshSurface(vertices, indices, true);
        EXPECT_TRUE(std::move(interior).create(mVersion)->isSurfaceExclusive());
    }
}
