/*
  Copyright (C) 2015-2016, 2018, 2020-2021 cc9cii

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
#include "loadnavm.hpp"

#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <variant>
#include <vector>

#include <components/debug/debuglog.hpp>

#include "reader.hpp"
//#include "writer.hpp"

void ESM4::NavMesh::NVNMstruct::load(ESM4::Reader& reader)
{
    // std::cout << "start: divisor " << std::dec << divisor << ", segments " << triSegments.size() << //std::endl;
    //"this 0x" << this << std::endl; // FIXME

    std::uint32_t count;

    reader.get(unknownNVER);
    reader.get(unknownLCTN);
    reader.getFormId(worldSpaceId);
    // FLG_Tamriel    = 0x0000003c, // grid info follows, possibly Tamriel?
    // FLG_Morrowind  = 0x01380000, // grid info follows, probably Skywind
    // FIXME: this check doesn't work because `getFormId` adjusts content file index
    if (worldSpaceId == ESM::FormId{ 0x3c, 0 } || worldSpaceId == ESM::FormId{ 380000, 1 })
    {
        //   ^
        // Y |                   X Y Index
        //     |                 0,0 0
        //   1 |23               0,1 1
        //   0 |01               1,0 2
        //     +---              1,1 3
        //      01 ->
        //         X
        //
        // e.g. Dagonfel X:13,14,15,16 Y:43,44,45,46 (Morrowind X:7 Y:22)
        //
        // Skywind:   -4,-3 -2,-1 0,1 2,3 4,5 6,7
        // Morrowind: -2    -1    0   1   2   3
        //
        // Formula seems to be floor(Skywind coord / 2) <cmath>
        //
        Grid grid;
        reader.get(grid.y); // NOTE: reverse order
        reader.get(grid.x);
        cellGrid = grid;
// FIXME: debugging only
#if 0
        std::string padding;
        padding.insert(0, reader.stackSize()*2, ' ');
        if (worldSpaceId == ESM4::FLG_Morrowind)
            std::cout << padding << "NVNM MW: X " << std::dec << cellGrid.grid.x << ", Y " << cellGrid.grid.y << std::endl;
        else
            std::cout << padding << "NVNM SR: X " << std::dec << cellGrid.grid.x << ", Y " << cellGrid.grid.y << std::endl;
#endif
    }
    else
    {
        ESM::FormId cellId;
        reader.getFormId(cellId);
        cellGrid = cellId;

#if 0
        std::string padding; // FIXME
        padding.insert(0, reader.stackSize()*2, ' ');
        if (worldSpaceId == 0) // interior
            std::cout << padding << "NVNM Interior: cellId " << std::hex << cellGrid.cellId << std::endl;
        else
            std::cout << padding << "NVNM FormID: cellId " << std::hex << cellGrid.cellId << std::endl;
#endif
    }

    reader.get(count); // numVerticies
    if (count)
    {
        verticies.resize(count);
        for (std::vector<Vertex>::iterator it = verticies.begin(); it != verticies.end(); ++it)
        {
            reader.get(*it);
// FIXME: debugging only
#if 0
            //if (reader.hdr().record.id == 0x2004ecc) // FIXME
            std::cout << "nvnm vert " << (*it).x << ", " << (*it).y << ", " << (*it).z << std::endl;
#endif
        }
    }

    reader.get(count); // numTriangles;
    if (count)
    {
        triangles.resize(count);
        for (std::vector<Triangle>::iterator it = triangles.begin(); it != triangles.end(); ++it)
        {
            reader.get(*it);
        }
    }

    reader.get(count); // numExtConn;
    if (count)
    {
        extConns.resize(count);
        for (std::vector<ExtConnection>::iterator it = extConns.begin(); it != extConns.end(); ++it)
        {
            reader.get(*it);
// FIXME: debugging only
#if 0
            std::cout << "nvnm ext 0x" << std::hex << (*it).navMesh << std::endl;
#endif
        }
    }

    reader.get(count); // numDoorTriangles;
    if (count)
    {
        doorTriangles.resize(count);
        for (std::vector<DoorTriangle>::iterator it = doorTriangles.begin(); it != doorTriangles.end(); ++it)
        {
            reader.get(*it);
        }
    }

    reader.get(count); // numCoverTriangles;
    if (count)
    {
        coverTriangles.resize(count);
        for (std::vector<std::uint16_t>::iterator it = coverTriangles.begin(); it != coverTriangles.end(); ++it)
        {
            reader.get(*it);
        }
    }

    // abs((maxX - minX) / divisor) = Max X Distance
    reader.get(divisor); // FIXME: latest over-writes old

    reader.get(maxXDist); // FIXME: update with formula
    reader.get(maxYDist);
    reader.get(minX); // FIXME: use std::min
    reader.get(minY);
    reader.get(minZ);
    reader.get(maxX);
    reader.get(maxY);
    reader.get(maxZ);

    // FIXME: should check remaining size here
    // there are divisor^2 segments, each segment is a vector of triangle indices
    for (unsigned int i = 0; i < divisor * divisor; ++i)
    {
        reader.get(count); // NOTE: count may be zero

        std::vector<std::uint16_t> indices;
        indices.resize(count);
        for (std::vector<std::uint16_t>::iterator it = indices.begin(); it != indices.end(); ++it)
        {
            reader.get(*it);
        }
        triSegments.push_back(std::move(indices));
    }
    if (triSegments.size() != divisor * divisor)
        throw std::runtime_error("Triangle segments size is not the square of divisor");
#if 0
    if (triSegments.size() != divisor*divisor)
        std::cout << "divisor " << std::dec << divisor << ", segments " << triSegments.size() << //std::endl;
        "this 0x" << this << std::endl;
#endif
}

namespace
{
    // FO3/FNV split the navmesh across sibling subrecords instead of using the
    // single packed NVNM blob of later games. Element counts are taken from the
    // subrecord size rather than from DATA: DATA agrees with every one of the
    // 4771 records in FalloutNV.esm, but the subrecord size is what actually
    // bounds the stream, so trusting DATA over it would let a corrupt record
    // read past its own data.
    template <class T>
    void readArray(ESM4::Reader& reader, std::uint32_t dataSize, std::vector<T>& out)
    {
        out.resize(dataSize / sizeof(T));
        if (!out.empty())
            reader.get(out.data(), out.size() * sizeof(T));
        if (const std::uint32_t partial = dataSize % sizeof(T); partial != 0)
            reader.skipSubRecordData(partial);
    }
}

void ESM4::NavMesh::load(ESM4::Reader& reader)
{
    mId = reader.getFormIdFromHeader();
    mParent = reader.currCell();
    mFlags = reader.hdr().record.flags;

    std::uint32_t esmVer = reader.esmVersion();

    // FO3/FNV accumulate into one mesh from sibling subrecords
    NVNMstruct fo3;
    bool isFO3 = false;
    std::uint32_t fo3Counts[5] = {};
    bool hasFo3Counts = false;

    while (reader.getSubRecordHeader())
    {
        const ESM4::SubRecordHeader& subHdr = reader.subRecordHeader();
        switch (subHdr.typeId)
        {
            case ESM::fourCC("NVNM"):
            {
                // See FIXME in ESM4::Navigation::load.
                // FO4 updates the format
                if (reader.hasFormVersion() && (esmVer == ESM::VER_095 || esmVer == ESM::VER_100))
                {
                    reader.skipSubRecordData();
                    break;
                }

                NVNMstruct nvnm;
                nvnm.load(reader);
                mData.push_back(std::move(nvnm)); // FIXME try swap
                break;
            }
            case ESM::fourCC("NVER"): // FO3
            {
                reader.get(fo3.unknownNVER);
                isFO3 = true;
                break;
            }
            case ESM::fourCC("DATA"): // FO3
            {
                // cell FormId, then the vertex, triangle, external connection,
                // cover triangle and door triangle counts
                ESM::FormId cellId;
                reader.getFormId(cellId);
                fo3.cellGrid = cellId;
                for (std::uint32_t& count : fo3Counts)
                    reader.get(count);
                hasFo3Counts = true;
                isFO3 = true;
                break;
            }
            case ESM::fourCC("NVVX"): // FO3
            {
                readArray(reader, subHdr.dataSize, fo3.verticies);
                isFO3 = true;
                break;
            }
            case ESM::fourCC("NVTR"): // FO3
            {
                readArray(reader, subHdr.dataSize, fo3.triangles);
                isFO3 = true;
                break;
            }
            case ESM::fourCC("NVCA"): // FO3
            {
                readArray(reader, subHdr.dataSize, fo3.coverTriangles);
                isFO3 = true;
                break;
            }
            case ESM::fourCC("NVDP"): // FO3
            {
                // 8 bytes per entry here, against 10 in the packed NVNM layout:
                // door REFR FormId first, then the triangle index
                constexpr std::uint32_t entrySize = 8;
                fo3.doorTriangles.resize(subHdr.dataSize / entrySize);
                for (DoorTriangle& door : fo3.doorTriangles)
                {
                    ESM::FormId32 doorRef = 0;
                    std::uint16_t triangleIndex = 0;
                    std::uint16_t unknown = 0;
                    reader.get(doorRef);
                    reader.get(triangleIndex);
                    reader.get(unknown);
                    reader.adjustFormId(doorRef);
                    // the triangle index is left as read: one real FNV record
                    // points past the end of its own triangle array
                    door.triangleIndex = triangleIndex;
                    door.unknown = unknown;
                    door.doorRef = doorRef;
                }
                if (const std::uint32_t partial = subHdr.dataSize % entrySize; partial != 0)
                    reader.skipSubRecordData(partial);
                isFO3 = true;
                break;
            }
            case ESM::fourCC("NVEX"): // FO3
            {
                readArray(reader, subHdr.dataSize, fo3.extConns);
                for (ExtConnection& conn : fo3.extConns)
                    reader.adjustFormId(conn.navMesh);
                isFO3 = true;
                break;
            }
            case ESM::fourCC("NVGD"): // FO3
            {
                // divisor, the two max distances, the bounding box, then
                // divisor^2 segments of triangle indices
                std::uint32_t remaining = subHdr.dataSize;
                const auto take = [&remaining](std::uint32_t size) {
                    if (remaining < size)
                        return false;
                    remaining -= size;
                    return true;
                };

                if (!take(sizeof(fo3.divisor) + 8 * sizeof(float)))
                {
                    reader.skipSubRecordData(remaining);
                    isFO3 = true;
                    break;
                }

                reader.get(fo3.divisor);
                reader.get(fo3.maxXDist);
                reader.get(fo3.maxYDist);
                reader.get(fo3.minX);
                reader.get(fo3.minY);
                reader.get(fo3.minZ);
                reader.get(fo3.maxX);
                reader.get(fo3.maxY);
                reader.get(fo3.maxZ);

                const std::uint64_t segments = std::uint64_t(fo3.divisor) * fo3.divisor;
                for (std::uint64_t i = 0; i < segments; ++i)
                {
                    std::uint32_t count = 0;
                    if (!take(sizeof(count)))
                        break;
                    reader.get(count);

                    std::vector<std::uint16_t> indices;
                    const std::uint32_t size = count * sizeof(std::uint16_t);
                    if (!take(size))
                        break;
                    indices.resize(count);
                    if (count != 0)
                        reader.get(indices.data(), size);
                    fo3.triSegments.push_back(std::move(indices));
                }

                if (remaining != 0)
                    reader.skipSubRecordData(remaining);
                isFO3 = true;
                break;
            }
            case ESM::fourCC("ONAM"):
            case ESM::fourCC("PNAM"):
            case ESM::fourCC("NNAM"):
            case ESM::fourCC("EDID"): // FO3
            case ESM::fourCC("MNAM"): // FO4
                reader.skipSubRecordData();
                break;
            default:
                throw std::runtime_error("ESM4::NAVM::load - Unknown subrecord " + ESM::printName(subHdr.typeId));
        }
    }

    if (!isFO3)
        return;

    if (hasFo3Counts
        && (fo3Counts[0] != fo3.verticies.size() || fo3Counts[1] != fo3.triangles.size()
            || fo3Counts[2] != fo3.extConns.size() || fo3Counts[3] != fo3.coverTriangles.size()
            || fo3Counts[4] != fo3.doorTriangles.size()))
    {
        Log(Debug::Warning) << "ESM4::NAVM::load - " << mId
                            << " DATA counts disagree with the subrecord sizes; using the sizes";
    }

    // the cell the navmesh belongs to is named twice: by the enclosing GRUP and
    // again in DATA. They agree on every record in FalloutNV.esm, and the store
    // indexes on the GRUP one, so say so when a file disagrees rather than
    // silently filing the mesh under the wrong cell.
    if (const ESM::FormId* dataCell = std::get_if<ESM::FormId>(&fo3.cellGrid);
        dataCell != nullptr && *dataCell != ESM::FormId() && ESM::RefId(*dataCell) != mParent)
    {
        Log(Debug::Warning) << "ESM4::NAVM::load - " << mId << " DATA names cell " << *dataCell
                            << " but it is stored under " << mParent;
    }

    mData.push_back(std::move(fo3));
}

// void ESM4::NavMesh::save(ESM4::Writer& writer) const
//{
// }

void ESM4::NavMesh::blank() {}
