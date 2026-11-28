#ifndef OPENMW_COMPONENTS_ESM4_LOADREPU_H
#define OPENMW_COMPONENTS_ESM4_LOADREPU_H

#include <cstdint>
#include <string>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

namespace ESM4
{
    class Reader;

    /// A Fallout: New Vegas reputation (REPU): a community or faction the
    /// player earns fame and infamy with.
    struct Reputation
    {
        ESM::FormId mId; // from the header
        std::uint32_t mFlags = 0; // from the header, see enum type RecordFlag for details

        std::string mEditorId;
        std::string mFullName;
        std::string mIcon; // ICON
        std::string mMessageIcon; // MICO
        /// DATA: the most fame (and the most infamy) the reputation holds.
        float mMaximum = 0.f;

        void load(ESM4::Reader& reader);

        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_REPU4;
    };
}

#endif
