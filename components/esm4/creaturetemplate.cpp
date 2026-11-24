#include "creaturetemplate.hpp"

#include <algorithm>

#include "levelledpick.hpp"
#include "loadcrea.hpp"
#include "loadlvlc.hpp"

namespace ESM4
{
    namespace
    {
        // Lists nest a few deep in the game's data; this only has to stop a list that contains itself.
        constexpr int sMaxListDepth = 16;

        const Creature* resolve(
            ESM::FormId id, int level, std::uint32_t seed, const CreatureLookup& lookup, int depth, bool& nothing)
        {
            if (const Creature* creature = lookup.mCreature(id))
                return creature;
            const LevelledCreature* list = lookup.mList(id);
            if (list == nullptr || depth >= sMaxListDepth)
                return nullptr;
            const std::uint32_t listSeed = mixLevelledSeed(seed, id.toUint32());
            const auto picked = pickLevelledEntry(
                list->mLvlObject, level, list->calcAllLvlLessThanPlayer(), list->chanceNone(), listSeed);
            if (!picked.has_value())
            {
                nothing = true;
                return nullptr;
            }
            return resolve(
                ESM::FormId::fromUint32(list->mLvlObject[*picked].item), level, listSeed, lookup, depth + 1, nothing);
        }
    }

    CreatureChain resolveCreatureChain(
        const Creature& base, int level, std::uint32_t seed, const CreatureLookup& lookup)
    {
        CreatureChain chain;
        chain.mRecords.push_back(&base);
        const Creature* current = &base;
        while (!current->mBaseTemplate.isZeroOrUnset())
        {
            bool nothing = false;
            const Creature* next = resolve(current->mBaseTemplate, level, seed, lookup, 0, nothing);
            if (nothing && current->mBaseConfig.fo3.templateFlags != 0)
                chain.mEmpty = true;
            if (next == nullptr
                || std::find(chain.mRecords.begin(), chain.mRecords.end(), next) != chain.mRecords.end())
                break;
            chain.mRecords.push_back(next);
            current = next;
        }
        return chain;
    }

    const Creature* chooseCreatureTemplate(const CreatureChain& chain, std::uint16_t flag)
    {
        if (chain.mRecords.empty())
            return nullptr;
        for (const Creature* record : chain.mRecords)
            if (record->mBaseTemplate.isZeroOrUnset() || (record->mBaseConfig.fo3.templateFlags & flag) == 0)
                return record;
        return chain.mRecords.back();
    }
}
