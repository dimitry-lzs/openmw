#ifndef ESM4_PERK_H
#define ESM4_PERK_H

#include <cstdint>
#include <string>
#include <vector>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

#include "condition.hpp"
#include "script.hpp"

namespace ESM4
{
    class Reader;

    /// One PRKE..PRKF block of a PERK: what holding the perk at one rank does.
    struct PerkEntry
    {
        enum class Type : std::uint8_t
        {
            /// Sets a quest stage when the rank is reached.
            Quest = 0,
            /// Gives the actor an ability (SPEL) while the rank is held.
            Ability = 1,
            /// Changes a value the engine asks the perks about (an entry point).
            EntryPoint = 2,
        };

        /// EPFT: the kind of data an entry point's function carries.
        enum class DataType : std::uint8_t
        {
            None = 0,
            OneValue = 1,
            TwoValues = 2,
            LeveledList = 3,
            ActivateChoice = 4,
        };

        Type mType = Type::Quest;
        /// The rank, counted from 0, whose holder the entry applies to.
        std::uint8_t mRank = 0;
        std::uint8_t mPriority = 0;

        // Quest (DATA: quest, stage)
        ESM::FormId mQuest;
        std::uint8_t mStage = 0;

        // Ability (DATA: SPEL)
        ESM::FormId mAbility;

        // Entry point (DATA: entry point, function, tab count)
        std::uint8_t mEntryPoint = 0;
        std::uint8_t mFunction = 0;
        /// One condition list per tab (PRKC selects the tab the CTDA after it
        /// belong to); as many tabs as the entry point has filter forms.
        std::vector<std::vector<Condition>> mTabs;
        DataType mDataType = DataType::None;
        /// EPFD: the one value, or the first of two.
        float mValue1 = 0.f;
        /// EPFD: the second of two values.
        float mValue2 = 0.f;
        /// EPFD of a levelled-list function.
        ESM::FormId mLeveledList;
        /// EPF2: an activate choice's label.
        std::string mChoiceLabel;
        /// EPF3: an activate choice's flags.
        std::uint16_t mChoiceFlags = 0;
        /// An activate choice's result script (SCHR, SCDA, SCTX, SCRO...).
        ScriptDefinition mScript;
    };

    /// PERK: a perk or a trait. Dialogue reads the name for its perk checks
    /// ("[Black Widow]"); the perks runtime the rest.
    struct Perk
    {
        ESM::FormId mId;
        std::uint32_t mFlags;

        std::string mEditorId;
        std::string mFullName;
        std::string mDescription;
        std::string mIcon;

        /// DATA. Older, shorter forms leave the later fields at these values.
        bool mTrait = false;
        std::uint8_t mLevel = 0;
        std::uint8_t mRanks = 1;
        bool mPlayable = true;
        bool mHidden = false;

        /// The requirements (the perk's own CTDA, before its first entry).
        std::vector<Condition> mConditions;
        /// Ordered by rank, then priority (highest first), then type: the
        /// order the game keeps them in. Entries of equal key keep the later
        /// one first, as the game's sorted insertion does.
        std::vector<PerkEntry> mEntries;
        /// The record could not be read the way the game reads it (an entry
        /// of an unknown type, a DATA of the wrong size): the game stops
        /// loading such a record there; what was read before is kept.
        bool mLoadFailed = false;

        void load(ESM4::Reader& reader);

        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_PERK4;
    };

    /// Where \a entry goes among \a entries (the game's order): before the
    /// first entry that does not sort ahead of it.
    void insertPerkEntry(std::vector<PerkEntry>& entries, PerkEntry entry);
}

#endif // ESM4_PERK_H
