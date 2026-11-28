/*
  Copyright (C) 2020 cc9cii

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
#ifndef ESM4_INVENTORY_H
#define ESM4_INVENTORY_H

#include <cstdint>

#include <components/esm/formid.hpp>

namespace ESM4
{
#pragma pack(push, 1)
    // LVLC, LVLI
    struct LVLO
    {
        std::int16_t level;
        std::uint16_t unknown; // sometimes missing
        ESM::FormId32 item;
        std::int16_t count;
        std::uint16_t unknown2; // sometimes missing
    };

    struct InventoryItem // NPC_, CREA, CONT
    {
        ESM::FormId32 item;
        std::uint32_t count;
    };
#pragma pack(pop)

    class Reader;

    /// COED (FO3/FNV): who owns an item stack and the condition it is in. It follows the CNTO
    /// (NPC_, CREA, CONT) or the LVLO (LVLI) it belongs to.
    struct ItemStackData
    {
        /// An NPC_ or a FACT; zero for no owner.
        ESM::FormId mOwner;
        /// The FormId of a GLOB when the owner is an NPC_, a faction rank otherwise, as the file
        /// stores it (not adjusted to the load order: what it is depends on the owner's type).
        std::uint32_t mGlobalOrRank = 0;
        /// The item's health as a fraction of its full health.
        float mCondition = 1.f;

        /// Nothing the default stack does not already say.
        bool isDefault() const { return mOwner.isZeroOrUnset() && mCondition == 1.f; }
    };

    /// Reads the current COED subrecord into @p data. A COED of any size but 12 bytes is skipped and
    /// leaves @p data as it was. @return was it read?
    bool readItemStackData(Reader& reader, ItemStackData& data);
}

#endif // ESM4_INVENTORY_H
