#ifndef GAME_MWMECHANICS_FALLOUTANIMCOMMANDS_H
#define GAME_MWMECHANICS_FALLOUTANIMCOMMANDS_H

#include <string>
#include <string_view>

#include "../mwworld/ptr.hpp"

namespace ESM4
{
    struct IdleAnimation;
}

/// The one place FNV script commands (PlayGroup, PlayIdle, IsAnimPlaying) and,
/// at integration, the packages' sandbox idles reach an actor's or object's
/// animation. Each call says why it did nothing, for the log.
namespace MWMechanics::FalloutAnim
{
    /// PlayGroup <group> [flags] (Script::PlayGroupFunction 0x005c0df0): an
    /// actor plays the group through its character controller as a scripted
    /// animation; anything else plays the sequence of that name its mesh
    /// carries. \a flags above 0 blends in over a tenth of a second per unit
    /// in the original; this engine starts the group at once.
    bool playGroup(const MWWorld::Ptr& ptr, std::string_view group, int flags, std::string& why);

    /// IsAnimPlaying [group] (Script::IsAnimPlayingFunction 0x005c14a0): any
    /// group when \a group is empty.
    bool isAnimPlaying(const MWWorld::Ptr& ptr, std::string_view group);

    /// PlayIdle <idle> (Script::PlayIdleFunction 0x005cb2d0): an actor plays
    /// the IDLE record's kf file, unless it is already playing that idle.
    bool playIdle(const MWWorld::Ptr& actor, const ESM4::IdleAnimation& idle, std::string& why);

    /// The group an IDLE record's animation plays under in this engine.
    std::string idleGroup(const ESM4::IdleAnimation& idle);
}

#endif
