#include "inventory.hpp"

#include "reader.hpp"

namespace ESM4
{
    bool readItemStackData(Reader& reader, ItemStackData& data)
    {
        if (reader.subRecordHeader().dataSize != 12)
        {
            reader.skipSubRecordData();
            return false;
        }
        ItemStackData read;
        std::uint32_t owner = 0;
        reader.get(owner);
        // No owner is a zero FormId, which must not be moved into the file's load order slot.
        if (owner != 0)
        {
            read.mOwner = ESM::FormId::fromUint32(owner);
            reader.adjustFormId(read.mOwner);
        }
        reader.get(read.mGlobalOrRank);
        reader.get(read.mCondition);
        data = read;
        return true;
    }
}
