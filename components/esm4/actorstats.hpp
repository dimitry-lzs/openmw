#ifndef OPENMW_COMPONENTS_ESM4_ACTORSTATS_H
#define OPENMW_COMPONENTS_ESM4_ACTORSTATS_H

#include <array>
#include <cstdint>

namespace ESM4
{
    class Reader;

    /// The FO3/FNV stat subrecords of NPC_ and CREA, which the TES4-shaped
    /// structs of the loaders do not describe. Every one of them is read
    /// tolerantly: a short subrecord fills what it holds and leaves the rest
    /// zero, a long one is cut to the known layout.
    namespace Fo3Stats
    {
        constexpr std::size_t sSpecialCount
            = 7; // Strength, Perception, Endurance, Charisma, Intelligence, Agility, Luck
        constexpr std::size_t sSkillCount = 14; // in actor value order, Barter (32) to Unarmed (45)

        /// NPC_ DATA, 11 bytes: base health, then the seven SPECIAL values.
        struct NpcData
        {
            std::int32_t mBaseHealth = 0;
            std::array<std::uint8_t, sSpecialCount> mSpecial{};
        };

        /// NPC_ DNAM, 28 bytes: the fourteen skill values the editor computed, then the
        /// fourteen offsets added to them for an NPC that is not auto-calculated.
        struct NpcSkills
        {
            std::array<std::uint8_t, sSkillCount> mValues{};
            std::array<std::uint8_t, sSkillCount> mOffsets{};
        };

        /// CREA DATA, 17 bytes.
        struct CreatureData
        {
            std::uint8_t mType = 0;
            std::uint8_t mCombatSkill = 0;
            std::uint8_t mMagicSkill = 0;
            std::uint8_t mStealthSkill = 0;
            std::int16_t mHealth = 0;
            std::int16_t mDamage = 0; // after two unused bytes
            std::array<std::uint8_t, sSpecialCount> mSpecial{};
        };

        /// NPC_/CREA AIDT, 20 bytes, of which the actor values Aggression to Mood and
        /// Assistance are read.
        struct AIData
        {
            std::uint8_t mAggression = 0;
            std::uint8_t mConfidence = 0;
            std::uint8_t mEnergy = 0;
            std::uint8_t mResponsibility = 0;
            std::uint8_t mMood = 0;
            std::uint32_t mServices = 0; // after three unused bytes
            std::int8_t mTeaches = -1;
            std::uint8_t mMaxTrainingLevel = 0;
            std::int8_t mAssistance = 0;
        };

        /// CLAS DATA, 28 bytes, and ATTR, 7 bytes.
        struct ClassData
        {
            std::array<std::int32_t, 4> mTagSkills{ -1, -1, -1, -1 }; // actor value codes, -1 for none
            std::uint32_t mFlags = 0;
            std::uint32_t mServices = 0;
            std::int8_t mTeaches = -1;
            std::uint8_t mMaxTrainingLevel = 0;
        };

        /// Read the current subrecord. A shorter one leaves the tail of the result
        /// zero, a longer one is cut to the known layout.
        NpcData readNpcData(Reader& reader);
        NpcSkills readNpcSkills(Reader& reader);
        CreatureData readCreatureData(Reader& reader);
        AIData readAIData(Reader& reader);
        ClassData readClassData(Reader& reader);
        std::array<std::uint8_t, sSpecialCount> readAttributes(Reader& reader);

        /// The layouts above, decoded from raw bytes (what the read* functions do once
        /// the bytes are in), so tests and tools can decode without a reader.
        NpcData decodeNpcData(const std::uint8_t* data, std::size_t size);
        NpcSkills decodeNpcSkills(const std::uint8_t* data, std::size_t size);
        CreatureData decodeCreatureData(const std::uint8_t* data, std::size_t size);
        AIData decodeAIData(const std::uint8_t* data, std::size_t size);
        ClassData decodeClassData(const std::uint8_t* data, std::size_t size);
    }
}

#endif
