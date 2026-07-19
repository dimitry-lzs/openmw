#include "egmfile.hpp"

#include <algorithm>
#include <istream>
#include <stdexcept>
#include <string_view>

namespace FaceGen
{
    namespace
    {
        template <class T>
        T read(std::istream& stream)
        {
            T value;
            stream.read(reinterpret_cast<char*>(&value), sizeof(T));
            if (!stream)
                throw std::runtime_error("Unexpected end of EGM file");
            return value;
        }
    }

    EgmFile::EgmFile(std::istream& stream)
    {
        char magic[8];
        stream.read(magic, sizeof(magic));
        if (!stream || std::string_view(magic, sizeof(magic)) != "FREGM002")
            throw std::runtime_error("Invalid EGM magic");
        mVertexCount = read<std::uint32_t>(stream);
        const auto symCount = read<std::uint32_t>(stream);
        const auto asymCount = read<std::uint32_t>(stream);
        read<std::uint32_t>(stream); // basis version
        stream.ignore(40); // reserved
        // Real files have 50+30 modes and vertex counts in the low thousands; far
        // larger values mean a corrupt header and would make resize() below balloon.
        if (mVertexCount > 1000000 || symCount > 1000 || asymCount > 1000)
            throw std::runtime_error("Implausible EGM header counts");
        const auto readModes = [&](std::uint32_t count) {
            std::vector<Mode> modes(count);
            for (Mode& mode : modes)
            {
                mode.mScale = read<float>(stream);
                mode.mDeltas.resize(static_cast<std::size_t>(mVertexCount) * 3);
                stream.read(reinterpret_cast<char*>(mode.mDeltas.data()),
                    static_cast<std::streamsize>(mode.mDeltas.size() * sizeof(std::int16_t)));
                if (!stream)
                    throw std::runtime_error("Unexpected end of EGM file");
            }
            return modes;
        };
        mSymModes = readModes(symCount);
        mAsymModes = readModes(asymCount);
    }

    void EgmFile::applyModes(osg::Vec3Array& verts, const std::vector<Mode>& modes, std::span<const float> coefficients)
    {
        const std::size_t count = std::min(modes.size(), coefficients.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            if (coefficients[i] == 0.f)
                continue;
            const float factor = coefficients[i] * modes[i].mScale;
            const std::int16_t* delta = modes[i].mDeltas.data();
            // Clamp so an array larger than the basis can't read past the deltas;
            // its tail keeps the base positions.
            const std::size_t vertCount = std::min(verts.size(), modes[i].mDeltas.size() / 3);
            for (std::size_t v = 0; v < vertCount; ++v)
            {
                verts[v] += osg::Vec3f(delta[0], delta[1], delta[2]) * factor;
                delta += 3;
            }
        }
    }

    void EgmFile::applyDeltas(
        osg::Vec3Array& verts, std::span<const float> symCoefficients, std::span<const float> asymCoefficients) const
    {
        applyModes(verts, mSymModes, symCoefficients);
        applyModes(verts, mAsymModes, asymCoefficients);
    }
}
