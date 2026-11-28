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
#include "loadpack.hpp"

#include <cstring>
#include <stdexcept>

#include "reader.hpp"
//#include "writer.hpp"

namespace
{
    // The subrecords that follow POBA, POEA or POCA belong to that action
    // until the next marker: the idle (INAM), the result script and the topic
    // (TNAM). TESPackage::Load in the reference project reads each marker and
    // hands the action its following subrecords the same way.
    ESM4::AIPackage::Action* currentAction(ESM4::AIPackage& package, std::uint32_t marker)
    {
        switch (marker)
        {
            case ESM::fourCC("POBA"):
                return &package.mOnBegin;
            case ESM::fourCC("POEA"):
                return &package.mOnEnd;
            case ESM::fourCC("POCA"):
                return &package.mOnChange;
        }
        return nullptr;
    }

    void readLocation(ESM4::Reader& reader, const ESM4::SubRecordHeader& subHdr, ESM4::AIPackage::PLDT& location)
    {
        if (subHdr.dataSize != sizeof(location))
        {
            reader.skipSubRecordData();
            return;
        }
        reader.get(location);
        // An object-type location names a kind of object, not a record.
        // Current location, editor location and the linked reference name
        // none; their word is whatever the editor left there.
        if (location.type == ESM4::AIPackage::Location_NearReference
            || location.type == ESM4::AIPackage::Location_InCell
            || location.type == ESM4::AIPackage::Location_ObjectId)
            reader.adjustFormId(location.location);
    }

    void readTarget(
        ESM4::Reader& reader, const ESM4::SubRecordHeader& subHdr, ESM4::AIPackage::PTDT& target, float* value)
    {
        // TES4 stores 12 bytes; FO3/FNV 16, the last a float.
        if (subHdr.dataSize != sizeof(target) && subHdr.dataSize != sizeof(target) + 4)
        {
            reader.skipSubRecordData();
            return;
        }
        reader.get(target);
        if (subHdr.dataSize == sizeof(target) + 4)
        {
            float extra = 0.f;
            reader.get(extra);
            if (value != nullptr)
                *value = extra;
        }
        // An object-type target names a kind of object, not a record.
        if (target.type == ESM4::AIPackage::Target_Reference || target.type == ESM4::AIPackage::Target_ObjectId)
            reader.adjustFormId(target.target);
    }
}

void ESM4::AIPackage::load(ESM4::Reader& reader)
{
    mId = reader.getFormIdFromHeader();
    mFlags = reader.hdr().record.flags;

    std::uint32_t actionMarker = 0;

    while (reader.getSubRecordHeader())
    {
        const ESM4::SubRecordHeader& subHdr = reader.subRecordHeader();
        Action* action = currentAction(*this, actionMarker);
        switch (subHdr.typeId)
        {
            case ESM::fourCC("EDID"):
                reader.getZString(mEditorId);
                break;
            case ESM::fourCC("PKDT"):
            {
                if (subHdr.dataSize == 12) // FO3/FNV: flags u4, type u1, pad u1, fallout
                { // behavior flags u2, type-specific flags u2, pad u2
                    reader.get(mData.flags);
                    std::uint8_t type = 0;
                    reader.get(type);
                    mData.type = type;
                    reader.skipSubRecordData(1); // uninitialized pad
                    reader.get(mFalloutBehaviorFlags);
                    reader.get(mTypeSpecificFlags);
                    reader.skipSubRecordData(2); // uninitialized pad (0xCD fill observed)
                }
                else if (subHdr.dataSize == sizeof(PKDT))
                {
                    // TES4, and a handful of FNV records saved in the old
                    // layout: flags u4, type u1, then three pad bytes (0xCD
                    // fill observed in FalloutNV.esm). Only the low byte is
                    // the type.
                    reader.get(mData.flags);
                    std::uint8_t type = 0;
                    reader.get(type);
                    mData.type = type;
                    reader.skipSubRecordData(3);
                }
                else if (subHdr.dataSize == 4)
                {
                    reader.get(mData.flags);
                    mData.type = 0; // FIXME
                }
                else
                    reader.skipSubRecordData();

                break;
            }
            case ESM::fourCC("PSDT"):
            {
                if (subHdr.dataSize != sizeof(mSchedule))
                    reader.skipSubRecordData(); // FIXME:
                else
                {
                    reader.get(mSchedule);
                    mHasSchedule = true;
                }

                break;
            }
            case ESM::fourCC("PLDT"):
                readLocation(reader, subHdr, mLocation);
                break;
            case ESM::fourCC("PLD2"):
                readLocation(reader, subHdr, mLocation2);
                break;
            case ESM::fourCC("PTDT"):
                readTarget(reader, subHdr, mTarget, &mTargetValue);
                break;
            case ESM::fourCC("PTD2"):
                readTarget(reader, subHdr, mTarget2, nullptr);
                break;
            case ESM::fourCC("CTDA"):
            {
                Condition condition;
                if (condition.load(reader))
                    mConditions.push_back(condition);

                break;
            }
            case ESM::fourCC("CNAM"):
            {
                if (subHdr.dataSize == 4)
                    reader.getFormId(mCombatStyle);
                else
                    reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("PKPT"):
            {
                if (subHdr.dataSize == 2)
                    reader.get(mPatrolFlags);
                else if (subHdr.dataSize == 1)
                {
                    std::uint8_t flags = 0;
                    reader.get(flags);
                    mPatrolFlags = flags;
                }
                else
                    reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("PKFD"):
            case ESM::fourCC("PKE2"):
            {
                std::int32_t& value = subHdr.typeId == ESM::fourCC("PKFD") ? mFollowValue : mEscortDistance;
                if (subHdr.dataSize == 4)
                    reader.get(value);
                else
                    reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("PKDD"):
            {
                if (subHdr.dataSize == sizeof(mDialogueData))
                {
                    reader.get(mDialogueData);
                    mHasDialogueData = true;
                }
                else
                    reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("IDLF"):
            {
                if (subHdr.dataSize == 1)
                    reader.get(mIdleFlags);
                else
                    reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("IDLT"):
            {
                if (subHdr.dataSize == 4)
                    reader.get(mIdleTimer);
                else
                    reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("IDLA"):
            {
                for (std::uint32_t read = 0; read + 4 <= subHdr.dataSize; read += 4)
                {
                    ESM::FormId idle;
                    reader.getFormId(idle);
                    mIdles.push_back(idle);
                }
                if (subHdr.dataSize % 4 != 0)
                    reader.skipSubRecordData(subHdr.dataSize % 4);
                break;
            }
            case ESM::fourCC("POBA"):
            case ESM::fourCC("POEA"):
            case ESM::fourCC("POCA"):
            {
                actionMarker = subHdr.typeId;
                currentAction(*this, actionMarker)->mPresent = true;
                reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("INAM"):
            {
                if (action != nullptr && subHdr.dataSize == 4)
                    reader.getFormId(action->mIdle);
                else
                    reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("TNAM"):
            {
                if (action != nullptr && subHdr.dataSize == 4)
                    reader.getFormId(action->mTopic);
                else
                    reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("SCTX"):
            {
                if (action != nullptr)
                    reader.getString(action->mScriptSource);
                else
                    reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("SCDA"):
            {
                if (action != nullptr)
                    action->mHasCompiledScript = subHdr.dataSize > 0;
                reader.skipSubRecordData();
                break;
            }
            case ESM::fourCC("CTDT"): // always 20 for TES4
            case ESM::fourCC("SCHR"): // FO3
            case ESM::fourCC("SCRO"): // FO3
            case ESM::fourCC("IDLC"): // FO3
            case ESM::fourCC("IDLB"): // FO3
            case ESM::fourCC("PKED"): // FO3
            case ESM::fourCC("PKAM"): // FO3
            case ESM::fourCC("PUID"): // FO3
            case ESM::fourCC("PKW3"): // FO3
            case ESM::fourCC("SLSD"): // FO3
            case ESM::fourCC("SCVR"): // FO3
            case ESM::fourCC("SCRV"): // FO3
            case ESM::fourCC("ANAM"): // TES5
            case ESM::fourCC("BNAM"): // TES5
            case ESM::fourCC("FNAM"): // TES5
            case ESM::fourCC("PNAM"): // TES5
            case ESM::fourCC("QNAM"): // TES5
            case ESM::fourCC("UNAM"): // TES5
            case ESM::fourCC("XNAM"): // TES5
            case ESM::fourCC("PDTO"): // TES5
            case ESM::fourCC("PTDA"): // TES5
            case ESM::fourCC("PFOR"): // TES5
            case ESM::fourCC("PFO2"): // TES5
            case ESM::fourCC("PRCB"): // TES5
            case ESM::fourCC("PKCU"): // TES5
            case ESM::fourCC("PKC2"): // TES5
            case ESM::fourCC("CITC"): // TES5
            case ESM::fourCC("CIS1"): // TES5
            case ESM::fourCC("CIS2"): // TES5
            case ESM::fourCC("VMAD"): // TES5
            case ESM::fourCC("TPIC"): // TES5
                reader.skipSubRecordData();
                break;
            default:
                throw std::runtime_error("ESM4::PACK::load - Unknown subrecord " + ESM::printName(subHdr.typeId));
        }
    }
}

// void ESM4::AIPackage::save(ESM4::Writer& writer) const
//{
// }

// void ESM4::AIPackage::blank()
//{
// }
