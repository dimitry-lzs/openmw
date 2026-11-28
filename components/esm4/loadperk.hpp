#ifndef ESM4_PERK_H
#define ESM4_PERK_H

#include <cstdint>
#include <string>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

namespace ESM4
{
    class Reader;

    /// PERK, as far as dialogue needs it: the name a perk check shows
    /// ("[Black Widow]"). Entry points, conditions and ranks are skipped;
    /// they belong to the perks milestone.
    struct Perk
    {
        ESM::FormId mId;
        std::uint32_t mFlags;

        std::string mEditorId;
        std::string mFullName;
        std::string mDescription;

        void load(ESM4::Reader& reader);

        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_PERK4;
    };
}

#endif // ESM4_PERK_H
