#include "falloutcommands.hpp"

#include <cmath>
#include <sstream>

#include <components/debug/debuglog.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/inputmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwworld/cellref.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/refdata.hpp"

namespace MWScript
{
    namespace FalloutCommandRules
    {
        std::uint8_t controlMask(const std::vector<int>& arguments, bool disableDefaults)
        {
            std::uint8_t mask = 0;
            for (std::size_t i = 0; i < sArgumentBits.size(); ++i)
            {
                // Disable's first three default to 1, its other four to 0.
                const bool byDefault = !disableDefaults || i < 3;
                const bool set = i < arguments.size() ? arguments[i] != 0 : byDefault;
                if (set)
                    mask |= sArgumentBits[i];
            }
            return mask;
        }

        std::uint8_t applyControls(std::uint8_t disabled, std::uint8_t mask, bool disable)
        {
            std::uint8_t result
                = disable ? static_cast<std::uint8_t>(disabled | mask) : static_cast<std::uint8_t>(disabled & ~mask);
            if (result != 0xff)
                result &= 0x7f;
            return result;
        }

        bool anyDisabled(std::uint8_t disabled, std::uint8_t mask)
        {
            return (disabled & mask) != 0;
        }

        std::string describeControls(std::uint8_t disabled)
        {
            static constexpr std::pair<std::uint8_t, const char*> names[] = {
                { Control_Movement, "movement" },
                { Control_PipBoy, "pipboy" },
                { Control_Fighting, "fighting" },
                { Control_POV, "pov" },
                { Control_Looking, "looking" },
                { Control_RolloverText, "rollover" },
                { Control_Sneaking, "sneaking" },
            };
            std::string out;
            for (const auto& [bit, name] : names)
                out += std::string(out.empty() ? "" : " ") + name + ((disabled & bit) != 0 ? "=off" : "=on");
            return out;
        }

        bool setOpenStateActs(OpenState state, bool open)
        {
            const int value = static_cast<int>(state);
            return open ? value > static_cast<int>(OpenState::Opening) : value < static_cast<int>(OpenState::Closed);
        }

        osg::Vec3f placeOffset(float yaw, int distance, int direction)
        {
            if (distance == 0)
                return {};
            const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
            const osg::Vec3f right(std::cos(yaw), -std::sin(yaw), 0.f);
            const float d = static_cast<float>(distance);
            switch (direction)
            {
                case 1:
                    return forward * -d;
                case 2:
                    return right * -d;
                case 3:
                    return right * d;
                default:
                    return forward * d;
            }
        }

        osg::Vec3f placeSpot(const osg::Vec3f& centre, int index, int startEighth)
        {
            const int slot = index % 9;
            if (slot == 0)
                return centre;
            constexpr float eighth = 0.785398185f;
            const float angle = (startEighth + slot - 1) * eighth;
            return centre + osg::Vec3f(std::cos(angle), std::sin(angle), 0.f) * 100.f;
        }
    }

    namespace
    {
        using namespace FalloutCommandRules;

        MWBase::InputManager* input()
        {
            return MWBase::Environment::get().getInputManager();
        }
    }

    void FalloutCommandRuntime::clear()
    {
        // Whatever the scripts left disabled comes back with a new game.
        if (mDisabledControls != 0)
            changeControls(mDisabledControls, false);
        mDestroyed.clear();
        mOpen.clear();
        mTeammates.clear();
        mUnconscious.clear();
        mGhosts.clear();
        mLastIdle.clear();
        mLastGroup.clear();
        mShownMarkers.clear();
        mFastTravel = true;
        mLogged.clear();
    }

    std::uint8_t FalloutCommandRuntime::changeControls(std::uint8_t mask, bool disable)
    {
        const std::uint8_t before = mDisabledControls;
        mDisabledControls = applyControls(mDisabledControls, mask, disable);
        if (before != mDisabledControls)
        {
            applyControlSwitches(before ^ mDisabledControls);
            Log(Debug::Info) << "Fallout player controls: " << describeControls(mDisabledControls);
        }
        return mDisabledControls;
    }

    void FalloutCommandRuntime::applyControlSwitches(std::uint8_t changed) const
    {
        MWBase::InputManager* manager = input();
        if (manager == nullptr)
            return;
        // The engine's switches for what FNV's bits stop. Its "playercontrols"
        // is coarser than FNV's movement bit: it also stops activation and the
        // inventory. Pip-Boy, rollover text and sneaking have no switch here
        // and are kept as state (GetPlayerControlsDisabled reads them).
        const auto set = [&](std::uint8_t bit, std::string_view name) {
            if ((changed & bit) != 0)
                manager->toggleControlSwitch(name, (mDisabledControls & bit) == 0);
        };
        set(Control_Movement, "playercontrols");
        // The engine's looking switch also turns the player back to a zero
        // rotation (Morrowind's DisablePlayerLooking). FNV's looking bit only
        // stops the mouse turning the view (PlayerCharacter::SetControlsDisabled
        // 0x0095f590 does nothing else with it), so the rotation is kept.
        if ((changed & Control_Looking) != 0)
        {
            MWBase::World* world = MWBase::Environment::get().getWorld();
            const MWWorld::Ptr player = world == nullptr ? MWWorld::Ptr() : world->getPlayerPtr();
            const osg::Vec3f rotation
                = player.isEmpty() ? osg::Vec3f() : player.getRefData().getPosition().asRotationVec3();
            set(Control_Looking, "playerlooking");
            if (!player.isEmpty())
                world->rotateObject(player, rotation);
        }
        set(Control_Fighting, "playerfighting");
        set(Control_Fighting, "playermagic");
        set(Control_POV, "playerviewswitch");
        // Disabling the POV switch puts the game's camera in first person
        // (PlayerCharacter::SetControlsDisabled 0x0095f590).
        if ((changed & Control_POV) != 0 && (mDisabledControls & Control_POV) != 0)
            if (MWBase::World* world = MWBase::Environment::get().getWorld();
                world != nullptr && !world->isFirstPerson())
                world->togglePOV(true);
    }

    ESM::RefNum FalloutCommandRuntime::key(const MWWorld::ConstPtr& ptr)
    {
        return ptr.getCellRef().getRefNum();
    }

    void FalloutCommandRuntime::setDestroyed(const MWWorld::Ptr& ptr, bool destroyed)
    {
        if (destroyed)
            mDestroyed.insert(key(ptr));
        else
            mDestroyed.erase(key(ptr));
    }

    bool FalloutCommandRuntime::isDestroyed(const MWWorld::ConstPtr& ptr) const
    {
        return !ptr.isEmpty() && mDestroyed.count(key(ptr)) != 0;
    }

    OpenState FalloutCommandRuntime::getOpenState(const MWWorld::Ptr& ptr) const
    {
        const auto found = mOpen.find(key(ptr));
        if (found == mOpen.end())
            return OpenState::Closed;
        return found->second ? OpenState::Open : OpenState::Closed;
    }

    void FalloutCommandRuntime::setOpen(const MWWorld::Ptr& ptr, bool open)
    {
        mOpen[key(ptr)] = open;
    }

    void FalloutCommandRuntime::setTeammate(const MWWorld::Ptr& actor, bool teammate)
    {
        if (teammate)
            mTeammates.insert(key(actor));
        else
            mTeammates.erase(key(actor));
    }

    bool FalloutCommandRuntime::isTeammate(const MWWorld::Ptr& actor) const
    {
        return mTeammates.count(key(actor)) != 0;
    }

    void FalloutCommandRuntime::setUnconscious(const MWWorld::Ptr& actor, bool unconscious)
    {
        if (unconscious)
            mUnconscious.insert(key(actor));
        else
            mUnconscious.erase(key(actor));
    }

    bool FalloutCommandRuntime::isUnconscious(const MWWorld::Ptr& actor) const
    {
        return mUnconscious.count(key(actor)) != 0;
    }

    void FalloutCommandRuntime::setGhost(const MWWorld::Ptr& actor, bool ghost)
    {
        if (ghost)
            mGhosts.insert(key(actor));
        else
            mGhosts.erase(key(actor));
    }

    bool FalloutCommandRuntime::isGhost(const MWWorld::Ptr& actor) const
    {
        return mGhosts.count(key(actor)) != 0;
    }

    void FalloutCommandRuntime::setLastIdle(const MWWorld::Ptr& actor, const ESM::RefId& idle)
    {
        mLastIdle[key(actor)] = idle;
    }

    ESM::RefId FalloutCommandRuntime::getLastIdle(const MWWorld::Ptr& actor) const
    {
        const auto found = mLastIdle.find(key(actor));
        return found == mLastIdle.end() ? ESM::RefId() : found->second;
    }

    void FalloutCommandRuntime::setLastGroup(const MWWorld::Ptr& ptr, const std::string& group)
    {
        mLastGroup[key(ptr)] = group;
    }

    std::string FalloutCommandRuntime::describe(const MWWorld::Ptr& ptr) const
    {
        std::ostringstream out;
        out << "destroyed=" << (isDestroyed(ptr) ? 1 : 0) << " openstate=" << static_cast<int>(getOpenState(ptr))
            << " teammate=" << (isTeammate(ptr) ? 1 : 0) << " unconscious=" << (isUnconscious(ptr) ? 1 : 0)
            << " ghost=" << (isGhost(ptr) ? 1 : 0);
        const ESM::RefId idle = getLastIdle(ptr);
        out << " lastidle=" << (idle.empty() ? std::string("none") : idle.toDebugString());
        const auto group = mLastGroup.find(key(ptr));
        out << " lastgroup=" << (group == mLastGroup.end() ? std::string("none") : group->second);
        return out.str();
    }

    std::uint32_t FalloutCommandRuntime::createdReferenceId(const ESM::RefNum& refNum)
    {
        return 0xff000000u | (refNum.mIndex & 0xffffffu);
    }
}
