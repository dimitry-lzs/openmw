#include "loadavif.hpp"

#include "reader.hpp"

void ESM4::ActorValueInfo::load(ESM4::Reader& reader)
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
            case ESM::fourCC("FULL"):
                reader.getLocalizedString(mFullName);
                break;
            case ESM::fourCC("ANAM"):
                reader.getZString(mShortName);
                break;
            default:
                reader.skipSubRecordData();
                break;
        }
    }
}
