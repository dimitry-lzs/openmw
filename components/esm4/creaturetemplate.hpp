#ifndef ESM4_CREATURETEMPLATE_H
#define ESM4_CREATURETEMPLATE_H

#include <cstdint>
#include <functional>
#include <vector>

#include <components/esm/formid.hpp>

namespace ESM4
{
    struct Creature;
    struct LevelledCreature;

    /// Where the records a template chain names are found (the store in the game, tables in tests).
    struct CreatureLookup
    {
        std::function<const Creature*(ESM::FormId)> mCreature;
        std::function<const LevelledCreature*(ESM::FormId)> mList;
    };

    struct CreatureChain
    {
        /// The placed record first, then the records its templates lead through.
        std::vector<const Creature*> mRecords;
        /// A levelled template the creature depends on came up with nothing: nothing stands here.
        bool mEmpty = false;
    };

    /// FO3/FNV creatures name a template that supplies whichever aspects their template flags
    /// defer to it. The template may be another creature or a levelled list, which is resolved for
    /// the level with a pick seeded by @p seed (see pickLevelledEntry), lists within lists
    /// included. Loops and missing records end the chain.
    CreatureChain resolveCreatureChain(
        const Creature& base, int level, std::uint32_t seed, const CreatureLookup& lookup);

    /// The record that supplies an aspect (one of the Npc::Template_* flags, which creatures
    /// share): the first of the chain that does not defer it, or the last one when all do.
    const Creature* chooseCreatureTemplate(const CreatureChain& chain, std::uint16_t flag);
}

#endif
