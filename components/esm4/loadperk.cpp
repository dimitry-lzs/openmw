#include "loadperk.hpp"

#include <algorithm>
#include <cstring>
#include <optional>

#include "reader.hpp"

namespace ESM4
{
    namespace
    {
        /// The game's order of a perk's entries: rank first, then priority
        /// (highest first), then the entry's type.
        int compareEntries(const PerkEntry& a, const PerkEntry& b)
        {
            if (a.mRank != b.mRank)
                return a.mRank < b.mRank ? -1 : 1;
            if (a.mPriority != b.mPriority)
                return a.mPriority > b.mPriority ? -1 : 1;
            if (a.mType != b.mType)
                return a.mType < b.mType ? -1 : 1;
            return 0;
        }

        std::vector<std::uint8_t> readBytes(Reader& reader)
        {
            const std::size_t size = reader.subRecordHeader().dataSize;
            std::vector<std::uint8_t> data(size);
            if (size > 0)
                reader.get(data.data(), size);
            return data;
        }

        template <class T>
        T readAt(const std::vector<std::uint8_t>& data, std::size_t offset)
        {
            T value{};
            std::memcpy(&value, data.data() + offset, sizeof(T));
            return value;
        }

        ESM::FormId formIdAt(Reader& reader, const std::vector<std::uint8_t>& data, std::size_t offset)
        {
            ESM::FormId id = ESM::FormId::fromUint32(readAt<std::uint32_t>(data, offset));
            reader.adjustFormId(id);
            return id;
        }
    }

    void insertPerkEntry(std::vector<PerkEntry>& entries, PerkEntry entry)
    {
        const auto at = std::find_if(
            entries.begin(), entries.end(), [&](const PerkEntry& other) { return compareEntries(entry, other) <= 0; });
        entries.insert(at, std::move(entry));
    }

    void Perk::load(ESM4::Reader& reader)
    {
        mId = reader.getFormIdFromHeader();
        mFlags = reader.hdr().record.flags;

        // The entry being read, between its PRKE and its PRKF, and the tab
        // (PRKC) its next CTDA belong to.
        std::optional<PerkEntry> entry;
        std::size_t tab = 0;
        // An entry point's function data is read only once EPFT has said
        // which kind it is.
        bool haveDataType = false;

        auto finishEntry = [&] {
            if (entry)
                insertPerkEntry(mEntries, std::move(*entry));
            entry.reset();
        };
        auto fail = [&] {
            // The game stops reading the record here; so do we, but the rest of
            // the subrecords still have to be consumed.
            mLoadFailed = true;
            entry.reset();
        };

        while (reader.getSubRecordHeader())
        {
            const std::uint32_t type = reader.subRecordHeader().typeId;
            const std::size_t size = reader.subRecordHeader().dataSize;
            if (mLoadFailed)
            {
                reader.skipSubRecordData();
                continue;
            }

            if (!entry)
            {
                switch (type)
                {
                    case ESM::fourCC("EDID"):
                        reader.getZString(mEditorId);
                        break;
                    case ESM::fourCC("FULL"):
                        reader.getLocalizedString(mFullName);
                        break;
                    case ESM::fourCC("DESC"):
                        reader.getLocalizedString(mDescription);
                        break;
                    case ESM::fourCC("ICON"):
                        reader.getZString(mIcon);
                        break;
                    case ESM::fourCC("CTDA"):
                    {
                        Condition condition;
                        if (condition.load(reader))
                            mConditions.push_back(condition);
                        break;
                    }
                    case ESM::fourCC("DATA"):
                    {
                        const std::vector<std::uint8_t> data = readBytes(reader);
                        if (size != 3 && size != 4 && size != 5)
                        {
                            fail();
                            break;
                        }
                        mTrait = data[0] != 0;
                        mLevel = data[1];
                        mRanks = data[2];
                        if (size >= 4)
                            mPlayable = data[3] != 0;
                        if (size == 5)
                            mHidden = data[4] != 0;
                        break;
                    }
                    case ESM::fourCC("PRKE"):
                    {
                        const std::vector<std::uint8_t> data = readBytes(reader);
                        if (size != 3 || data[0] > static_cast<std::uint8_t>(PerkEntry::Type::EntryPoint))
                        {
                            fail();
                            break;
                        }
                        entry.emplace();
                        entry->mType = static_cast<PerkEntry::Type>(data[0]);
                        entry->mRank = data[1];
                        entry->mPriority = data[2];
                        tab = 0;
                        haveDataType = false;
                        break;
                    }
                    default:
                        reader.skipSubRecordData();
                        break;
                }
                continue;
            }

            // Inside an entry.
            switch (type)
            {
                case ESM::fourCC("PRKF"):
                    reader.skipSubRecordData();
                    finishEntry();
                    break;
                case ESM::fourCC("DATA"):
                {
                    const std::vector<std::uint8_t> data = readBytes(reader);
                    switch (entry->mType)
                    {
                        case PerkEntry::Type::Quest:
                            if (size != 8)
                            {
                                fail();
                                break;
                            }
                            entry->mQuest = formIdAt(reader, data, 0);
                            entry->mStage = data[4];
                            break;
                        case PerkEntry::Type::Ability:
                            if (size != 4)
                            {
                                fail();
                                break;
                            }
                            entry->mAbility = formIdAt(reader, data, 0);
                            break;
                        case PerkEntry::Type::EntryPoint:
                            if (size != 3)
                            {
                                fail();
                                break;
                            }
                            entry->mEntryPoint = data[0];
                            entry->mFunction = data[1];
                            entry->mTabs.assign(data[2], {});
                            break;
                    }
                    break;
                }
                case ESM::fourCC("PRKC"):
                {
                    const std::vector<std::uint8_t> data = readBytes(reader);
                    if (!data.empty())
                        tab = data[0];
                    break;
                }
                case ESM::fourCC("CTDA"):
                {
                    Condition condition;
                    const bool loaded = condition.load(reader);
                    if (entry->mType != PerkEntry::Type::EntryPoint || entry->mTabs.empty())
                    {
                        // The game refuses a tab condition before the entry's DATA.
                        fail();
                        break;
                    }
                    // A tab past the entry's count is not one the game could
                    // read either (it would write outside its tab array): such
                    // an item is dropped.
                    if (loaded && tab < entry->mTabs.size())
                        entry->mTabs[tab].push_back(condition);
                    break;
                }
                case ESM::fourCC("EPFT"):
                {
                    const std::vector<std::uint8_t> data = readBytes(reader);
                    if (size != 1 || data[0] < 1 || data[0] > 4)
                    {
                        fail();
                        break;
                    }
                    entry->mDataType = static_cast<PerkEntry::DataType>(data[0]);
                    haveDataType = true;
                    break;
                }
                case ESM::fourCC("EPFD"):
                {
                    const std::vector<std::uint8_t> data = readBytes(reader);
                    if (!haveDataType)
                    {
                        fail();
                        break;
                    }
                    switch (entry->mDataType)
                    {
                        case PerkEntry::DataType::OneValue:
                            if (size != 4)
                            {
                                fail();
                                break;
                            }
                            entry->mValue1 = readAt<float>(data, 0);
                            break;
                        case PerkEntry::DataType::TwoValues:
                            if (size != 8)
                            {
                                fail();
                                break;
                            }
                            entry->mValue1 = readAt<float>(data, 0);
                            entry->mValue2 = readAt<float>(data, 4);
                            break;
                        case PerkEntry::DataType::LeveledList:
                            if (size != 4)
                            {
                                fail();
                                break;
                            }
                            entry->mLeveledList = formIdAt(reader, data, 0);
                            break;
                        default:
                            break;
                    }
                    break;
                }
                case ESM::fourCC("EPF2"):
                    if (!haveDataType)
                    {
                        reader.skipSubRecordData();
                        fail();
                        break;
                    }
                    reader.getZString(entry->mChoiceLabel);
                    break;
                case ESM::fourCC("EPF3"):
                {
                    const std::vector<std::uint8_t> data = readBytes(reader);
                    if (!haveDataType)
                    {
                        fail();
                        break;
                    }
                    if (size >= 2)
                        entry->mChoiceFlags = readAt<std::uint16_t>(data, 0);
                    break;
                }
                default:
                    if (isScriptSubRecord(type))
                    {
                        if (!haveDataType)
                        {
                            reader.skipSubRecordData();
                            fail();
                            break;
                        }
                        entry->mScript.loadSubRecord(reader, type);
                        break;
                    }
                    reader.skipSubRecordData();
                    break;
            }
        }
        // A record that ends inside an entry keeps it: the game's loop ends
        // at the end of the chunks too.
        finishEntry();
    }
}
