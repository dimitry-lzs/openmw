#ifndef OPENMW_COMPONENTS_SCENEUTIL_FURNITUREMARKERS_H
#define OPENMW_COMPONENTS_SCENEUTIL_FURNITUREMARKERS_H

#include <cstdint>
#include <vector>

#include <osg/Vec3f>

namespace Nif
{
    struct NIFFile;
}

namespace SceneUtil
{
    // FO3/FNV furniture marker kinds, from the BSFurnitureMarker position
    // ref index ("furnituremarkerNN"): 11-14 are chair entries by approach
    // direction, 15 is a stool. Bed (1/2) and lean markers are not yet
    // supported and are skipped.
    enum class FurnitureMarkerKind
    {
        ChairLeft,
        ChairRight,
        ChairBack,
        ChairFront,
        Stool,
    };

    struct FurnitureMarker
    {
        osg::Vec3f mOffset; // entry spot in model space (~55 units out from a chair seat)
        float mHeading = 0.f; // approach heading in model space, radians — points from the entry toward the seat
        FurnitureMarkerKind mKind = FurnitureMarkerKind::ChairFront;
        int mSlot = 0; // position index; matches the FURN record MNAM bit index
    };

    // Turn to add to the approach heading to get the facing once seated —
    // the turn the matching enter animation performs: front entries turn
    // around to sit facing out of the chair, side entries turn a quarter,
    // back entries and stools keep the approach facing (blackjack gambler
    // markers aim at their table, and seated gamblers face the table).
    float seatedHeadingOffset(FurnitureMarkerKind kind);

    // Where the seat is, seen from the entry spot: how far the matching enter
    // animation carries the actor, in the marker's own frame (x to the right
    // of the approach heading, y along it). These are the net travel of the
    // accumulation root in the game's files (idleanims/chair_*enter.kf,
    // stoolenter.kf) -- the animation is what puts the actor on the seat, so
    // its travel is the seat. A stool is entered from beside it: its track
    // starts 20 units to the right of the seat and 41 short of it.
    osg::Vec3f seatOffset(FurnitureMarkerKind kind);

    // Turn to add to the approach heading for the facing the exit animation
    // leaves the actor with: stood up at the entry spot, back to the seat,
    // 7.4 degrees short of a full about-turn.
    float standingHeadingOffset(FurnitureMarkerKind kind);

    // Collects the sittable FO3/FNV furniture markers (BSFurnitureMarker
    // "FRN" extra data) from a parsed NIF, keeping only positions whose slot
    // bit is set in activeMask (the FURN record's MNAM; its high family-flag
    // bits are ignored). File orientations are milliradians and are
    // converted to radians here.
    std::vector<FurnitureMarker> getFurnitureMarkers(const Nif::NIFFile& file, std::uint32_t activeMask);
}

#endif
