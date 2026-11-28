#ifndef GAME_SCRIPT_FALLOUTNOTIFICATION_H
#define GAME_SCRIPT_FALLOUTNOTIFICATION_H

#include <string_view>

namespace MWScript
{
    /// Put \a text in the corner of the screen for \a seconds, with the
    /// interface texture \a icon beside it (none when empty), behind the
    /// notifications already waiting -- the original HUD's queue: one at a
    /// time, in order, and a repeat of the last one queued is dropped. Two
    /// seconds is the time the original's own callers give. This is what the
    /// quests' objective notices and inventory's "added" lines go through.
    void showFalloutNotification(std::string_view text, std::string_view icon = {}, float seconds = 2.f);
}

#endif
