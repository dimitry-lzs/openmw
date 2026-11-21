#include "alternatetexture.hpp"

#include <cstring>

namespace ESM4
{
    namespace
    {
        template <class T>
        bool read(std::span<const char>& data, T& value)
        {
            if (data.size() < sizeof(T))
                return false;
            std::memcpy(&value, data.data(), sizeof(T));
            data = data.subspan(sizeof(T));
            return true;
        }
    }

    std::vector<AlternateTexture> decodeAlternateTextures(std::span<const char> data)
    {
        std::uint32_t count = 0;
        if (!read(data, count))
            return {};
        // An entry is at least a length, a form id and an index.
        if (count > data.size() / 12)
            return {};
        std::vector<AlternateTexture> result;
        result.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i)
        {
            std::uint32_t length = 0;
            if (!read(data, length) || length > data.size())
                return {};
            AlternateTexture& entry = result.emplace_back();
            entry.mShapeName.assign(data.data(), length);
            data = data.subspan(length);
            if (!read(data, entry.mTextureSet) || !read(data, entry.mIndex))
                return {};
        }
        if (!data.empty())
            return {};
        return result;
    }
}
