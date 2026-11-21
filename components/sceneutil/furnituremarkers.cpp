#include "furnituremarkers.hpp"

#include <optional>

#include <osg/Math>

#include <components/debug/debuglog.hpp>
#include <components/nif/extra.hpp>
#include <components/nif/niffile.hpp>

namespace SceneUtil
{
    namespace
    {
        std::optional<FurnitureMarkerKind> classify(std::uint8_t positionRef)
        {
            switch (positionRef)
            {
                case 11:
                    return FurnitureMarkerKind::ChairLeft;
                case 12:
                    return FurnitureMarkerKind::ChairRight;
                case 13:
                    return FurnitureMarkerKind::ChairBack;
                case 14:
                    return FurnitureMarkerKind::ChairFront;
                case 15:
                    return FurnitureMarkerKind::Stool;
                default:
                    return std::nullopt;
            }
        }
    }

    float seatedHeadingOffset(FurnitureMarkerKind kind)
    {
        switch (kind)
        {
            case FurnitureMarkerKind::ChairFront:
                return osg::PIf;
            case FurnitureMarkerKind::ChairLeft:
                return -osg::PI_2f;
            case FurnitureMarkerKind::ChairRight:
                return osg::PI_2f;
            case FurnitureMarkerKind::ChairBack:
            case FurnitureMarkerKind::Stool:
                return 0.f;
        }
        return 0.f;
    }

    osg::Vec3f seatOffset(FurnitureMarkerKind kind)
    {
        switch (kind)
        {
            case FurnitureMarkerKind::ChairFront:
                return osg::Vec3f(-0.03f, 55.43f, 0.f);
            case FurnitureMarkerKind::ChairLeft:
                return osg::Vec3f(0.06f, 50.72f, 0.f);
            case FurnitureMarkerKind::ChairRight:
                return osg::Vec3f(0.07f, 50.72f, 0.f);
            case FurnitureMarkerKind::ChairBack:
                return osg::Vec3f(-0.08f, 54.73f, 0.f);
            case FurnitureMarkerKind::Stool:
                return osg::Vec3f(-18.95f, 47.20f, 0.f);
        }
        return osg::Vec3f();
    }

    float standingHeadingOffset(FurnitureMarkerKind kind)
    {
        // The files give the body's facing counter-clockwise; headings here run
        // clockwise. Chair exits end at +172.58 degrees, the stool's at +171.62.
        return osg::DegreesToRadians(kind == FurnitureMarkerKind::Stool ? -171.62f : -172.58f);
    }

    std::vector<FurnitureMarker> getFurnitureMarkers(const Nif::NIFFile& file, std::uint32_t activeMask)
    {
        // Bits 30/31 of MNAM are family flags (0x40000000 observed on sit
        // furniture, 0x80000000 on beds), not marker slots.
        const std::uint32_t slotMask = activeMask & 0x3fffffffu;
        std::vector<FurnitureMarker> result;
        int slot = 0;
        for (const auto& record : file.mRecords)
        {
            if (record == nullptr || record->mRecordType != Nif::RC_BSFurnitureMarker)
                continue;
            const auto& marker = static_cast<const Nif::BSFurnitureMarker&>(*record);
            for (const Nif::BSFurnitureMarker::LegacyFurniturePosition& position : marker.mLegacyMarkers)
            {
                const int thisSlot = slot++;
                if (thisSlot >= 30)
                    break;
                if ((slotMask & (1u << thisSlot)) == 0)
                    continue;
                const std::optional<FurnitureMarkerKind> kind = classify(position.mPositionRef);
                if (!kind.has_value())
                {
                    Log(Debug::Verbose) << "Skipping unsupported furniture marker ref "
                                        << static_cast<int>(position.mPositionRef) << " in " << file.mPath;
                    continue;
                }
                result.push_back({ position.mOffset, position.mOrientation / 1000.f, *kind, thisSlot });
            }
        }
        return result;
    }
}
