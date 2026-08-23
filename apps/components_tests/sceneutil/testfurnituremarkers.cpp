#include <components/misc/mathutil.hpp>
#include <components/nif/extra.hpp>
#include <components/nif/niffile.hpp>
#include <components/sceneutil/furnituremarkers.hpp>

#include <gtest/gtest.h>

#include <memory>

namespace SceneUtil
{
    namespace
    {
        constexpr VFS::Path::NormalizedView testNif("test.nif");

        std::unique_ptr<Nif::BSFurnitureMarker> makeMarkerRecord(
            std::initializer_list<Nif::BSFurnitureMarker::LegacyFurniturePosition> positions)
        {
            auto record = std::make_unique<Nif::BSFurnitureMarker>();
            record->mRecordType = Nif::RC_BSFurnitureMarker;
            record->mLegacyMarkers.assign(positions);
            return record;
        }

        Nif::BSFurnitureMarker::LegacyFurniturePosition makePosition(
            const osg::Vec3f& offset, uint16_t orientationMrad, uint8_t positionRef)
        {
            Nif::BSFurnitureMarker::LegacyFurniturePosition position;
            position.mOffset = offset;
            position.mOrientation = orientationMrad;
            position.mPositionRef = positionRef;
            return position;
        }

        // Chair01.nif shape: left/right/front entries, with Chair01F's MNAM
        // (0x40000004) enabling only the front one
        TEST(FurnitureMarkersTest, shouldMaskPositionsWithMnamBits)
        {
            Nif::NIFFile file(testNif);
            file.mRecords.push_back(makeMarkerRecord({
                makePosition({ -51.9f, -0.5f, -26.0f }, 1570, 11),
                makePosition({ 51.3f, -0.5f, -26.0f }, 4712, 12),
                makePosition({ -0.3f, 54.6f, -26.0f }, 3141, 14),
            }));

            const auto markers = getFurnitureMarkers(file, 0x40000004u);

            ASSERT_EQ(markers.size(), 1u);
            EXPECT_EQ(markers[0].mKind, FurnitureMarkerKind::ChairFront);
            EXPECT_EQ(markers[0].mSlot, 2);
            EXPECT_NEAR(markers[0].mHeading, 3.141f, 1e-4f);
            EXPECT_NEAR(markers[0].mOffset.y(), 54.6f, 1e-4f);
        }

        TEST(FurnitureMarkersTest, shouldClassifyAllChairEntriesAndStools)
        {
            Nif::NIFFile file(testNif);
            file.mRecords.push_back(makeMarkerRecord({
                makePosition({}, 0, 11),
                makePosition({}, 0, 12),
                makePosition({}, 0, 13),
                makePosition({}, 0, 14),
                makePosition({}, 0, 15),
            }));

            const auto markers = getFurnitureMarkers(file, 0xffffffffu);

            ASSERT_EQ(markers.size(), 5u);
            EXPECT_EQ(markers[0].mKind, FurnitureMarkerKind::ChairLeft);
            EXPECT_EQ(markers[1].mKind, FurnitureMarkerKind::ChairRight);
            EXPECT_EQ(markers[2].mKind, FurnitureMarkerKind::ChairBack);
            EXPECT_EQ(markers[3].mKind, FurnitureMarkerKind::ChairFront);
            EXPECT_EQ(markers[4].mKind, FurnitureMarkerKind::Stool);
        }

        // NV_bedqueen01.nif shape: bed lay markers (refs 1/2) are not yet
        // supported and must be skipped even when their MNAM bits are set
        TEST(FurnitureMarkersTest, shouldSkipUnsupportedMarkerRefs)
        {
            Nif::NIFFile file(testNif);
            file.mRecords.push_back(makeMarkerRecord({
                makePosition({ 94.7f, 12.9f, -29.6f }, 4712, 1),
                makePosition({ -96.3f, 10.2f, -29.6f }, 1570, 2),
            }));

            EXPECT_TRUE(getFurnitureMarkers(file, 0x80000003u).empty());
        }

        TEST(FurnitureMarkersTest, shouldReturnNothingForZeroMaskOrNoMarkers)
        {
            Nif::NIFFile withMarkers(testNif);
            withMarkers.mRecords.push_back(makeMarkerRecord({ makePosition({}, 0, 14) }));
            EXPECT_TRUE(getFurnitureMarkers(withMarkers, 0x40000000u).empty());

            Nif::NIFFile empty(testNif);
            EXPECT_TRUE(getFurnitureMarkers(empty, 0xffffffffu).empty());
        }

        // The marker orientation is the approach heading (it points from the
        // entry spot toward the seat); the facing once seated differs from it
        // by the fixed turn the matching enter animation performs. Applying
        // the per-kind turn to Chair01.nif's three entries must yield the
        // same seated facing for all of them: the chair front, heading 0.
        TEST(FurnitureMarkersTest, seatedHeadingOffsetShouldAlignAllChairEntries)
        {
            EXPECT_NEAR(Misc::normalizeAngle(1.570f + seatedHeadingOffset(FurnitureMarkerKind::ChairLeft)), 0.f, 1e-3f);
            EXPECT_NEAR(
                Misc::normalizeAngle(4.712f + seatedHeadingOffset(FurnitureMarkerKind::ChairRight)), 0.f, 1e-3f);
            EXPECT_NEAR(
                Misc::normalizeAngle(3.141f + seatedHeadingOffset(FurnitureMarkerKind::ChairFront)), 0.f, 1e-3f);
            EXPECT_NEAR(Misc::normalizeAngle(0.f + seatedHeadingOffset(FurnitureMarkerKind::ChairBack)), 0.f, 1e-3f);
        }

        // Stools keep their approach facing: the blackjack-table gambler
        // markers aim at the table, and seated gamblers face the table.
        TEST(FurnitureMarkersTest, seatedHeadingOffsetShouldKeepStoolApproachFacing)
        {
            EXPECT_EQ(seatedHeadingOffset(FurnitureMarkerKind::Stool), 0.f);
        }

        TEST(FurnitureMarkersTest, shouldNumberSlotsAcrossMultipleMarkerRecords)
        {
            Nif::NIFFile file(testNif);
            file.mRecords.push_back(makeMarkerRecord({ makePosition({}, 0, 14) }));
            file.mRecords.push_back(makeMarkerRecord({ makePosition({}, 0, 15) }));

            const auto markers = getFurnitureMarkers(file, 0x2u); // only slot 1

            ASSERT_EQ(markers.size(), 1u);
            EXPECT_EQ(markers[0].mKind, FurnitureMarkerKind::Stool);
            EXPECT_EQ(markers[0].mSlot, 1);
        }
    }
}
