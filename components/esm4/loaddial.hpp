/*
  Copyright (C) 2020-2021 cc9cii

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
#ifndef ESM4_DIAL_H
#define ESM4_DIAL_H

#include <cstdint>
#include <string>
#include <vector>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

namespace ESM4
{
    class Reader;
    class Writer;

    /// INFC/INFX: an INFO of another topic that this topic also says, for one
    /// of its quests, and where it goes among that quest's own INFOs.
    struct DialogueInfoLink
    {
        ESM::FormId mInfo;
        /// -1, or past the end: after the quest's own INFOs.
        std::int32_t mIndex = -1;
    };

    /// One QSTI: a quest this topic has INFOs for, and the INFOs of other
    /// topics linked in for it.
    struct DialogueQuest
    {
        ESM::FormId mQuest;
        std::vector<DialogueInfoLink> mLinks;
    };

    struct Dialogue
    {
        enum Flags
        {
            Flag_Rumors = 0x01,
            /// FO3/FONV: the player knows the topic from the start.
            Flag_TopLevel = 0x02,
        };

        ESM::FormId mId; // from the header
        std::uint32_t mFlags; // from the header, see enum type RecordFlag for details

        std::string mEditorId;
        std::vector<ESM::FormId> mQuests;
        std::vector<ESM::FormId> mQuestsRemoved; // FONV only?
        /// Every QSTI in record order, with the links that follow it.
        std::vector<DialogueQuest> mQuestInfos;
        std::string mTopicName;

        /// TDUM: what a player of low intelligence says instead of the name.
        std::string mTextDumb;

        bool mDoAllBeforeRepeat = false; // TES5 only
        std::uint8_t mDialType = 0; // DialType
        std::uint8_t mDialFlags = 0; // FO3/FONV: 0x1 rumours, 0x2 top-level

        /// The game's default when PNAM is missing is 50.
        float mPriority = 50.f;

        void load(ESM4::Reader& reader);
        // void save(ESM4::Writer& writer) const;

        // void blank();
        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_DIAL4;
    };
}

#endif // ESM4_DIAL_H
