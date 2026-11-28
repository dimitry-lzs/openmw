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
#include "loadinfo.hpp"

#include <cstring>
#include <stdexcept>

#include <components/debug/debuglog.hpp>
#include <components/esm/refid.hpp>

#include "grouptype.hpp"
#include "reader.hpp"
//#include "writer.hpp"

namespace
{
    /// A FormId subrecord. A wrong size is skipped rather than read into the
    /// next subrecord; a zero FormId stays empty, because adjusting it to the
    /// load order would invent a reference into file 0.
    bool readFormId(ESM4::Reader& reader, ESM::FormId& out)
    {
        if (reader.subRecordHeader().dataSize != sizeof(std::uint32_t))
        {
            reader.skipSubRecordData();
            return false;
        }
        std::uint32_t raw = 0;
        reader.get(raw);
        out = {};
        if (raw == 0)
            return true;
        out = ESM::FormId::fromUint32(raw);
        reader.adjustFormId(out);
        return true;
    }

    void appendFormId(ESM4::Reader& reader, std::vector<ESM::FormId>& list)
    {
        ESM::FormId id;
        if (readFormId(reader, id) && !id.isZeroOrUnset())
            list.push_back(id);
    }

    void readResponseData(ESM4::Reader& reader, ESM4::DialogResponse& response)
    {
        // TES4 16 bytes, FO3 20 or 24, FONV 24 (all 29,674 lines of FalloutNV.esm):
        // emotion, emotion value, 4 unused, the line's number and 3 unused,
        // then the sound and a flag byte.
        const std::uint16_t size = reader.subRecordHeader().dataSize;
        if (size < 16)
        {
            reader.skipSubRecordData();
            return;
        }
        std::uint32_t unused = 0;
        std::uint32_t number = 0;
        reader.get(response.mEmotion);
        reader.get(response.mEmotionValue);
        reader.get(unused);
        reader.get(number);
        response.mNumber = static_cast<std::uint8_t>(number & 0xff);
        std::uint16_t read = 16;
        if (size >= 20)
        {
            std::uint32_t sound = 0;
            reader.get(sound);
            read += 4;
            if (sound != 0)
            {
                response.mSound = ESM::FormId::fromUint32(sound);
                reader.adjustFormId(response.mSound);
            }
        }
        if (size >= 24)
        {
            std::uint32_t flags = 0;
            reader.get(flags);
            read += 4;
            response.mUseEmotionAnimation = (flags & 0x1) != 0;
        }
        if (size > read)
            reader.skipSubRecordData(size - read);
    }
}

void ESM4::DialogInfo::load(ESM4::Reader& reader)
{
    mId = reader.getFormIdFromHeader();
    mFlags = reader.hdr().record.flags;
    mFileOffset = reader.getFileOffset();

    mEditorId = ESM::RefId(mId).serializeText(); // FIXME: quick workaround to use existing code

    // An INFO sits in the child group of its topic, whose label is the DIAL's
    // FormId (already adjusted to the load order when the group was entered).
    if (reader.groupDepth() > 0 && reader.grp().type == ESM4::Grp_TopicChild)
        mTopic = ESM::FormId::fromUint32(reader.grp().label.value);

    // NEXT ends the begin result script; what follows is the end one.
    bool afterNext = false;

    while (reader.getSubRecordHeader())
    {
        const ESM4::SubRecordHeader& subHdr = reader.subRecordHeader();
        if ((afterNext ? mEndScript : mScript).loadSubRecord(reader, subHdr.typeId))
            continue;

        switch (subHdr.typeId)
        {
            case ESM::fourCC("QSTI"):
                readFormId(reader, mQuest);
                break;
            case ESM::fourCC("SNDD"):
                readFormId(reader, mSound);
                break; // FO3 (not used in FONV?)
            case ESM::fourCC("PNAM"):
                readFormId(reader, mPrevious);
                break;
            case ESM::fourCC("TRDT"):
                readResponseData(reader, mResponses.emplace_back());
                break;
            // The parts of a line belong to the TRDT read last; the game drops
            // them when there is none.
            case ESM::fourCC("NAM1"):
                if (mResponses.empty())
                    reader.skipSubRecordData();
                else
                    reader.getLocalizedString(mResponses.back().mText);
                break;
            case ESM::fourCC("NAM2"):
                if (mResponses.empty())
                    reader.skipSubRecordData();
                else
                    reader.getZString(mResponses.back().mNotes);
                break;
            case ESM::fourCC("NAM3"):
                if (mResponses.empty())
                    reader.skipSubRecordData();
                else
                    reader.getZString(mResponses.back().mEdits);
                break;
            case ESM::fourCC("SNAM"): // FO3/FONV speaker idle; TES5 something else
                if (mResponses.empty() || subHdr.dataSize != 4)
                    reader.skipSubRecordData();
                else
                    readFormId(reader, mResponses.back().mSpeakerIdle);
                break;
            case ESM::fourCC("LNAM"):
                if (mResponses.empty() || subHdr.dataSize != 4)
                    reader.skipSubRecordData();
                else
                    readFormId(reader, mResponses.back().mListenerIdle);
                break;
            case ESM::fourCC("CTDA"):
            {
                if (subHdr.dataSize <= 28) // TES4, FO3, FONV
                {
                    Condition condition;
                    if (condition.load(reader))
                        mConditions.push_back(condition);
                }
                else // TES5
                {
                    reader.get(&mTargetCondition, 20);
                    if (subHdr.dataSize == 36)
                        reader.getFormId(mParam3);
                    reader.get(mTargetCondition.runOn);
                    reader.get(mTargetCondition.reference);
                    if (mTargetCondition.reference)
                        reader.adjustFormId(mTargetCondition.reference);
                    reader.skipSubRecordData(4); // unknown
                }

                break;
            }
            case ESM::fourCC("NEXT"): // FO3/FONV marker for next script header
            {
                afterNext = true;
                if (subHdr.dataSize != 0)
                    reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("DATA"): // always 3 for TES4 ?
            {
                if (subHdr.dataSize == 4) // FO3/FONV: type, next speaker, two flag bytes
                {
                    reader.get(mDialType);
                    reader.get(mNextSpeaker);
                    reader.get(mInfoFlags);
                }
                else
                    reader.skipSubRecordData(); // FIXME
                break;
            }
            case ESM::fourCC("NAME"): // FormId add topic
                appendFormId(reader, mAddTopics);
                break;
            case ESM::fourCC("TCLT"):
                appendFormId(reader, mChoices);
                break;
            case ESM::fourCC("TCLF"):
                appendFormId(reader, mLinkFrom);
                break;
            case ESM::fourCC("TCFU"):
                appendFormId(reader, mFollowUps);
                break;
            case ESM::fourCC("ANAM"): // FO3/FONV speaker
                readFormId(reader, mSpeaker);
                break;
            case ESM::fourCC("KNAM"): // FO3/FONV actor value or perk
                readFormId(reader, mSkillOrPerk);
                break;
            case ESM::fourCC("DNAM"): // FO3/FONV speech challenge
                if (subHdr.dataSize == 4)
                    reader.get(mDifficulty);
                else
                    reader.skipSubRecordData();
                break;
            case ESM::fourCC("RNAM"): // FO3/FONV prompt; TES5 something else
                reader.getZString(mPrompt);
                break;
            case ESM::fourCC("CTDT"): // older version of CTDA? 20 bytes
            case ESM::fourCC("SCHD"): // 28 bytes
            case ESM::fourCC("TPIC"): // TES4 DLC
            case ESM::fourCC("TIFC"): // TES5
            case ESM::fourCC("TWAT"): // TES5
            case ESM::fourCC("CIS1"): // TES5
            case ESM::fourCC("CIS2"): // TES5
            case ESM::fourCC("CNAM"): // TES5
            case ESM::fourCC("ENAM"): // TES5
            case ESM::fourCC("EDID"): // TES5
            case ESM::fourCC("VMAD"): // TES5
            case ESM::fourCC("BNAM"): // TES5
            case ESM::fourCC("ONAM"): // TES5
            case ESM::fourCC("QNAM"): // TES5 for mScript
            case ESM::fourCC("ALFA"): // FO4
            case ESM::fourCC("GNAM"): // FO4
            case ESM::fourCC("GREE"): // FO4
            case ESM::fourCC("INAM"): // FO4
            case ESM::fourCC("INCC"): // FO4
            case ESM::fourCC("INTV"): // FO4
            case ESM::fourCC("IOVR"): // FO4
            case ESM::fourCC("MODQ"): // FO4
            case ESM::fourCC("NAM0"): // FO4
            case ESM::fourCC("NAM4"): // FO4
            case ESM::fourCC("NAM9"): // FO4
            case ESM::fourCC("SRAF"): // FO4
            case ESM::fourCC("TIQS"): // FO4
            case ESM::fourCC("TNAM"): // FO4
            case ESM::fourCC("TRDA"): // FO4
            case ESM::fourCC("TSCE"): // FO4
            case ESM::fourCC("WZMD"): // FO4
                reader.skipSubRecordData();
                break;
            default:
                throw std::runtime_error("ESM4::INFO::load - Unknown subrecord " + ESM::printName(subHdr.typeId));
        }
    }
}

// void ESM4::DialogInfo::save(ESM4::Writer& writer) const
//{
// }

// void ESM4::DialogInfo::blank()
//{
// }
