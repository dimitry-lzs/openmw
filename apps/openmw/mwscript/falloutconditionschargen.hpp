#ifndef GAME_SCRIPT_FALLOUTCONDITIONSCHARGEN_H
#define GAME_SCRIPT_FALLOUTCONDITIONSCHARGEN_H

#include <components/esm/refid.hpp>

namespace MWScript::ConditionChargen
{
    /// The player's FNV race and sex, as the race menu and SexChange leave
    /// them (the player is not an FNV NPC, so its record cannot say).
    /// GetIsRace, GetIsSex and GetPCIsSex on the player answer from these.
    ESM::RefId getPlayerRace();
    /// 0 male, 1 female.
    int getPlayerSex();
}

#endif
