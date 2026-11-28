#ifndef OPENMW_COMPONENTS_ESM4_LOADFACT_H
#define OPENMW_COMPONENTS_ESM4_LOADFACT_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

namespace ESM4
{
    class Reader;

    /// One XNAM: how this faction stands towards another faction (or a race).
    struct FactionRelation
    {
        ESM::FormId mOther;
        /// The disposition modifier ("reaction").
        std::int32_t mModifier = 0;
        /// FNV's group combat reaction: 0 neutral, 1 enemy, 2 ally, 3 friend.
        std::uint32_t mCombatReaction = 0;
    };

    /// A rank: RNAM opens it, MNAM, FNAM and INAM name it. The game numbers
    /// ranks by their position in the record, not by the RNAM value.
    struct FactionRank
    {
        std::int32_t mNumber = 0;
        std::string mMaleTitle;
        std::string mFemaleTitle;
        std::string mInsignia;
    };

    struct Faction
    {
        /// DATA flags. The bits from 0x8 to 0x40 are not in the files: the
        /// game keeps the player's standing with the faction in the same word.
        enum Flags : std::uint32_t
        {
            Flag_HiddenFromPC = 0x1,
            Flag_Evil = 0x2,
            Flag_SpecialCombat = 0x4,
            Flag_TrackCrime = 0x100,
            Flag_AllowSell = 0x200,
        };

        ESM::FormId mId; // from the header
        std::uint32_t mFlags = 0; // from the header, see enum type RecordFlag for details

        std::string mEditorId;
        std::string mFullName;

        std::vector<FactionRelation> mRelations;
        std::uint32_t mFactionFlags = 0;
        /// CNAM (Fallout 3's crime gold multiplier); FNV's loader ignores it.
        std::optional<float> mCrimeGoldMultiplier;
        std::vector<FactionRank> mRanks;
        /// WMI1: the reputation (REPU) the faction is tied to, if any.
        ESM::FormId mReputation;

        void load(ESM4::Reader& reader);

        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_FACT4;
    };
}

#endif
