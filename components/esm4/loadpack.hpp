/*
  Copyright (C) 2020-2021 cc9cii

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.

  cc9cii cc9c@iinet.net.au

  Much of the information on the data structures are based on the information
  from Tes4Mod:Mod_File_Format and Tes5Mod:File_Formats but also refined by
  trial & error.  See http://en.uesp.net/wiki for details.

*/
#ifndef ESM4_PACK_H
#define ESM4_PACK_H

#include <cstdint>
#include <string>
#include <vector>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

namespace ESM4
{
    class Reader;
    class Writer;

    struct AIPackage
    {
        // FO3/FNV package types (PKDT type field; verified against
        // FalloutNV.esm: e.g. TumblweedsWander = 5, DefaultSandbox* = 12).
        enum PackageType : std::int32_t
        {
            Type_Wander = 5,
            Type_Sandbox = 12,
        };

        // FO3/FNV Sandbox packages: the PKDT type-specific flags are a "No X"
        // behavior mask. Bits 0/1/2/5 decoded empirically from FalloutNV.esm
        // DefaultSandbox*NoSleep/NoConv/NoWander* records; bits 3/4 inferred
        // from the GECK checkbox order and not yet observed in data.
        enum SandboxFlags : std::uint16_t
        {
            Sandbox_NoEating = 0x01,
            Sandbox_NoSleeping = 0x02,
            Sandbox_NoConversation = 0x04,
            Sandbox_NoSitting = 0x08,
            Sandbox_NoIdleMarkers = 0x10,
            Sandbox_NoWandering = 0x20,
        };

#pragma pack(push, 1)
        struct PKDT // data
        {
            std::uint32_t flags;
            std::int32_t type;
        };

        struct PSDT // schedule
        {
            std::uint8_t month; // Any = 0xff
            std::uint8_t dayOfWeek; // Any = 0xff
            std::uint8_t date; // Any = 0
            std::uint8_t time; // Any = 0xff
            std::uint32_t duration;
        };

        struct PLDT // location
        {
            std::int32_t type = 0xff; // 0 = near ref, 1 = in cell, 2 = current loc, 3 = editor loc, 4 = obj id, 5 = obj
                                      // type, 0xff = no location data
            ESM::FormId32 location; // uint32_t if type = 5
            std::int32_t radius;
        };

        struct PTDT // target
        {
            std::int32_t type = 0xff; // 0 = specific ref, 1 = obj id, 2 = obj type, 0xff = no target data
            ESM::FormId32 target; // uint32_t if type = 2
            std::int32_t distance;
        };

        // NOTE: param1/param2 can be FormId or number, but assume FormId so that adjustFormId
        // can be called
        struct CTDA
        {
            std::uint8_t condition;
            std::uint8_t unknown1; // probably padding
            std::uint8_t unknown2; // probably padding
            std::uint8_t unknown3; // probably padding
            float compValue;
            std::int32_t fnIndex;
            ESM::FormId32 param1;
            ESM::FormId32 param2;
            std::uint32_t unknown4; // probably padding
        };
#pragma pack(pop)

        ESM::FormId mId; // from the header
        std::uint32_t mFlags; // from the header, see enum type RecordFlag for details

        std::string mEditorId;

        PKDT mData;
        // FO3/FNV only (bytes 6-9 of the 12-byte PKDT); zero for TES4.
        std::uint16_t mFalloutBehaviorFlags = 0;
        std::uint16_t mTypeSpecificFlags = 0; // SandboxFlags for Type_Sandbox
        PSDT mSchedule;
        PLDT mLocation;
        PTDT mTarget;
        std::vector<CTDA> mConditions;

        void load(ESM4::Reader& reader);
        // void save(ESM4::Writer& writer) const;

        // void blank();
        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_PACK4;
    };
}

#endif // ESM4_PACK_H
