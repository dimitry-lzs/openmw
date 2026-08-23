#include <components/esm4/common.hpp>
#include <components/esm4/loadnavm.hpp>
#include <components/esm4/reader.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace ESM4
{
    namespace
    {
        // FO3/FNV split the navmesh across sibling subrecords rather than using
        // Skyrim's single packed NVNM. Layout below was decoded from
        // FalloutNV.esm and validated against all 4771 NAVM records.
        struct NavmBuilder
        {
            std::string mData;

            void append(const void* data, std::size_t size) { mData.append(static_cast<const char*>(data), size); }

            template <class T>
            void write(T value)
            {
                append(&value, sizeof(T));
            }

            void recordHeader(const char* type, std::uint32_t dataSize, std::uint32_t formId = 0)
            {
                append(type, 4);
                write(dataSize);
                write(std::uint32_t(0)); // flags
                write(formId);
                write(std::uint32_t(0)); // revision
                write(std::uint16_t(15)); // version
                write(std::uint16_t(0)); // unknown
            }

            void subRecord(const char* type, const std::string& data)
            {
                append(type, 4);
                write(static_cast<std::uint16_t>(data.size()));
                append(data.data(), data.size());
            }
        };

        struct Vert
        {
            float x, y, z;
        };

        struct Tri
        {
            std::uint16_t v0, v1, v2, e0, e1, e2, coverMarker, coverFlags;
        };

        template <class T>
        std::string pack(const std::vector<T>& values)
        {
            std::string out;
            for (const T& value : values)
                out.append(reinterpret_cast<const char*>(&value), sizeof(T));
            return out;
        }

        struct NavmParts
        {
            std::uint32_t mCellId = 0x103df9;
            std::vector<Vert> mVerts;
            std::vector<Tri> mTris;
            std::vector<std::uint16_t> mCover;
            // NVDP: uint32 door REFR FormId, uint16 triangle index, uint16 unknown
            std::string mDoors;
            // NVEX: uint32 unknown, FormId32 neighbouring NAVM, uint16 triangle index
            std::string mExt;
            std::uint32_t mDivisor = 1;
            // deliberately wrong counts in DATA when set
            bool mLieInData = false;
            // truncate the trailing bytes of these arrays
            std::size_t mTruncateVerts = 0;
            std::size_t mTruncateTris = 0;
            bool mOmitOptional = false;
        };

        std::string makeNavmEsm(const NavmParts& parts)
        {
            NavmBuilder navm;

            struct
            {
                float mVersion = 1.34f; // FNV
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            navm.recordHeader("TES4", 6 + sizeof(hedr));
            navm.subRecord("HEDR", std::string(reinterpret_cast<const char*>(&hedr), sizeof(hedr)));

            const std::uint32_t nver = 11;
            std::string nverData(reinterpret_cast<const char*>(&nver), 4);

            std::string vvx = pack(parts.mVerts);
            if (parts.mTruncateVerts)
                vvx.resize(vvx.size() - parts.mTruncateVerts);
            std::string vtr = pack(parts.mTris);
            if (parts.mTruncateTris)
                vtr.resize(vtr.size() - parts.mTruncateTris);
            std::string vca = pack(parts.mCover);

            std::string data;
            {
                const std::uint32_t fudge = parts.mLieInData ? 999 : 0;
                std::uint32_t fields[6] = {
                    parts.mCellId,
                    static_cast<std::uint32_t>(parts.mVerts.size()) + fudge,
                    static_cast<std::uint32_t>(parts.mTris.size()) + fudge,
                    static_cast<std::uint32_t>(parts.mExt.size() / 10),
                    static_cast<std::uint32_t>(parts.mCover.size()),
                    static_cast<std::uint32_t>(parts.mDoors.size() / 8),
                };
                data.assign(reinterpret_cast<const char*>(fields), sizeof(fields));
            }

            std::string gd;
            {
                gd.append(reinterpret_cast<const char*>(&parts.mDivisor), 4);
                const float bounds[8] = { 1.f, 2.f, -670.25f, 367.25f, 544.f, 39.5f, 1074.5f, 551.f };
                gd.append(reinterpret_cast<const char*>(bounds), sizeof(bounds));
                for (std::uint32_t i = 0; i < parts.mDivisor * parts.mDivisor; ++i)
                {
                    const std::uint32_t count = 0;
                    gd.append(reinterpret_cast<const char*>(&count), 4);
                }
            }

            std::uint32_t size = (6 + static_cast<std::uint32_t>(nverData.size()))
                + (6 + static_cast<std::uint32_t>(data.size())) + (6 + static_cast<std::uint32_t>(vvx.size()))
                + (6 + static_cast<std::uint32_t>(vtr.size())) + (6 + static_cast<std::uint32_t>(gd.size()));
            if (!parts.mOmitOptional)
            {
                if (!vca.empty())
                    size += 6 + static_cast<std::uint32_t>(vca.size());
                if (!parts.mDoors.empty())
                    size += 6 + static_cast<std::uint32_t>(parts.mDoors.size());
                if (!parts.mExt.empty())
                    size += 6 + static_cast<std::uint32_t>(parts.mExt.size());
            }

            navm.recordHeader("NAVM", size, 0x175f7e);
            navm.subRecord("NVER", nverData);
            navm.subRecord("DATA", data);
            navm.subRecord("NVVX", vvx);
            navm.subRecord("NVTR", vtr);
            if (!parts.mOmitOptional)
            {
                if (!vca.empty())
                    navm.subRecord("NVCA", vca);
                if (!parts.mDoors.empty())
                    navm.subRecord("NVDP", parts.mDoors);
            }
            navm.subRecord("NVGD", gd);
            if (!parts.mOmitOptional && !parts.mExt.empty())
                navm.subRecord("NVEX", parts.mExt);

            return navm.mData;
        }

        NavMesh loadNavm(const std::string& bytes)
        {
            Reader reader(std::make_unique<std::istringstream>(bytes), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            EXPECT_EQ(reader.hdr().record.typeId, REC_NAVM);
            reader.getRecordData();
            NavMesh navMesh;
            navMesh.load(reader);
            return navMesh;
        }

        // A real cell: WestsidePawnShopInterior's first two triangles are
        // (16,13,12) and (12,14,16), which share edge 12-16 and name each other.
        NavmParts makePawnShopLike()
        {
            NavmParts parts;
            parts.mVerts.resize(17);
            for (std::size_t i = 0; i < parts.mVerts.size(); ++i)
                parts.mVerts[i] = Vert{ static_cast<float>(i), static_cast<float>(i) * 2.f, 544.f };
            parts.mTris = {
                Tri{ 16, 13, 12, 0xffff, 0xffff, 1, 2048, 0 },
                Tri{ 12, 14, 16, 0xffff, 14, 0, 2048, 0 },
            };
            return parts;
        }

        TEST(Esm4LoadNavmTest, shouldReadFo3SplitSubrecords)
        {
            NavmParts parts = makePawnShopLike();
            parts.mCover = { 1, 0 };
            {
                const std::uint32_t door = 0x0000000b;
                const std::uint16_t tri = 1;
                const std::uint16_t unknown = 7;
                parts.mDoors.append(reinterpret_cast<const char*>(&door), 4);
                parts.mDoors.append(reinterpret_cast<const char*>(&tri), 2);
                parts.mDoors.append(reinterpret_cast<const char*>(&unknown), 2);
            }
            {
                const std::uint32_t unknown = 0;
                const std::uint32_t neighbour = 0x000302cf;
                const std::uint16_t tri = 0;
                parts.mExt.append(reinterpret_cast<const char*>(&unknown), 4);
                parts.mExt.append(reinterpret_cast<const char*>(&neighbour), 4);
                parts.mExt.append(reinterpret_cast<const char*>(&tri), 2);
            }

            const NavMesh navMesh = loadNavm(makeNavmEsm(parts));

            ASSERT_EQ(navMesh.mData.size(), 1u);
            const NavMesh::NVNMstruct& mesh = navMesh.mData[0];
            EXPECT_EQ(mesh.unknownNVER, 11u);
            EXPECT_EQ(mesh.verticies.size(), 17u);
            EXPECT_EQ(mesh.triangles.size(), 2u);
            EXPECT_EQ(mesh.verticies[3].y, 6.f);
            EXPECT_EQ(mesh.triangles[0].vertexIndex0, 16);
            EXPECT_EQ(mesh.triangles[1].vertexIndex1, 14);
            EXPECT_EQ(mesh.coverTriangles.size(), 2u);
            ASSERT_EQ(mesh.doorTriangles.size(), 1u);
            EXPECT_EQ(mesh.doorTriangles[0].triangleIndex, 1);
            EXPECT_EQ(mesh.doorTriangles[0].doorRef, 0x0000000bu);
            ASSERT_EQ(mesh.extConns.size(), 1u);
            EXPECT_EQ(mesh.extConns[0].navMesh, 0x000302cfu);
            EXPECT_EQ(mesh.extConns[0].triangleIndex, 0);
            EXPECT_EQ(mesh.minX, -670.25f);
            EXPECT_EQ(mesh.maxZ, 551.f);
            EXPECT_EQ(std::get<ESM::FormId>(mesh.cellGrid).mIndex, 0x103df9u);
        }

        TEST(Esm4LoadNavmTest, shouldPreserveBorderLinks)
        {
            const NavMesh navMesh = loadNavm(makeNavmEsm(makePawnShopLike()));

            ASSERT_EQ(navMesh.mData.size(), 1u);
            const NavMesh::NVNMstruct& mesh = navMesh.mData[0];
            // 0xffff means "no neighbour"; it must survive as-is so the
            // adjacency graph can tell a border edge from triangle 65535
            EXPECT_EQ(mesh.triangles[0].edge0, 0xffff);
            EXPECT_EQ(mesh.triangles[0].edge2, 1);
            EXPECT_EQ(mesh.triangles[1].edge2, 0);
        }

        TEST(Esm4LoadNavmTest, shouldDeriveCountsFromSubrecordSizeNotData)
        {
            // DATA's counts are a cross-check, not the authority: trusting them
            // over the subrecord size would over-read the stream
            NavmParts parts = makePawnShopLike();
            parts.mLieInData = true;

            const NavMesh navMesh = loadNavm(makeNavmEsm(parts));

            ASSERT_EQ(navMesh.mData.size(), 1u);
            EXPECT_EQ(navMesh.mData[0].verticies.size(), 17u);
            EXPECT_EQ(navMesh.mData[0].triangles.size(), 2u);
        }

        TEST(Esm4LoadNavmTest, shouldIgnoreTrailingPartialVertex)
        {
            NavmParts parts = makePawnShopLike();
            parts.mTruncateVerts = 5; // less than one 12-byte vertex

            const NavMesh navMesh = loadNavm(makeNavmEsm(parts));

            ASSERT_EQ(navMesh.mData.size(), 1u);
            EXPECT_EQ(navMesh.mData[0].verticies.size(), 16u);
            EXPECT_EQ(navMesh.mData[0].triangles.size(), 2u);
        }

        TEST(Esm4LoadNavmTest, shouldIgnoreTrailingPartialTriangle)
        {
            NavmParts parts = makePawnShopLike();
            parts.mTruncateTris = 7; // less than one 16-byte triangle

            const NavMesh navMesh = loadNavm(makeNavmEsm(parts));

            ASSERT_EQ(navMesh.mData.size(), 1u);
            EXPECT_EQ(navMesh.mData[0].verticies.size(), 17u);
            EXPECT_EQ(navMesh.mData[0].triangles.size(), 1u);
        }

        TEST(Esm4LoadNavmTest, shouldHandleDegenerateMesh)
        {
            NavmParts parts;
            parts.mVerts.clear();
            parts.mTris.clear();

            const NavMesh navMesh = loadNavm(makeNavmEsm(parts));

            ASSERT_EQ(navMesh.mData.size(), 1u);
            EXPECT_TRUE(navMesh.mData[0].verticies.empty());
            EXPECT_TRUE(navMesh.mData[0].triangles.empty());
        }

        TEST(Esm4LoadNavmTest, shouldHandleMissingOptionalSubrecords)
        {
            NavmParts parts = makePawnShopLike();
            parts.mOmitOptional = true;

            const NavMesh navMesh = loadNavm(makeNavmEsm(parts));

            ASSERT_EQ(navMesh.mData.size(), 1u);
            const NavMesh::NVNMstruct& mesh = navMesh.mData[0];
            EXPECT_EQ(mesh.triangles.size(), 2u);
            EXPECT_TRUE(mesh.extConns.empty());
            EXPECT_TRUE(mesh.doorTriangles.empty());
            EXPECT_TRUE(mesh.coverTriangles.empty());
        }

        TEST(Esm4LoadNavmTest, shouldKeepOutOfRangeDoorTriangleIndex)
        {
            // one real FNV record carries a door triangle index past the end of
            // its own triangle array; parsing must not reject the record
            NavmParts parts = makePawnShopLike();
            const std::uint32_t door = 0x0000000b;
            const std::uint16_t tri = 6331;
            const std::uint16_t unknown = 0;
            parts.mDoors.append(reinterpret_cast<const char*>(&door), 4);
            parts.mDoors.append(reinterpret_cast<const char*>(&tri), 2);
            parts.mDoors.append(reinterpret_cast<const char*>(&unknown), 2);

            const NavMesh navMesh = loadNavm(makeNavmEsm(parts));

            ASSERT_EQ(navMesh.mData.size(), 1u);
            ASSERT_EQ(navMesh.mData[0].doorTriangles.size(), 1u);
            EXPECT_EQ(navMesh.mData[0].doorTriangles[0].triangleIndex, 6331);
        }

        TEST(Esm4LoadNavmTest, shouldReadNvgdBoundsAndDivisor)
        {
            NavmParts parts = makePawnShopLike();
            parts.mDivisor = 2;

            const NavMesh navMesh = loadNavm(makeNavmEsm(parts));

            ASSERT_EQ(navMesh.mData.size(), 1u);
            const NavMesh::NVNMstruct& mesh = navMesh.mData[0];
            EXPECT_EQ(mesh.divisor, 2u);
            EXPECT_EQ(mesh.minY, 367.25f);
            EXPECT_EQ(mesh.maxX, 39.5f);
            EXPECT_EQ(mesh.triSegments.size(), 4u);
        }
    }
}
