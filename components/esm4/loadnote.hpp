/*
  Copyright (C) 2019, 2020 cc9cii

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
#ifndef ESM4_NOTE_H
#define ESM4_NOTE_H

#include <cstdint>
#include <string>
#include <vector>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>
#include <components/esm/path.hpp>

namespace ESM4
{
    class Reader;
    class Writer;

    struct Note
    {
        ESM::FormId mId; // from the header
        std::uint32_t mFlags; // from the header, see enum type RecordFlag for details

        std::string mEditorId;
        std::string mFullName;
        ESM::Path mModel;
        std::string mIcon;

        float mBoundRadius;

        ESM::FormId mPickUpSound;
        ESM::FormId mDropSound;

        /// DATA: what the note holds. Which of the fields below a TNAM or
        /// SNAM fills depends on it, so the type is read first (DATA comes
        /// before them in every FNV note).
        enum class Type : std::uint8_t
        {
            Sound = 0,
            Text = 1,
            Image = 2,
            Voice = 3,
        };
        Type mType = Type::Sound;
        /// TNAM of a text note.
        std::string mText;
        /// XNAM of an image note: the texture.
        std::string mImage;
        /// SNAM of a sound note.
        ESM::FormId mSound;
        /// SNAM and TNAM of a voice note: who speaks, and the dialogue topic.
        ESM::FormId mSpeaker;
        ESM::FormId mTopic;
        /// ONAM: the quests the note belongs to.
        std::vector<ESM::FormId> mQuests;

        void load(ESM4::Reader& reader);
        // void save(ESM4::Writer& writer) const;

        // void blank();
        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_NOTE4;
    };
}

#endif // ESM4_NOTE_H
