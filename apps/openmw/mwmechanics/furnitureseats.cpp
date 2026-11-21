#include "furnitureseats.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadfurn.hpp>
#include <components/misc/convert.hpp>
#include <components/misc/mathutil.hpp>
#include <components/misc/rng.hpp>
#include <components/resource/niffilemanager.hpp>
#include <components/resource/resourcesystem.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/livecellref.hpp"

#include "creaturestats.hpp"
#include "pathfinding.hpp"

namespace MWMechanics
{
    namespace
    {
        // Seats whose entry spots are within this of the nearest one count as
        // the same cluster (one table's chairs, one couch's cushions) and are
        // offered in random order.
        constexpr float sSeatClusterRadius = 192.f;
        // An actor standing this close to a seat spot is standing in the
        // chair: a chair's half-extent is about 22 units and an actor's
        // radius 16, so one standing beside a chair is at least 38 out.
        constexpr float sOnSeatRadius = 36.f;
        constexpr float sOnSeatHeight = 64.f;
    }

    osg::Vec3f actorFrameToWorld(const osg::Vec3f& local, float heading)
    {
        // Headings run clockwise from +Y: ahead is (sin, cos), right is (cos, -sin).
        const float sin = std::sin(heading);
        const float cos = std::cos(heading);
        return osg::Vec3f(local.x() * cos + local.y() * sin, -local.x() * sin + local.y() * cos, local.z());
    }

    float sweptSphereTravel(
        const osg::Vec3f& from, const osg::Vec3f& direction, float radius, const osg::Vec3f& contact)
    {
        const osg::Vec3f toContact = contact - from;
        const float along = toContact * direction;
        const float aside2 = std::max(0.f, toContact.length2() - along * along);
        // The centre is a radius from the contact when they touch; it is
        // short of the contact's foot on the line by the rest of that.
        return std::max(0.f, along - std::sqrt(std::max(0.f, radius * radius - aside2)));
    }

    std::optional<std::size_t> chooseWayOff(const std::vector<WayOff>& candidates)
    {
        std::optional<std::size_t> best;
        for (std::size_t i = 0; i < candidates.size(); ++i)
        {
            if (!best.has_value())
            {
                best = i;
                continue;
            }
            const WayOff& held = candidates[*best];
            const WayOff& candidate = candidates[i];
            if (candidate.mClear != held.mClear ? candidate.mClear : candidate.mDistance < held.mDistance)
                best = i;
        }
        return best;
    }

    osg::Vec3f followEnterTrack(
        const osg::Vec3f& start, const osg::Vec3f& entry, const osg::Vec3f& travel, float completion)
    {
        // The walk-up part of the animation is where a sideways shift reads as
        // part of the stride; by the time the body lowers it is on the track.
        constexpr float blendSpan = 0.4f;
        const float t = std::clamp(completion / blendSpan, 0.f, 1.f);
        const float remaining = 1.f - t * t * (3.f - 2.f * t);
        return entry + travel + (start - entry) * remaining;
    }

    std::optional<std::size_t> findOverlappingFootprint(
        const osg::Vec3f& spot, float radius, const std::vector<ActorFootprint>& others)
    {
        for (std::size_t i = 0; i < others.size(); ++i)
        {
            const ActorFootprint& other = others[i];
            if (std::abs(other.mPosition.z() - spot.z()) >= sFootprintHeight)
                continue;
            if (distanceIgnoreZ(other.mPosition, spot) < radius + other.mRadius)
                return i;
        }
        return std::nullopt;
    }

    std::optional<std::size_t> findFootprintOnPath(
        const osg::Vec3f& from, const osg::Vec3f& to, float radius, const std::vector<ActorFootprint>& others)
    {
        const osg::Vec2f start(from.x(), from.y());
        const osg::Vec2f delta(to.x() - from.x(), to.y() - from.y());
        const float length2 = delta.length2();
        std::optional<std::size_t> nearest;
        float nearestAlong = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i < others.size(); ++i)
        {
            const ActorFootprint& other = others[i];
            // The height band is taken at both ends, so a walk down a
            // step still sees who is standing at the bottom of it.
            if (std::abs(other.mPosition.z() - from.z()) >= sFootprintHeight
                && std::abs(other.mPosition.z() - to.z()) >= sFootprintHeight)
                continue;
            const osg::Vec2f centre(other.mPosition.x(), other.mPosition.y());
            const float reach = radius + other.mRadius;
            const osg::Vec2f toCentre = centre - start;
            if (toCentre.length() < reach)
            {
                // Already touching: in the way only if the walk leads further in.
                if (length2 > 0.f && toCentre * delta > 0.f)
                {
                    nearest = i;
                    nearestAlong = 0.f;
                }
                continue;
            }
            const float along = length2 > 0.f ? std::clamp((toCentre * delta) / length2, 0.f, 1.f) : 0.f;
            const osg::Vec2f closest = start + delta * along;
            if ((centre - closest).length() < reach && along < nearestAlong)
            {
                nearest = i;
                nearestAlong = along;
            }
        }
        return nearest;
    }

    float footprintRadius(const MWWorld::ConstPtr& actor)
    {
        const osg::Vec3f halfExtents = MWBase::Environment::get().getWorld()->getHalfExtents(actor);
        return std::max(halfExtents.x(), halfExtents.y());
    }

    std::vector<ActorFootprint> otherActorFootprints(const MWWorld::Ptr& self, const osg::Vec3f& around, float range)
    {
        std::vector<MWWorld::Ptr> actors;
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(around, range, actors);
        // The player is an actor like any other here: an NPC must not walk
        // through him or sit down into him either. Listed explicitly in case
        // the mechanics list ever leaves him out.
        const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
        if (!player.isEmpty() && std::find(actors.begin(), actors.end(), player) == actors.end()
            && (player.getRefData().getPosition().asVec3() - around).length2() <= range * range)
            actors.push_back(player);
        std::vector<ActorFootprint> footprints;
        for (const MWWorld::Ptr& other : actors)
        {
            if (other == self || !other.getRefData().isEnabled() || other.getCell() != self.getCell())
                continue;
            if (other.getClass().getCreatureStats(other).isDead())
                continue;
            footprints.push_back({ other.getRefData().getPosition().asVec3(), footprintRadius(other), other });
        }
        return footprints;
    }

    FurnitureSeats& FurnitureSeats::instance()
    {
        static FurnitureSeats seats;
        return seats;
    }

    const std::vector<SceneUtil::FurnitureMarker>& FurnitureSeats::markersFor(const MWWorld::Ptr& furniture)
    {
        const ESM4::Furniture* base = furniture.get<ESM4::Furniture>()->mBase;
        const auto [it, inserted] = mMarkers.try_emplace(base->mId);
        if (inserted)
        {
            const VFS::Path::Normalized model = furniture.getClass().getCorrectedModel(furniture);
            if (!model.empty())
            {
                try
                {
                    const Nif::NIFFilePtr nif
                        = MWBase::Environment::get().getResourceSystem()->getNifFileManager()->get(model);
                    it->second = SceneUtil::getFurnitureMarkers(*nif, base->mActiveMarkerFlags);
                }
                catch (const std::exception& e)
                {
                    Log(Debug::Warning) << "FurnitureSeats: failed to read markers from " << model << ": " << e.what();
                }
            }
        }
        return it->second;
    }

    std::vector<SeatTarget> FurnitureSeats::collectFreeSeats(const MWWorld::Ptr& actor, float radius)
    {
        MWWorld::CellStore* cell = actor.getCell();
        if (cell == nullptr)
            return {};
        const osg::Vec3f actorPos = actor.getRefData().getPosition().asVec3();
        // markers sit well within this distance of the furniture origin
        const float pruneRadius = radius + 256.f;
        std::vector<SeatTarget> candidates;
        cell->forEachType<ESM4::Furniture>([&](const MWWorld::Ptr& furniture) {
            if (!furniture.getRefData().isEnabled())
                return true;
            const ESM::Position& refPos = furniture.getRefData().getPosition();
            if ((refPos.asVec3() - actorPos).length2() > pruneRadius * pruneRadius)
                return true;
            const float scale = furniture.getCellRef().getScale();
            const osg::Quat rotation = Misc::Convert::makeOsgQuat(refPos);
            for (const SceneUtil::FurnitureMarker& marker : markersFor(furniture))
            {
                if (isClaimed(furniture, marker.mSlot))
                    continue;
                if (const auto failed = mFailedApproaches.find({ furniture.getCellRef().getRefNum(), marker.mSlot });
                    failed != mFailedApproaches.end() && failed->second >= sMaxFailedApproaches)
                    continue;
                const osg::Vec3f entry = refPos.asVec3() + rotation * (marker.mOffset * scale);
                if ((entry - actorPos).length2() > radius * radius)
                    continue;
                const float approach = Misc::normalizeAngle(refPos.rot[2] + marker.mHeading);
                // The seat is where the enter animation ends up, starting from
                // the marker and facing the approach heading.
                const osg::Vec3f seat
                    = entry + actorFrameToWorld(SceneUtil::seatOffset(marker.mKind) * scale, approach);
                const float heading = Misc::normalizeAngle(approach + SceneUtil::seatedHeadingOffset(marker.mKind));
                // mApproachPosition starts at the marker; the caller replaces
                // it with the nearest walkable ground once it knows the
                // actor's navmesh.
                candidates.push_back({ furniture, marker.mSlot, marker.mKind, entry, entry, seat, approach, heading });
            }
            return true;
        });
        return candidates;
    }

    std::optional<SeatTarget> FurnitureSeats::findSeatUnderActor(const MWWorld::Ptr& actor)
    {
        const osg::Vec3f actorPos = actor.getRefData().getPosition().asVec3();
        std::optional<SeatTarget> best;
        float bestDistance = sOnSeatRadius;
        for (const SeatTarget& seat : collectFreeSeats(actor, sOnSeatRadius + 128.f))
        {
            const float distance = distanceIgnoreZ(seat.mSeatPosition, actorPos);
            if (distance < bestDistance && std::abs(seat.mSeatPosition.z() - actorPos.z()) <= sOnSeatHeight)
            {
                bestDistance = distance;
                best = seat;
            }
        }
        return best;
    }

    std::vector<SeatTarget> FurnitureSeats::findFreeSeats(const MWWorld::Ptr& actor, float radius, std::size_t limit)
    {
        const osg::Vec3f actorPos = actor.getRefData().getPosition().asVec3();
        std::vector<SeatTarget> candidates = collectFreeSeats(actor, radius);
        // A seat is free when nobody has claimed it, but an actor with no
        // wish to sit can still be standing on its entry marker (the
        // Goodsprings settler in the Prospector Saloon stands 3 units from
        // one). Walking up to such a seat ends inside him.
        if (!candidates.empty())
        {
            const float selfRadius = footprintRadius(actor);
            const std::vector<ActorFootprint> others = otherActorFootprints(actor, actorPos, radius + 256.f);
            candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                 [&](const SeatTarget& seat) {
                                     const std::optional<std::size_t> hit
                                         = findOverlappingFootprint(seat.mEntryPosition, selfRadius, others);
                                     if (!hit.has_value())
                                         return false;
                                     const ActorFootprint& other = others[*hit];
                                     Log(Debug::Verbose)
                                         << "FurnitureSeats: " << actor.getCellRef().getRefId() << " rejects seat slot "
                                         << seat.mSlot << " of " << seat.mFurniture.getCellRef().getRefId()
                                         << ": actor " << other.mActor.getCellRef().getRefId() << " stands "
                                         << distanceIgnoreZ(other.mPosition, seat.mEntryPosition)
                                         << " units from its entry marker (radii " << selfRadius << " + "
                                         << other.mRadius << ")";
                                     return true;
                                 }),
                candidates.end());
        }
        if (candidates.empty())
            return {};
        // Nearest first. Picking at random among the nearest few was tried
        // and reads badly: the FNV navmesh is fragmented per room, so the
        // runner-up is regularly a chair behind a wall, and every such pick
        // costs the actor a full walk-up-and-give-up cycle. The caller
        // instead takes the first entry it can path to, which keeps actors
        // on the furniture actually in front of them.
        std::sort(candidates.begin(), candidates.end(), [&](const SeatTarget& lhs, const SeatTarget& rhs) {
            return (lhs.mEntryPosition - actorPos).length2() < (rhs.mEntryPosition - actorPos).length2();
        });
        // Seats standing together — the chairs around one table, the slots of
        // a couch — are equally good; shuffle those so an actor does not
        // always take the same one.
        const float nearest = (candidates.front().mEntryPosition - actorPos).length();
        const auto beyondCluster = std::find_if(candidates.begin(), candidates.end(), [&](const SeatTarget& seat) {
            return (seat.mEntryPosition - actorPos).length() > nearest + sSeatClusterRadius;
        });
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        for (auto it = candidates.begin(); it != beyondCluster; ++it)
            std::iter_swap(it, it + Misc::Rng::rollDice(static_cast<int>(beyondCluster - it), prng));
        if (candidates.size() > limit)
            candidates.resize(limit);
        return candidates;
    }

    void FurnitureSeats::claim(const SeatTarget& seat, const MWWorld::Ptr& occupant)
    {
        mClaims[{ seat.mFurniture.getCellRef().getRefNum(), seat.mSlot }] = occupant.getCellRef().getRefNum();
    }

    void FurnitureSeats::release(const SeatTarget& seat)
    {
        mClaims.erase({ seat.mFurniture.getCellRef().getRefNum(), seat.mSlot });
    }

    bool FurnitureSeats::isClaimed(const MWWorld::ConstPtr& furniture, int slot) const
    {
        return mClaims.find({ furniture.getCellRef().getRefNum(), slot }) != mClaims.end();
    }

    void FurnitureSeats::noteSatDown(const MWWorld::Ptr& actor)
    {
        mSatDown.insert(actor.getCellRef().getRefNum());
    }

    bool FurnitureSeats::consumeSatDown(const MWWorld::Ptr& actor)
    {
        return mSatDown.erase(actor.getCellRef().getRefNum()) > 0;
    }

    void FurnitureSeats::noteFailedApproach(const SeatTarget& seat, bool forGood)
    {
        int& count = mFailedApproaches[{ seat.mFurniture.getCellRef().getRefNum(), seat.mSlot }];
        count = forGood ? sMaxFailedApproaches : count + 1;
        if (count >= sMaxFailedApproaches)
            Log(Debug::Info) << "FurnitureSeats: seat slot " << seat.mSlot << " of "
                             << seat.mFurniture.getCellRef().getRefId()
                             << " is out of use: its entry marker cannot be walked to";
    }

    bool FurnitureSeats::hasClaim(const MWWorld::ConstPtr& actor) const
    {
        const ESM::RefNum refNum = actor.getCellRef().getRefNum();
        return std::any_of(mClaims.begin(), mClaims.end(), [&](const auto& claim) { return claim.second == refNum; });
    }

    void FurnitureSeats::clearClaims()
    {
        mClaims.clear();
        mSatDown.clear();
        mFailedApproaches.clear();
    }
}
