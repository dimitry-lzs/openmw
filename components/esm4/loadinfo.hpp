/*
  Copyright (C) 2020 cc9cii

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.

  cc9cii cc9c@iinet.net.au

  Much of the information on the data structures are based on the information
  from Tes4Mod:Mod_File_Format and Tes5Mod:File_Formats but also refined by
  trial & error.  See http://en.uesp.net/wiki for details.

*/
#ifndef ESM4_INFO_H
#define ESM4_INFO_H

#include <cstdint>
#include <string>
#include <vector>

#include "condition.hpp"
#include "script.hpp" // TargetCondition
#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

namespace ESM4
{
    class Reader;
    class Writer;

    enum InfoFlag
    {
        INFO_Goodbye = 0x0001,
        INFO_Random = 0x0002,
        INFO_SayOnce = 0x0004,
        INFO_RunImmediately = 0x0008,
        INFO_InfoRefusal = 0x0010,
        INFO_RandomEnd = 0x0020,
        INFO_RunForRumors = 0x0040,
        INFO_SpeechChallenge = 0x0080,
        INFO_SayOnceADay = 0x0100,
        INFO_AlwaysDarken = 0x0200,
        // FO3/FONV: the second flag byte's 0x10 and 0x20
        INFO_LowIntelligence = 0x1000,
        INFO_HighIntelligence = 0x2000
    };

    /// One line an INFO says: TRDT, then its text and notes (NAM1-NAM3) and,
    /// in FO3/FONV, the speaker's and listener's idles (SNAM, LNAM). An INFO
    /// repeats the group once per line.
    struct DialogResponse
    {
        std::uint32_t mEmotion = 0; // EmotionType
        std::int32_t mEmotionValue = 0;
        /// The line's number, which the voice file's name ends with.
        std::uint8_t mNumber = 0;
        ESM::FormId mSound; // FO3/FONV: a SOUN said instead of the voice file
        bool mUseEmotionAnimation = false;
        std::string mText;
        std::string mNotes;
        std::string mEdits;
        ESM::FormId mSpeakerIdle; // FO3/FONV
        ESM::FormId mListenerIdle; // FO3/FONV
    };

    struct DialogInfo
    {
        /// The record header's flag that says the INFO has a result script.
        static constexpr std::uint32_t sFlagHasResultScript = 0x2000;

        ESM::FormId mId; // from the header
        std::uint32_t mFlags; // from the header, see enum type RecordFlag for details

        std::string mEditorId; // FIXME: no such record for INFO, but keep here to avoid extra work for now

        /// Where the record starts in its file. A topic says its INFOs in the
        /// order of its child group, which is file order; the store is keyed
        /// by FormId and does not keep it.
        std::size_t mFileOffset = 0;

        /// The DIAL whose child group holds this INFO; empty when it was read
        /// outside one.
        ESM::FormId mTopic;
        ESM::FormId mQuest;
        ESM::FormId mSound; // unused?
        /// PNAM: the INFO this one comes after. None in FalloutNV.esm, whose
        /// INFOs are in the order of the topic's group.
        ESM::FormId mPrevious;

        std::vector<DialogResponse> mResponses;

        std::uint8_t mDialType = 0; // DialType
        std::uint8_t mNextSpeaker = 0;
        std::uint16_t mInfoFlags = 0; // see above enum

        /// Every CTDA, in record order (TES4, FO3 and FONV).
        std::vector<Condition> mConditions;
        TargetCondition mTargetCondition; // TES5 only
        ESM::FormId mParam3; // TES5 only

        /// TCLT: the topics the player is offered next (FO3/FONV "choices").
        std::vector<ESM::FormId> mChoices;
        /// TCLF: the topics this INFO answers only after.
        std::vector<ESM::FormId> mLinkFrom;
        /// TCFU: INFOs said straight after this one.
        std::vector<ESM::FormId> mFollowUps;
        /// NAME: topics the player learns when this INFO is said.
        std::vector<ESM::FormId> mAddTopics;
        /// ANAM: the actor whose voice says the lines.
        ESM::FormId mSpeaker;
        /// RNAM: what the player says to get this INFO; empty means the
        /// topic's name.
        std::string mPrompt;
        /// KNAM: the actor value (AVIF) or perk (PERK) a check shows.
        ESM::FormId mSkillOrPerk;
        /// DNAM: the speech challenge's difficulty, 0 none to 5 very hard.
        std::uint32_t mDifficulty = 0;

        /// The begin result script, before NEXT.
        ScriptDefinition mScript;
        /// The end result script, after NEXT (FO3/FONV).
        ScriptDefinition mEndScript;

        bool hasFlag(InfoFlag flag) const { return (mInfoFlags & flag) != 0; }

        void load(ESM4::Reader& reader);
        // void save(ESM4::Writer& writer) const;

        // void blank();
        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_INFO4;
    };
}

#endif // ESM4_INFO_H
