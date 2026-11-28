#ifndef GAME_SCRIPT_FALLOUTCOMMANDS_H
#define GAME_SCRIPT_FALLOUTCOMMANDS_H

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <osg/Vec3f>

#include <components/esm/refid.hpp>
#include <components/esm3/refnum.hpp>

#include "../mwworld/ptr.hpp"

namespace MWScript
{
    /// The rules of the world and actor commands that need no world to state:
    /// unit-tested on their own (openmw_tests/mwscript/testfalloutcommands.cpp).
    namespace FalloutCommandRules
    {
        /// The player control bits, as the game numbers them (its name table
        /// at 0x0118c608 lists them in this order).
        enum ControlBit : std::uint8_t
        {
            Control_Movement = 0x01,
            Control_Looking = 0x02,
            Control_PipBoy = 0x04,
            Control_Fighting = 0x08,
            Control_POV = 0x10,
            Control_RolloverText = 0x20,
            Control_Sneaking = 0x40,
        };

        /// Disable/EnablePlayerControls and GetPlayerControlsDisabled take
        /// their seven flags in this order: movement, Pip-Boy, fighting, POV,
        /// looking, rollover text, sneaking.
        constexpr std::array<std::uint8_t, 7> sArgumentBits = { Control_Movement, Control_PipBoy, Control_Fighting,
            Control_POV, Control_Looking, Control_RolloverText, Control_Sneaking };

        /// What a call's flags mean: the arguments the source passed, the rest
        /// at the command's default (Disable: 1 1 1 0 0 0 0, the other two all
        /// 1).
        std::uint8_t controlMask(const std::vector<int>& arguments, bool disableDefaults);

        /// The disabled bits after a Disable (\a disable) or Enable of \a mask.
        /// The game keeps seven bits; an all-ones byte stays as it is
        /// (PlayerCharacter::SetControlsDisabled).
        std::uint8_t applyControls(std::uint8_t disabled, std::uint8_t mask, bool disable);

        /// GetPlayerControlsDisabled: is any of \a mask disabled?
        bool anyDisabled(std::uint8_t disabled, std::uint8_t mask);

        std::string describeControls(std::uint8_t disabled);

        /// GetOpenState's answer (BGSOpenCloseForm::GetOpenState).
        enum class OpenState : int
        {
            None = 0,
            Open = 1,
            Opening = 2,
            Closed = 3,
            Closing = 4,
        };

        /// Does SetOpenState \a open act on an object in \a state? Opening acts
        /// on a closed or closing object, closing on anything below closed
        /// (Script::SetOpenStateFunction 0x005ced30).
        bool setOpenStateActs(OpenState state, bool open);

        /// PlaceAtMe's distance offset: along the placer's forward axis for
        /// direction 0, backwards for 1, to its left for 2 and its right for 3
        /// (PlaceAtMeFunctionBase 0x005c4b30). \a yaw is the placer's rotation
        /// about z in radians, the engine's convention (forward is +y).
        osg::Vec3f placeOffset(float yaw, int distance, int direction);

        /// Where the n-th of several placed objects goes: the first at the
        /// spot, the next eight on a ring of 100 units around it, starting at
        /// \a startEighth eighths of a turn, then round again.
        osg::Vec3f placeSpot(const osg::Vec3f& centre, int index, int startEighth);
    }

    /// The state the world and actor commands keep that the engine has no
    /// field for: the player's disabled controls, destroyed references, open
    /// state, actor flags and the last idle each actor played. One object with
    /// one reset (FalloutScripts::clear), so it can be saved later.
    class FalloutCommandRuntime
    {
    public:
        void clear();

        std::uint8_t getDisabledControls() const { return mDisabledControls; }
        /// Applies the change to the engine's input switches; \return the new bits.
        std::uint8_t changeControls(std::uint8_t mask, bool disable);

        void setDestroyed(const MWWorld::Ptr& ptr, bool destroyed);
        bool isDestroyed(const MWWorld::ConstPtr& ptr) const;

        /// Open or closed as the scripts last set it, or as the game starts
        /// every openable object: closed.
        FalloutCommandRules::OpenState getOpenState(const MWWorld::Ptr& ptr) const;
        void setOpen(const MWWorld::Ptr& ptr, bool open);

        void setTeammate(const MWWorld::Ptr& actor, bool teammate);
        bool isTeammate(const MWWorld::Ptr& actor) const;
        int getTeammateCount() const { return static_cast<int>(mTeammates.size()); }

        void setUnconscious(const MWWorld::Ptr& actor, bool unconscious);
        bool isUnconscious(const MWWorld::Ptr& actor) const;

        void setGhost(const MWWorld::Ptr& actor, bool ghost);
        bool isGhost(const MWWorld::Ptr& actor) const;

        void setLastIdle(const MWWorld::Ptr& actor, const ESM::RefId& idle);
        ESM::RefId getLastIdle(const MWWorld::Ptr& actor) const;

        /// The last group PlayGroup asked of \a ptr, for the read-back.
        void setLastGroup(const MWWorld::Ptr& ptr, const std::string& group);

        /// What the console's fnvcommandstate prints for \a ptr.
        std::string describe(const MWWorld::Ptr& ptr) const;

        /// The 32-bit id a script holds for a reference the engine created
        /// (PlaceAtMe): the game's 0xFF prefix for created references over the
        /// engine's own counter. FalloutScripts::findReference reads it back.
        static std::uint32_t createdReferenceId(const ESM::RefNum& refNum);

        /// Every map marker ShowMap revealed, and fast travel, for the
        /// read-back until there is a map.
        void showMapMarker(const ESM::RefId& marker) { mShownMarkers.insert(marker); }
        void setFastTravel(bool enabled) { mFastTravel = enabled; }

        /// For calls run every frame: \return true the first time \a key is seen.
        bool logOnce(const std::string& key) { return mLogged.insert(key).second; }

    private:
        static ESM::RefNum key(const MWWorld::ConstPtr& ptr);
        void applyControlSwitches(std::uint8_t changed) const;

        std::uint8_t mDisabledControls = 0;
        std::set<ESM::RefNum> mDestroyed;
        std::map<ESM::RefNum, bool> mOpen;
        std::set<ESM::RefNum> mTeammates;
        std::set<ESM::RefNum> mUnconscious;
        std::set<ESM::RefNum> mGhosts;
        std::map<ESM::RefNum, ESM::RefId> mLastIdle;
        std::map<ESM::RefNum, std::string> mLastGroup;
        std::set<ESM::RefId> mShownMarkers;
        bool mFastTravel = true;
        std::set<std::string> mLogged;
    };
}

#endif
