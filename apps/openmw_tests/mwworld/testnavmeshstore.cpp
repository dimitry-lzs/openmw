#include <gtest/gtest.h>

#include <cstdint>

#include <components/esm/formid.hpp>
#include <components/esm4/loadnavm.hpp>

#include "apps/openmw/mwworld/store.hpp"

namespace
{
    ESM4::NavMesh makeNavMesh(std::uint32_t id, std::uint32_t cell, std::size_t triangles)
    {
        ESM4::NavMesh navMesh;
        navMesh.mId = ESM::FormId::fromUint32(id);
        navMesh.mParent = ESM::RefId(ESM::FormId::fromUint32(cell));
        ESM4::NavMesh::NVNMstruct mesh;
        mesh.triangles.resize(triangles);
        navMesh.mData.push_back(std::move(mesh));
        return navMesh;
    }

    std::size_t countTriangles(std::span<const ESM4::NavMesh* const> navMeshes)
    {
        std::size_t result = 0;
        for (const ESM4::NavMesh* navMesh : navMeshes)
            for (const ESM4::NavMesh::NVNMstruct& mesh : navMesh->mData)
                result += mesh.triangles.size();
        return result;
    }

    TEST(NavMeshStoreTest, shouldIndexByCell)
    {
        MWWorld::Store<ESM4::NavMesh> store;
        // GSDocMitchellHouse ships one record of 123 triangles
        store.insertStatic(makeNavMesh(0x175f7e, 0x103df9, 123));
        store.insertStatic(makeNavMesh(0x169dde, 0x0f0820, 28));
        store.preprocessNavMeshes();

        const auto docHouse = store.getByCell(ESM::RefId(ESM::FormId::fromUint32(0x103df9)));
        ASSERT_EQ(docHouse.size(), 1u);
        EXPECT_EQ(countTriangles(docHouse), 123u);

        const auto pawnShop = store.getByCell(ESM::RefId(ESM::FormId::fromUint32(0x0f0820)));
        ASSERT_EQ(pawnShop.size(), 1u);
        EXPECT_EQ(countTriangles(pawnShop), 28u);
    }

    TEST(NavMeshStoreTest, shouldReturnEmptyForCellWithoutNavMesh)
    {
        MWWorld::Store<ESM4::NavMesh> store;
        store.insertStatic(makeNavMesh(0x175f7e, 0x103df9, 123));
        store.preprocessNavMeshes();

        // Lucky38Penthouse is populated but ships no NAVM; such cells must fall
        // back to generation rather than getting an empty navmesh
        EXPECT_TRUE(store.getByCell(ESM::RefId(ESM::FormId::fromUint32(0x0f6c9a))).empty());
    }

    TEST(NavMeshStoreTest, shouldKeepEveryNavMeshOfACell)
    {
        // HDCombatTest ships two NAVM records for the one cell
        MWWorld::Store<ESM4::NavMesh> store;
        store.insertStatic(makeNavMesh(0x0013830c, 0x0013830b, 200));
        store.insertStatic(makeNavMesh(0x0013830d, 0x0013830b, 163));
        store.preprocessNavMeshes();

        const auto combatTest = store.getByCell(ESM::RefId(ESM::FormId::fromUint32(0x0013830b)));
        ASSERT_EQ(combatTest.size(), 2u);
        EXPECT_EQ(countTriangles(combatTest), 363u);
    }

    TEST(NavMeshStoreTest, shouldRebuildIndexOnPreprocess)
    {
        MWWorld::Store<ESM4::NavMesh> store;
        store.insertStatic(makeNavMesh(0x175f7e, 0x103df9, 123));
        store.preprocessNavMeshes();
        store.insertStatic(makeNavMesh(0x175f7f, 0x103df9, 7));
        store.preprocessNavMeshes();

        // a second pass must not leave the first pass's pointers duplicated
        const auto docHouse = store.getByCell(ESM::RefId(ESM::FormId::fromUint32(0x103df9)));
        ASSERT_EQ(docHouse.size(), 2u);
        EXPECT_EQ(countTriangles(docHouse), 130u);
    }
}
