#include "loadvtyp.hpp"

#include "reader.hpp"

void ESM4::VoiceType::load(ESM4::Reader& reader)
{
    mId = reader.getFormIdFromHeader();
    mFlags = reader.hdr().record.flags;

    while (reader.getSubRecordHeader())
    {
        switch (reader.subRecordHeader().typeId)
        {
            case ESM::fourCC("EDID"):
                reader.getZString(mEditorId);
                break;
            case ESM::fourCC("DNAM"):
                if (reader.subRecordHeader().dataSize == 1)
                    reader.get(mVoiceFlags);
                else
                    reader.skipSubRecordData();
                break;
            default:
                reader.skipSubRecordData();
                break;
        }
    }
}
