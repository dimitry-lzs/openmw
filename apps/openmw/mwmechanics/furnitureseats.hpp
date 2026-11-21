#ifndef GAME_MWMECHANICS_FURNITURESEATS_H
#define GAME_MWMECHANICS_FURNITURESEATS_H

#include <cstddef>
#include <functional>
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
        osg::Vec3f mSeatPosition; // world-space seat spot the enter animation carries the actor to
        // The actor faces the approach heading for the whole enter animation
        // and the seated heading from the moment the seated loop takes over;
        // the enter animation itself carries the body between the two (see
        // AiUseFurniture). They differ by seatedHeadingOffset(mKind).
        float mApproachHeading = 0.f; // world-space heading from the entry spot toward the seat
        float mHeading = 0.f; // world-space seated heading (z rotation)
    };

    /// An offset in an actor's own frame (x to its right, y ahead, z up) as a
    /// world-space displacement, for an actor with the given heading.
    osg::Vec3f actorFrameToWorld(const osg::Vec3f& local, float heading);

    /// How far a sphere swept from \a from along \a direction (unit length)
    /// travels before it touches \a contact, a point on what it hit. Never
    /// negative: a sphere already in touch travels nothing.
    float sweptSphereTravel(
        const osg::Vec3f& from, const osg::Vec3f& direction, float radius, const osg::Vec3f& contact);

    /// A spot of walkable ground an actor that has just stood up could step
    /// to, how far off it is, and whether the straight way there is clear
    /// (filled in by chooseWayOff for the spots it asked about).
    struct WayOff
    {
        osg::Vec3f mPosition;
        float mDistance = 0.f;
        bool mClear = false;
    };

    /// The spot to step to: the nearest with a clear way to it, or failing
    /// that the nearest. Empty when there are none. Whether the way to a
    /// spot is clear costs physics casts, so it is asked spot by spot,
    /// nearest first, and no further than the first clear one.
    std::optional<std::size_t> chooseWayOff(
        std::vector<WayOff>& candidates, const std::function<bool(const WayOff&)>& isClear);

    /// A speed taken over a stretch of frames. Frame times and physics steps
    /// do not line up, so one frame's travel over its own duration reads as
    /// up to twice the real speed.
    class SpeedSampler
    {
    public:
        explicit SpeedSampler(float window)
            : mWindow(window)
        {
        }

        /// Start over, from a speed known (or taken) to hold at this moment.
        void reset(float speed = 0.f);

        /// One frame: how far it got and how long it lasted. Travel the wrong
        /// way counts against the sample.
        void add(float travel, float duration);

        /// The speed over the last complete sample, or the one it was reset
        /// to until there is one. Never negative.
        float speed() const { return mSpeed; }

    private:
        float mWindow;
        float mTravel = 0.f;
        float mTime = 0.f;
        float mSpeed = 0.f;
    };

    /// How much further a body travels once told to stop, when its speed
    /// changes by \a rate times its top speed per second (smooth movement).
    /// The measured speed runs a sample behind, which matters while the body
    /// is still picking up speed: there it is at least what \a commandTime of
    /// being told to move has built up. Never taken to be above the top speed.
    float smoothStoppingDistance(float measuredSpeed, float commandTime, float maxSpeed, float rate);

    /// Where an actor is once an enter animation's root track has carried it
    /// \a travel (world space). The track is authored from the entry marker;
    /// an actor that began a little off the marker (\a start) is brought onto
    /// the track over the first part of the animation (\a completion, 0 to 1),
    /// so it ends on the seat exactly without a visible correction.
    osg::Vec3f followEnterTrack(
        const osg::Vec3f& start, const osg::Vec3f& entry, const osg::Vec3f& travel, float completion);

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

    /// Who holds which seat: a furniture reference's marker slot, and the
    /// actor sitting on it or on its way there.
    class SeatClaims
    {
    public:
        using Seat = std::pair<ESM::RefNum, int>;

        void claim(const Seat& seat, ESM::RefNum holder) { mClaims[seat] = holder; }

        /// Gives the seat up, unless someone else has it by now.
        void release(const Seat& seat, ESM::RefNum holder);

        /// Drops the claim whoever holds it.
        void drop(const Seat& seat) { mClaims.erase(seat); }

        std::optional<ESM::RefNum> holder(const Seat& seat) const;

        /// For a holder that may have lost its claim while it could not hold
        /// one (out of the scene): takes the seat again if nobody has it, or
        /// if whoever has it cannot hold it, by \a canHold.
        /// @return whether \a holder has the seat now.
        bool keep(const Seat& seat, ESM::RefNum holder, const std::function<bool(ESM::RefNum)>& canHold);

        bool holdsAny(ESM::RefNum holder) const;

        void clear() { mClaims.clear(); }

    private:
        std::map<Seat, ESM::RefNum> mClaims;
    };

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
        /// Gives the seat up, unless someone else has it by now.
        void release(const SeatTarget& seat, const MWWorld::Ptr& occupant);
        /// For the package of an actor that has been out of the scene: a
        /// claim counts for nothing while its holder is disabled, so the seat
        /// may have gone to someone else. Takes it again if it is free.
        /// @return whether \a occupant has the seat now.
        bool keepClaim(const SeatTarget& seat, const MWWorld::Ptr& occupant);

        /// Record that an actor got as far as sitting down. The sandbox AI
        /// reads this back once the furniture package has ended, to tell a
        /// sit that happened (rest a while before looking for another seat)
        /// from an approach that never arrived (retry promptly elsewhere).
        void noteSatDown(const MWWorld::Ptr& actor);
        bool consumeSatDown(const MWWorld::Ptr& actor);

        /// Record that an actor walked up to a seat and could not get within
        /// reach of its entry marker. A seat this has happened to
        /// sMaxFailedApproaches times is no longer offered: its marker is
        /// behind something, and every further try is a walk up to that and
        /// a shrug. \a forGood says the way was shut by the room itself
        /// (a wall, the furniture next to it) rather than possibly by
        /// someone standing there, and takes the seat out at once.
        void noteFailedApproach(const SeatTarget& seat, bool forGood);
        static constexpr int sMaxFailedApproaches = 2;

        /// Whether an actor holds a seat, sitting on it or on its way there.
        bool hasClaim(const MWWorld::ConstPtr& actor) const;

        /// Whether an actor is in a state to hold a seat: in the game, alive,
        /// and with the furniture package in front. One that is not never
        /// gets to release its seat (a dead actor's packages are not run, a
        /// script can take a package away), so its claim counts for nothing.
        static bool canHoldSeat(const MWWorld::Ptr& actor);

        /// Drop all claims and approach records (new game / load); the marker
        /// cache stays valid.
        void clearClaims();

    private:
        SeatClaims mClaims;
        std::set<ESM::RefNum> mSatDown;
        std::map<std::pair<ESM::RefNum, int>, int> mFailedApproaches;
        std::map<ESM::FormId, std::vector<SceneUtil::FurnitureMarker>> mMarkers;

        const std::vector<SceneUtil::FurnitureMarker>& markersFor(const MWWorld::Ptr& furniture);
        /// Drops the claim of a holder that can no longer hold it.
        bool isClaimed(const MWWorld::ConstPtr& furniture, int slot);
        /// Every unclaimed seat whose entry spot lies within radius of the
        /// actor, unordered.
        std::vector<SeatTarget> collectFreeSeats(const MWWorld::Ptr& actor, float radius);
    };
}

#endif
