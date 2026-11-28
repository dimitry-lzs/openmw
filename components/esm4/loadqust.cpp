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
#include "loadqust.hpp"

#include <cstring>
#include <optional>
#include <stdexcept>

#include <components/debug/debuglog.hpp>

#include "reader.hpp"
//#include "writer.hpp"

namespace
{
    /// \return was a condition read into \a out?
    bool readCondition(ESM4::Reader& reader, ESM4::TargetCondition& out)
    {
        const std::uint32_t size = reader.subRecordHeader().dataSize;
        if (size == 24) // TES4
        {
            reader.get(&out, 24);
            out.reference = 0; // unused in TES4 but keep it clean
            return true;
        }
        if (size == sizeof(ESM4::TargetCondition)) // FO3/FONV
        {
            reader.get(out);
            if (out.reference)
                reader.adjustFormId(out.reference);
            return true;
        }
        // One record with size 20 (EDID GenericSupMutBehemoth), and anything
        // truncated: reading it would run into the next subrecord.
        reader.skipSubRecordData();
        return false;
    }

    /// Reads a fixed-size subrecord, or skips one of the wrong size so the
    /// stream stays in step. \return was it read?
    template <class T>
    bool readExactly(ESM4::Reader& reader, T& value, const char* what)
    {
        if (reader.subRecordHeader().dataSize < sizeof(T))
        {
            Log(Debug::Warning) << "ESM4 quest " << what << " is " << reader.subRecordHeader().dataSize
                                << " bytes, expected " << sizeof(T) << "; ignoring it";
            reader.skipSubRecordData();
            return false;
        }
        reader.get(value);
        reader.skipSubRecordData(reader.subRecordHeader().dataSize - sizeof(T));
        return true;
    }
}

const ESM4::QuestStage* ESM4::Quest::findStage(int index) const
{
    for (const QuestStage& stage : mStages)
        if (stage.mIndex == index)
            return &stage;
    return nullptr;
}

const ESM4::QuestObjective* ESM4::Quest::findObjective(int index) const
{
    for (const QuestObjective& objective : mObjectives)
        if (objective.mIndex == index)
            return &objective;
    return nullptr;
}

void ESM4::Quest::load(ESM4::Reader& reader)
{
    mId = reader.getFormIdFromHeader();
    mFlags = reader.hdr().record.flags;

    // The stage and objective lists are flat in the file: INDX opens a stage,
    // QSDT a log entry inside it, and everything up to the next of those (log
    // text, conditions, the result script, the next quest) belongs to the log
    // entry opened last. QOBJ opens an objective, NNAM is its text, QSTA one
    // of its targets, and a CTDA after a QSTA is that target's. A CTDA before
    // any stage or objective is the quest's own. Indices into the vectors, not
    // pointers: the vectors grow while the record is read.
    std::optional<std::size_t> stage;
    std::optional<std::size_t> entry;
    std::optional<std::size_t> objective;
    std::optional<std::size_t> target;
    bool pastQuestConditions = false;

    auto currentEntry = [&]() -> QuestLogEntry* {
        if (!stage || !entry)
            return nullptr;
        return &mStages[*stage].mLogEntries[*entry];
    };
    auto currentTarget = [&]() -> QuestTarget* {
        if (!objective || !target)
            return nullptr;
        return &mObjectives[*objective].mTargets[*target];
    };

    while (reader.getSubRecordHeader())
    {
        const ESM4::SubRecordHeader& subHdr = reader.subRecordHeader();
        if (isScriptSubRecord(subHdr.typeId))
        {
            // A quest's own script is its SCRI; every embedded script in a
            // QUST is a log entry's result script.
            if (QuestLogEntry* logEntry = currentEntry())
                logEntry->mScript.loadSubRecord(reader, subHdr.typeId);
            else
            {
                Log(Debug::Warning) << "ESM4 quest " << mEditorId << ": script subrecord "
                                    << ESM::printName(subHdr.typeId) << " outside a log entry; ignoring it";
                reader.skipSubRecordData();
            }
            continue;
        }

        switch (subHdr.typeId)
        {
            case ESM::fourCC("EDID"):
                reader.getZString(mEditorId);
                break;
            case ESM::fourCC("FULL"):
                reader.getZString(mQuestName);
                break;
            case ESM::fourCC("ICON"):
                reader.getZString(mFileName);
                break; // TES4 (none in FO3/FONV)
            case ESM::fourCC("DATA"):
            {
                if (subHdr.dataSize == 2) // TES4
                {
                    reader.get(&mData, 2);
                    mData.questDelay = 0.f; // unused in TES4 but keep it clean
                }
                else if (subHdr.dataSize == sizeof(mData))
                    reader.get(mData); // FO3
                else
                {
                    Log(Debug::Warning) << "ESM4 quest " << mEditorId << ": DATA is " << subHdr.dataSize
                                        << " bytes; ignoring it";
                    reader.skipSubRecordData();
                }
                break;
            }
            case ESM::fourCC("SCRI"):
                reader.getFormId(mQuestScript);
                break;
            case ESM::fourCC("CTDA"):
            {
                TargetCondition cond;
                if (!readCondition(reader, cond))
                    break;
                if (QuestLogEntry* logEntry = currentEntry())
                    logEntry->mConditions.push_back(cond);
                else if (QuestTarget* questTarget = currentTarget())
                    questTarget->mConditions.push_back(cond);
                else if (!pastQuestConditions)
                    mTargetConditions.push_back(cond);
                else
                    Log(Debug::Warning) << "ESM4 quest " << mEditorId
                                        << ": condition with no log entry or target before it; ignoring it";
                break;
            }
            case ESM::fourCC("INDX"):
            {
                pastQuestConditions = true;
                std::int16_t index = 0;
                if (!readExactly(reader, index, "stage index"))
                    break;
                mStages.push_back(QuestStage{ index, {} });
                stage = mStages.size() - 1;
                entry.reset();
                objective.reset();
                target.reset();
                break;
            }
            case ESM::fourCC("QSDT"):
            {
                std::uint8_t flags = 0;
                if (!readExactly(reader, flags, "log entry"))
                    break;
                if (!stage)
                {
                    Log(Debug::Warning) << "ESM4 quest " << mEditorId << ": log entry before any stage; ignoring it";
                    entry.reset();
                    break;
                }
                QuestLogEntry& logEntry = mStages[*stage].mLogEntries.emplace_back();
                logEntry.mFlags = flags;
                entry = mStages[*stage].mLogEntries.size() - 1;
                break;
            }
            case ESM::fourCC("CNAM"):
                if (QuestLogEntry* logEntry = currentEntry())
                {
                    // An empty CNAM is still a journal line; reading a string
                    // of no bytes would underflow its length.
                    if (subHdr.dataSize != 0)
                        reader.getZString(logEntry->mLogText);
                    logEntry->mHasLogText = true;
                }
                else
                    reader.skipSubRecordData();
                break;
            case ESM::fourCC("NAM0"):
                if (QuestLogEntry* logEntry = currentEntry(); logEntry != nullptr && subHdr.dataSize == 4)
                    reader.getFormId(logEntry->mNextQuest);
                else
                    reader.skipSubRecordData();
                break;
            case ESM::fourCC("QOBJ"):
            {
                pastQuestConditions = true;
                std::int32_t index = 0;
                if (!readExactly(reader, index, "objective index"))
                    break;
                QuestObjective& added = mObjectives.emplace_back();
                added.mIndex = index;
                objective = mObjectives.size() - 1;
                stage.reset();
                entry.reset();
                target.reset();
                break;
            }
            case ESM::fourCC("NNAM"):
                if (objective && !target && subHdr.dataSize != 0)
                    reader.getZString(mObjectives[*objective].mDisplayText);
                else
                    reader.skipSubRecordData();
                break;
            case ESM::fourCC("QSTA"):
            {
                pastQuestConditions = true;
                struct
                {
                    std::uint32_t mReference;
                    std::uint8_t mFlags;
                } data{};
                if (subHdr.dataSize < 5)
                {
                    Log(Debug::Warning) << "ESM4 quest " << mEditorId << ": target is " << subHdr.dataSize
                                        << " bytes; ignoring it";
                    reader.skipSubRecordData();
                    break;
                }
                reader.get(data.mReference);
                reader.get(data.mFlags);
                reader.skipSubRecordData(subHdr.dataSize - 5);
                // A target with no objective before it gets one, as the game's
                // own loader does.
                if (!objective)
                {
                    mObjectives.emplace_back();
                    objective = mObjectives.size() - 1;
                }
                QuestTarget& added = mObjectives[*objective].mTargets.emplace_back();
                added.mReference = ESM::FormId::fromUint32(data.mReference);
                reader.adjustFormId(added.mReference);
                added.mFlags = data.mFlags;
                target = mObjectives[*objective].mTargets.size() - 1;
                stage.reset();
                entry.reset();
                break;
            }
            case ESM::fourCC("ANAM"): // TES5
            case ESM::fourCC("DNAM"): // TES5
            case ESM::fourCC("ENAM"): // TES5
            case ESM::fourCC("FNAM"): // TES5
            case ESM::fourCC("NEXT"): // TES5
            case ESM::fourCC("ALCA"): // TES5
            case ESM::fourCC("ALCL"): // TES5
            case ESM::fourCC("ALCO"): // TES5
            case ESM::fourCC("ALDN"): // TES5
            case ESM::fourCC("ALEA"): // TES5
            case ESM::fourCC("ALED"): // TES5
            case ESM::fourCC("ALEQ"): // TES5
            case ESM::fourCC("ALFA"): // TES5
            case ESM::fourCC("ALFC"): // TES5
            case ESM::fourCC("ALFD"): // TES5
            case ESM::fourCC("ALFE"): // TES5
            case ESM::fourCC("ALFI"): // TES5
            case ESM::fourCC("ALFL"): // TES5
            case ESM::fourCC("ALFR"): // TES5
            case ESM::fourCC("ALID"): // TES5
            case ESM::fourCC("ALLS"): // TES5
            case ESM::fourCC("ALNA"): // TES5
            case ESM::fourCC("ALNT"): // TES5
            case ESM::fourCC("ALPC"): // TES5
            case ESM::fourCC("ALRT"): // TES5
            case ESM::fourCC("ALSP"): // TES5
            case ESM::fourCC("ALST"): // TES5
            case ESM::fourCC("ALUA"): // TES5
            case ESM::fourCC("CIS1"): // TES5
            case ESM::fourCC("CIS2"): // TES5
            case ESM::fourCC("CNTO"): // TES5
            case ESM::fourCC("COCT"): // TES5
            case ESM::fourCC("ECOR"): // TES5
            case ESM::fourCC("FLTR"): // TES5
            case ESM::fourCC("KNAM"): // TES5
            case ESM::fourCC("KSIZ"): // TES5
            case ESM::fourCC("KWDA"): // TES5
            case ESM::fourCC("QNAM"): // TES5
            case ESM::fourCC("QTGL"): // TES5
            case ESM::fourCC("SPOR"): // TES5
            case ESM::fourCC("VMAD"): // TES5
            case ESM::fourCC("VTCK"): // TES5
            case ESM::fourCC("ALCC"): // FO4
            case ESM::fourCC("ALCS"): // FO4
            case ESM::fourCC("ALDI"): // FO4
            case ESM::fourCC("ALFV"): // FO4
            case ESM::fourCC("ALLA"): // FO4
            case ESM::fourCC("ALMI"): // FO4
            case ESM::fourCC("GNAM"): // FO4
            case ESM::fourCC("GWOR"): // FO4
            case ESM::fourCC("LNAM"): // FO4
            case ESM::fourCC("NAM2"): // FO4
            case ESM::fourCC("OCOR"): // FO4
            case ESM::fourCC("SNAM"): // FO4
            case ESM::fourCC("XNAM"): // FO4
                reader.skipSubRecordData();
                break;
            default:
                throw std::runtime_error("ESM4::QUST::load - Unknown subrecord " + ESM::printName(subHdr.typeId));
        }
    }
    // if (mEditorId == "DAConversations")
    // std::cout << mEditorId << std::endl;
}

// void ESM4::Quest::save(ESM4::Writer& writer) const
//{
// }

// void ESM4::Quest::blank()
//{
// }
