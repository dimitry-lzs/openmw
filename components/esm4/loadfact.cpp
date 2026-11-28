#include "loadfact.hpp"

#include <components/debug/debuglog.hpp>

#include "reader.hpp"

namespace ESM4
{
    namespace
    {
        // The on-disk XNAM: faction, modifier, combat reaction.
        struct RawRelation
        {
            ESM::FormId32 mOther;
            std::int32_t mModifier;
            std::uint32_t mCombatReaction;
        };
        static_assert(sizeof(RawRelation) == 12);

        /// Skip a subrecord too short for what it should hold, and say so once
        /// per record and type: a truncated subrecord must not leave the
        /// reader inside the next one.
        bool fits(Reader& reader, std::size_t wanted, const std::string& editorId)
        {
            const SubRecordHeader& header = reader.subRecordHeader();
            if (header.dataSize >= wanted)
                return true;
            Log(Debug::Warning) << "ESM4 faction " << editorId << ": " << ESM::printName(header.typeId) << " is "
                                << header.dataSize << " bytes, expected " << wanted << "; ignoring it";
            reader.skipSubRecordData();
            return false;
        }

        void skipRest(Reader& reader, std::size_t read)
        {
            const std::uint32_t size = reader.subRecordHeader().dataSize;
            if (size > read)
                reader.skipSubRecordData(static_cast<std::uint32_t>(size - read));
        }
    }

    void Faction::load(Reader& reader)
    {
        mId = reader.getFormIdFromHeader();
        mFlags = reader.hdr().record.flags;

        // Titles and the insignia belong to the rank RNAM opened last; one
        // given before any RNAM is dropped, as the game drops it.
        auto currentRank = [this]() -> FactionRank* { return mRanks.empty() ? nullptr : &mRanks.back(); };

        while (reader.getSubRecordHeader())
        {
            const SubRecordHeader& subHdr = reader.subRecordHeader();
            switch (subHdr.typeId)
            {
                case ESM::fourCC("EDID"):
                    reader.getZString(mEditorId);
                    break;
                case ESM::fourCC("FULL"):
                    reader.getLocalizedString(mFullName);
                    break;
                case ESM::fourCC("XNAM"):
                {
                    if (!fits(reader, sizeof(RawRelation), mEditorId))
                        break;
                    RawRelation raw{};
                    reader.get(raw);
                    skipRest(reader, sizeof(raw));
                    reader.adjustFormId(raw.mOther);
                    mRelations.push_back({ ESM::FormId::fromUint32(raw.mOther), raw.mModifier, raw.mCombatReaction });
                    break;
                }
                case ESM::fourCC("DATA"):
                {
                    // Records saved before form version 9 carry one byte of
                    // flags; the rest four.
                    if (subHdr.dataSize >= 4)
                    {
                        reader.get(mFactionFlags);
                        skipRest(reader, 4);
                    }
                    else if (subHdr.dataSize >= 1)
                    {
                        std::uint8_t flags = 0;
                        reader.get(flags);
                        mFactionFlags = flags;
                        skipRest(reader, 1);
                    }
                    else
                        reader.skipSubRecordData();
                    break;
                }
                case ESM::fourCC("CNAM"):
                {
                    if (!fits(reader, sizeof(float), mEditorId))
                        break;
                    float value = 0.f;
                    reader.get(value);
                    skipRest(reader, sizeof(value));
                    mCrimeGoldMultiplier = value;
                    break;
                }
                case ESM::fourCC("RNAM"):
                {
                    FactionRank& rank = mRanks.emplace_back();
                    if (subHdr.dataSize >= sizeof(rank.mNumber))
                    {
                        reader.get(rank.mNumber);
                        skipRest(reader, sizeof(rank.mNumber));
                    }
                    else
                        reader.skipSubRecordData();
                    break;
                }
                case ESM::fourCC("MNAM"):
                case ESM::fourCC("FNAM"):
                case ESM::fourCC("INAM"):
                {
                    FactionRank* rank = currentRank();
                    if (rank == nullptr)
                    {
                        reader.skipSubRecordData();
                        break;
                    }
                    std::string& text = subHdr.typeId == ESM::fourCC("MNAM")
                        ? rank->mMaleTitle
                        : (subHdr.typeId == ESM::fourCC("FNAM") ? rank->mFemaleTitle : rank->mInsignia);
                    reader.getZString(text);
                    break;
                }
                case ESM::fourCC("WMI1"):
                {
                    if (!fits(reader, sizeof(ESM::FormId32), mEditorId))
                        break;
                    ESM::FormId32 id = 0;
                    reader.get(id);
                    skipRest(reader, sizeof(id));
                    if (id != 0)
                    {
                        reader.adjustFormId(id);
                        mReputation = ESM::FormId::fromUint32(id);
                    }
                    break;
                }
                default:
                    // OBND and anything later games add: not used here.
                    reader.skipSubRecordData();
                    break;
            }
        }
    }
}
