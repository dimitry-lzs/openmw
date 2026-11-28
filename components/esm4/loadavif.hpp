#ifndef ESM4_AVIF_H
#define ESM4_AVIF_H

#include <cstdint>
#include <string>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

namespace ESM4
{
    class Reader;

    /// AVIF, as far as dialogue needs it: the name a skill check shows
    /// ("[Speech 50]"). The record's other parts (description, icons, the
    /// perk tree art) are skipped.
    struct ActorValueInfo
    {
        ESM::FormId mId;
        std::uint32_t mFlags;

        std::string mEditorId;
        std::string mFullName;
        std::string mShortName; // ANAM

        void load(ESM4::Reader& reader);

        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_AVIF4;
    };
}

#endif // ESM4_AVIF_H
