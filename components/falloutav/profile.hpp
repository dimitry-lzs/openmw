#ifndef OPENMW_COMPONENTS_FALLOUTAV_PROFILE_H
#define OPENMW_COMPONENTS_FALLOUTAV_PROFILE_H

#include "sheet.hpp"

namespace ESM4
{
    struct Class;
    struct Creature;
    struct Npc;
}

namespace FalloutAV
{
    /// The records an NPC's actor values come from: a template chain hands each
    /// aspect to a different record (Npc::Template_UseStats, _UseAIData,
    /// _UseBaseData, _UseTraits for the class). Any of them may be null.
    struct NpcRecords
    {
        const ESM4::Npc* mStats = nullptr;
        const ESM4::Npc* mAIData = nullptr;
        const ESM4::Npc* mBaseData = nullptr;
        const ESM4::Class* mClass = nullptr;
    };

    struct CreatureRecords
    {
        const ESM4::Creature* mStats = nullptr;
        const ESM4::Creature* mAIData = nullptr;
        const ESM4::Creature* mBaseData = nullptr;
    };

    /// \param playerLevel the level a PC-level-multiplied record is worked out
    ///        at, which also decides an auto-calculated NPC's skills
    Profile makeNpcProfile(const NpcRecords& records, bool isPlayer, int playerLevel, const Settings& settings);
    Profile makeCreatureProfile(const CreatureRecords& records, int playerLevel);
}

#endif
