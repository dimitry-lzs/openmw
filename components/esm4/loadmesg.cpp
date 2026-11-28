#include "loadmesg.hpp"

#include <components/debug/debuglog.hpp>

#include "reader.hpp"

namespace ESM4
{
    namespace
    {
        /// A four-byte subrecord, or a skipped one of the wrong size so the
        /// stream stays in step. \return was it read?
        template <class T>
        bool readExactly(Reader& reader, T& value, const Message& message, const char* what)
        {
            const std::uint32_t size = reader.subRecordHeader().dataSize;
            if (size < sizeof(T))
            {
                Log(Debug::Warning) << "ESM4 message '" << message.mEditorId << "' " << what << " is " << size
                                    << " bytes, expected " << sizeof(T) << "; ignoring it";
                reader.skipSubRecordData();
                return false;
            }
            reader.get(value);
            reader.skipSubRecordData(size - sizeof(T));
            return true;
        }

        void readFormId(Reader& reader, ESM::FormId& id, const Message& message, const char* what)
        {
            std::uint32_t raw = 0;
            if (!readExactly(reader, raw, message, what))
                return;
            // Zero is "none", and stays unset.
            if (raw == 0)
                return;
            id = ESM::FormId::fromUint32(raw);
            reader.adjustFormId(id);
        }
    }

    void Message::load(Reader& reader)
    {
        mId = reader.getFormIdFromHeader();
        mFlags = reader.hdr().record.flags;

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
                case ESM::fourCC("DESC"):
                    reader.getLocalizedString(mDescription);
                    break;
                case ESM::fourCC("INAM"):
                    readFormId(reader, mIcon, *this, "INAM");
                    break;
                case ESM::fourCC("QNAM"):
                    readFormId(reader, mQuest, *this, "QNAM");
                    break;
                case ESM::fourCC("DNAM"):
                    readExactly(reader, mMessageFlags, *this, "DNAM");
                    break;
                case ESM::fourCC("TNAM"):
                    readExactly(reader, mDisplayTime, *this, "TNAM");
                    break;
                case ESM::fourCC("ITXT"):
                {
                    // Every button opens with its label; the conditions after
                    // it are that button's.
                    MessageButton& button = mButtons.emplace_back();
                    reader.getZString(button.mText);
                    break;
                }
                case ESM::fourCC("CTDA"):
                {
                    Condition condition;
                    if (!condition.load(reader))
                        break;
                    if (mButtons.empty())
                        Log(Debug::Warning)
                            << "ESM4 message '" << mEditorId << "' has a condition before any button; ignoring it";
                    else
                        mButtons.back().mConditions.push_back(condition);
                    break;
                }
                default:
                    // NAM0-NAM9 (one byte each, on 19 tutorial messages) and
                    // OBND: the game reads none of them.
                    reader.skipSubRecordData();
                    break;
            }
        }
    }
}
