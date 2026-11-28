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

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

#include "condition.hpp"

namespace ESM4
{
    class Reader;
    class Writer;

    struct AIPackage
    {
        // FO3/FNV package types (PKDT type byte). The order is the game's own
        // table of package type names (FalloutNV.exe, the names next to the
        // package code's source path); TESPackage::SetPackageType in the
        // reference project switches on the same numbers.
        enum PackageType : std::int32_t
        {
            Type_Find = 0,
            Type_Follow = 1,
            Type_Escort = 2,
            Type_Eat = 3,
            Type_Sleep = 4,
            Type_Wander = 5,
            Type_Travel = 6,
            Type_Accompany = 7,
            Type_UseItemAt = 8,
            Type_Ambush = 9,
            Type_FleeNotCombat = 10,
            Type_CastMagic = 11,
            Type_Sandbox = 12,
            Type_Patrol = 13,
            Type_Guard = 14,
            Type_Dialogue = 15,
            Type_UseWeapon = 16,
            Type_Count = 17,
        };

        // FO3/FNV general package flags (PKDT, first u32). The bits the game
        // reads are named after the TESPackage accessors that read them in the
        // reference project (package.cpp, packagelist.cpp, lowprocess.cpp);
        // their GECK names in brackets where they differ.
        enum GeneralFlags : std::uint32_t
        {
            Flag_OffersServices = 0x00000001,
            Flag_MustReachLocation = 0x00000002,
            Flag_MustComplete = 0x00000004,
            Flag_LockDoorsAtStart = 0x00000008,
            Flag_LockDoorsAtEnd = 0x00000010,
            Flag_LockDoorsAtLocation = 0x00000020,
            Flag_UnlockDoorsAtStart = 0x00000040,
            Flag_UnlockDoorsAtEnd = 0x00000080,
            Flag_UnlockDoorsAtLocation = 0x00000100,
            Flag_ContinueIfPcNear = 0x00000200,
            Flag_OncePerDay = 0x00000400,
            Flag_SkipFalloutBehavior = 0x00001000,
            Flag_AlwaysRun = 0x00002000,
            Flag_AlwaysSneak = 0x00020000,
            Flag_AllowSwimming = 0x00040000,
            Flag_AllowFalls = 0x00080000,
            Flag_HeadgearUnequipped = 0x00100000,
            Flag_WeaponsUnequipped = 0x00200000,
            Flag_DefensiveCombat = 0x00400000,
            Flag_WeaponDrawn = 0x00800000,
            Flag_NoIdleAnims = 0x01000000,
            Flag_PretendInCombat = 0x02000000,
            Flag_ContinueDuringCombat = 0x04000000,
            Flag_NoCombatAlert = 0x08000000,
            Flag_NoWarnAttackBehavior = 0x10000000,
        };

        // FO3/FNV Sandbox packages: the PKDT type-specific flags are a "No X"
        // mask. A new Sandbox package starts with all of them clear
        // (TESPackage::SetPackageType, and the setters SandboxSetAllowEating
        // ... SetFlag20 in the reference project, which clear a bit to allow
        // the behaviour): 0x01 eating, 0x02 sleeping, 0x04 conversation,
        // 0x08 idle markers, 0x10 furniture, 0x20 wandering.
        enum SandboxFlags : std::uint16_t
        {
            Sandbox_NoEating = 0x01,
            Sandbox_NoSleeping = 0x02,
            Sandbox_NoConversation = 0x04,
            Sandbox_NoIdleMarkers = 0x08,
            Sandbox_NoFurniture = 0x10,
            Sandbox_NoWandering = 0x20,
        };

        // PLDT/PLD2 location types (PACK_LOC_TYPE in the reference project).
        enum LocationType : std::int32_t
        {
            Location_NearReference = 0,
            Location_InCell = 1,
            Location_NearCurrentLocation = 2,
            Location_NearEditorLocation = 3,
            Location_ObjectId = 4,
            Location_ObjectType = 5,
            Location_NearLinkedReference = 6,
            Location_AtPackageLocation = 7,
            Location_None = 0xff,
        };

        // PTDT/PTD2 target types (PACK_TARG_TYPE in the reference project).
        enum TargetType : std::int32_t
        {
            Target_Reference = 0,
            Target_ObjectId = 1,
            Target_ObjectType = 2,
            Target_LinkedReference = 3,
            Target_None = 0xff,
        };

#pragma pack(push, 1)
        struct PKDT // data
        {
            std::uint32_t flags;
            std::int32_t type;
        };

        struct PSDT // schedule; the game reads the four bytes as signed chars
        {
            std::uint8_t month = 0xff; // Any = 0xff (-1)
            std::uint8_t dayOfWeek = 0xff; // Any = 0xff (-1); 7..10 are day sets
            std::uint8_t date = 0; // Any = 0
            std::uint8_t time = 0xff; // the start hour; Any = 0xff (-1)
            std::uint32_t duration = 0; // hours
        };

        struct PLDT // location
        {
            std::int32_t type = Location_None;
            ESM::FormId32 location = 0; // an object-type code when type is Location_ObjectType
            std::int32_t radius = 0;
        };

        struct PTDT // target
        {
            std::int32_t type = Target_None;
            ESM::FormId32 target = 0; // an object-type code when type is Target_ObjectType
            std::int32_t distance = 0; // the count, or the distance, depending on the package type
        };

#pragma pack(pop)

        /// What a package does at its start, end or change (POBA, POEA, POCA
        /// and the subrecords after each): an idle, a result script and a
        /// topic. The script's source is kept: it is compiled like any other
        /// result fragment.
        struct Action
        {
            bool mPresent = false;
            ESM::FormId mIdle;
            ESM::FormId mTopic;
            std::string mScriptSource;
            bool mHasCompiledScript = false;
        };

        ESM::FormId mId; // from the header
        std::uint32_t mFlags; // from the header, see enum type RecordFlag for details

        std::string mEditorId;

        PKDT mData{ 0, 0 };
        // FO3/FNV only (bytes 6-9 of the 12-byte PKDT); zero for TES4.
        std::uint16_t mFalloutBehaviorFlags = 0;
        std::uint16_t mTypeSpecificFlags = 0; // SandboxFlags for Type_Sandbox
        PSDT mSchedule;
        bool mHasSchedule = false;
        PLDT mLocation;
        PLDT mLocation2; // PLD2: the second location (Escort, Patrol, UseWeapon, Dialogue)
        PTDT mTarget;
        float mTargetValue = 0.f; // the fourth word of a 16-byte PTDT
        PTDT mTarget2; // PTD2 (UseWeapon)
        ESM::FormId mCombatStyle; // CNAM
        std::vector<Condition> mConditions;

        // Type-specific data, raw as stored.
        std::uint16_t mPatrolFlags = 0; // PKPT: the low byte is "repeatable"
        std::int32_t mFollowValue = 0; // PKFD
        std::int32_t mEscortDistance = 0; // PKE2
        std::array<std::uint32_t, 6> mDialogueData = {}; // PKDD
        bool mHasDialogueData = false;

        // Idles (IDLF flags, IDLC count, IDLT timer, IDLA the idles).
        std::uint8_t mIdleFlags = 0;
        float mIdleTimer = 0.f;
        std::vector<ESM::FormId> mIdles;

        Action mOnBegin;
        Action mOnEnd;
        Action mOnChange;

        bool hasFlag(GeneralFlags flag) const { return (mData.flags & flag) != 0; }

        void load(ESM4::Reader& reader);
        // void save(ESM4::Writer& writer) const;

        // void blank();
        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_PACK4;
    };
}

#endif // ESM4_PACK_H
