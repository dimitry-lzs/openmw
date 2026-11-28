#include "actorstats.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

#include "reader.hpp"

namespace ESM4::Fo3Stats
{
    namespace
    {
        /// Copies the field at \a offset when the subrecord holds all of it, and leaves
        /// the default in place when it is cut short.
        template <class T>
        void field(T& out, const std::uint8_t* data, std::size_t size, std::size_t offset)
        {
            if (offset + sizeof(T) <= size)
                std::memcpy(&out, data + offset, sizeof(T));
        }

        template <std::size_t N>
        void bytes(std::array<std::uint8_t, N>& out, const std::uint8_t* data, std::size_t size, std::size_t offset)
        {
            if (offset >= size)
                return;
            std::memcpy(out.data(), data + offset, std::min(N, size - offset));
        }

        std::vector<std::uint8_t> readAll(Reader& reader)
        {
            std::vector<std::uint8_t> buffer(reader.subRecordHeader().dataSize);
            if (!buffer.empty())
                reader.get(buffer.data(), buffer.size());
            return buffer;
        }
    }

    NpcData decodeNpcData(const std::uint8_t* data, std::size_t size)
    {
        NpcData result;
        field(result.mBaseHealth, data, size, 0);
        bytes(result.mSpecial, data, size, 4);
        return result;
    }

    NpcSkills decodeNpcSkills(const std::uint8_t* data, std::size_t size)
    {
        NpcSkills result;
        bytes(result.mValues, data, size, 0);
        bytes(result.mOffsets, data, size, sSkillCount);
        return result;
    }

    CreatureData decodeCreatureData(const std::uint8_t* data, std::size_t size)
    {
        CreatureData result;
        field(result.mType, data, size, 0);
        field(result.mCombatSkill, data, size, 1);
        field(result.mMagicSkill, data, size, 2);
        field(result.mStealthSkill, data, size, 3);
        field(result.mHealth, data, size, 4);
        field(result.mDamage, data, size, 8);
        bytes(result.mSpecial, data, size, 10);
        return result;
    }

    AIData decodeAIData(const std::uint8_t* data, std::size_t size)
    {
        AIData result;
        field(result.mAggression, data, size, 0);
        field(result.mConfidence, data, size, 1);
        field(result.mEnergy, data, size, 2);
        field(result.mResponsibility, data, size, 3);
        field(result.mMood, data, size, 4);
        field(result.mServices, data, size, 8);
        field(result.mTeaches, data, size, 12);
        field(result.mMaxTrainingLevel, data, size, 13);
        field(result.mAssistance, data, size, 14);
        return result;
    }

    ClassData decodeClassData(const std::uint8_t* data, std::size_t size)
    {
        ClassData result;
        for (std::size_t i = 0; i < result.mTagSkills.size(); ++i)
            field(result.mTagSkills[i], data, size, i * 4);
        field(result.mFlags, data, size, 16);
        field(result.mServices, data, size, 20);
        field(result.mTeaches, data, size, 24);
        field(result.mMaxTrainingLevel, data, size, 25);
        return result;
    }

    NpcData readNpcData(Reader& reader)
    {
        const std::vector<std::uint8_t> buffer = readAll(reader);
        return decodeNpcData(buffer.data(), buffer.size());
    }

    NpcSkills readNpcSkills(Reader& reader)
    {
        const std::vector<std::uint8_t> buffer = readAll(reader);
        return decodeNpcSkills(buffer.data(), buffer.size());
    }

    CreatureData readCreatureData(Reader& reader)
    {
        const std::vector<std::uint8_t> buffer = readAll(reader);
        return decodeCreatureData(buffer.data(), buffer.size());
    }

    AIData readAIData(Reader& reader)
    {
        const std::vector<std::uint8_t> buffer = readAll(reader);
        return decodeAIData(buffer.data(), buffer.size());
    }

    ClassData readClassData(Reader& reader)
    {
        const std::vector<std::uint8_t> buffer = readAll(reader);
        return decodeClassData(buffer.data(), buffer.size());
    }

    std::array<std::uint8_t, sSpecialCount> readAttributes(Reader& reader)
    {
        const std::vector<std::uint8_t> buffer = readAll(reader);
        std::array<std::uint8_t, sSpecialCount> result{};
        bytes(result, buffer.data(), buffer.size(), 0);
        return result;
    }
}
