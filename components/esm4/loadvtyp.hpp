#ifndef ESM4_VTYP_H
#define ESM4_VTYP_H

#include <cstdint>
#include <string>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

namespace ESM4
{
    class Reader;

    /// VTYP: a voice type. Its editor id names the directory the voice files
    /// of the actors using it are in (Sound\Voice\<plugin>\<editor id>\).
    struct VoiceType
    {
        ESM::FormId mId;
        std::uint32_t mFlags;

        std::string mEditorId;
        /// DNAM: 0x1 allow default dialogue, 0x2 female.
        std::uint8_t mVoiceFlags = 0;

        void load(ESM4::Reader& reader);

        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_VTYP4;
    };
}

#endif // ESM4_VTYP_H
