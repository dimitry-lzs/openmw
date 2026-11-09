#ifndef GAME_MWMECHANICS_FURNITURESEATS_H
#define GAME_MWMECHANICS_FURNITURESEATS_H

#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include <osg/Vec3f>

#include <components/esm/formid.hpp>
#include <components/sceneutil/furnituremarkers.hpp>

#include "../mwworld/ptr.hpp"

namespace MWMechanics
{
    /// One sittable spot on a furniture reference, resolved to world space.
    struct SeatTarget
    {
        MWWorld::Ptr mFurniture;
        int mSlot = 0;
        SceneUtil::FurnitureMarkerKind mKind = SceneUtil::FurnitureMarkerKind::ChairFront;
        osg::Vec3f mEntryPosition; // world-space entry spot in front of the seat
        // Walkable ground nearest the entry spot: what the actor paths to.
        // The marker itself is regularly a hole in the navmesh (furniture
        // bounds plus the agent radius eat the strip of floor it stands on),
        // and the last stretch from here to it is walked, not pathed.
        osg::Vec3f mApproachPosition;
        osg::Vec3f mSeatPosition; // world-space seat spot the actor is slid onto
        // The actor faces the approach heading for the whole enter animation
        // and the seated heading from the moment the seated loop takes over;
        // the enter animation itself carries the body between the two (see
        // AiUseFurniture). They differ by seatedHeadingOffset(mKind).
        float mApproachHeading = 0.f; // world-space heading from the entry spot toward the seat
        float mHeading = 0.f; // world-space seated heading (z rotation)
    };

    /// The ground another actor's body covers: where it stands, and the
    /// radius of its collision shape in the horizontal plane.
    struct ActorFootprint
    {
        osg::Vec3f mPosition; // the actor's feet
        float mRadius = 0.f;
        MWWorld::Ptr mActor; // for the log; may be empty in tests
    };

    /// Bodies further apart than this vertically are on different floors and
    /// never count as in each other's way.
    constexpr float sFootprintHeight = 128.f;

    /// The first footprint a body of \a radius standing at \a spot would
    /// overlap, if any (horizontal distance below the sum of the radii).
    std::optional<std::size_t> findOverlappingFootprint(
        const osg::Vec3f& spot, float radius, const std::vector<ActorFootprint>& others);

    /// The nearest footprint (along the way) a body of \a radius would run
    /// into walking in a straight line from \a from to \a to, if any. A
    /// footprint the body already overlaps at \a from counts only when the
    /// walk takes it closer to that actor, so an actor can always step away
    /// from someone it is touching.
    std::optional<std::size_t> findFootprintOnPath(
        const osg::Vec3f& from, const osg::Vec3f& to, float radius, const std::vector<ActorFootprint>& others);

    /// Every other living, enabled actor (the player included) within
    /// \a range of \a around, as footprints. \a self is left out.
    std::vector<ActorFootprint> otherActorFootprints(const MWWorld::Ptr& self, const osg::Vec3f& around, float range);

    /// Radius of an actor's collision shape in the horizontal plane.
    float footprintRadius(const MWWorld::ConstPtr& actor);

    /// \brief Session-scoped bookkeeping of FNV furniture seats: which
    /// markers are claimed by which actor, plus a per-base-record cache of
    /// the NIF furniture markers. Claims are not persisted into saves (known
    /// delta); they are cleared with the rest of the mechanics state.
    class FurnitureSeats
    {
    public:
        static FurnitureSeats& instance();

        /// Up to limit unclaimed sittable markers whose entry spot lies
        /// within radius of the actor, in the actor's cell, nearest first
        /// (markers sharing a corner of the room are shuffled among
        /// themselves, so an actor does not always pick the same chair).
        /// A seat whose entry marker another actor (or the player) is
        /// standing on is left out: walking up would end inside them.
        /// The caller takes the first one it can actually path to: FNV
        /// interiors are cut into per-room navmesh islands, so the nearest
        /// seat is not necessarily a reachable one.
        std::vector<SeatTarget> findFreeSeats(const MWWorld::Ptr& actor, float radius, std::size_t limit);

        /// The unclaimed seat the actor is standing in, if any: the content
        /// places some actors on their chairs (Doc Mitchell sits by the bed
        /// for the intro), and such an actor should start seated rather
        /// than be lifted onto the chair by collision and climb down to it.
        std::optional<SeatTarget> findSeatUnderActor(const MWWorld::Ptr& actor);

        void claim(const SeatTarget& seat, const MWWorld::Ptr& occupant);
        void release(const SeatTarget& seat);

        /// Record that an actor got as far as sitting down. The sandbox AI
        /// reads this back once the furniture package has ended, to tell a
        /// sit that happened (rest a while before looking for another seat)
        /// from an approach that never arrived (retry promptly elsewhere).
        void noteSatDown(const MWWorld::Ptr& actor);
        bool consumeSatDown(const MWWorld::Ptr& actor);

        /// Drop all claims (new game / load); the marker cache stays valid.
        void clearClaims();

    private:
        std::map<std::pair<ESM::RefNum, int>, ESM::RefNum> mClaims;
        std::set<ESM::RefNum> mSatDown;
        std::map<ESM::FormId, std::vector<SceneUtil::FurnitureMarker>> mMarkers;

        const std::vector<SceneUtil::FurnitureMarker>& markersFor(const MWWorld::Ptr& furniture);
        bool isClaimed(const MWWorld::ConstPtr& furniture, int slot) const;
        /// Every unclaimed seat whose entry spot lies within radius of the
        /// actor, unordered.
        std::vector<SeatTarget> collectFreeSeats(const MWWorld::Ptr& actor, float radius);
    };
}

#endif
