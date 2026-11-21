#include "egtfile.hpp"

#include <algorithm>
#include <cstdint>
#include <istream>
#include <stdexcept>
#include <string_view>
#include <vector>

#include <osg/Vec3f>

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
                throw std::runtime_error("Unexpected end of EGT file");
            return value;
        }
    }

    EgtFile::EgtFile(std::istream& stream)
    {
        char magic[8];
        stream.read(magic, sizeof(magic));
        if (!stream || std::string_view(magic, sizeof(magic)) != "FREGT003")
            throw std::runtime_error("Invalid EGT magic");
        mRows = read<std::uint32_t>(stream);
        mCols = read<std::uint32_t>(stream);
        const auto symCount = read<std::uint32_t>(stream);
        const auto asymCount = read<std::uint32_t>(stream);
        read<std::uint32_t>(stream); // basis version
        stream.ignore(36); // reserved
        // Real files are 256x256 with 50 modes; reject corrupt headers before the
        // resize() below turns them into huge allocations.
        if (mRows == 0 || mCols == 0 || mRows > 4096 || mCols > 4096 || symCount > 1000 || asymCount > 1000)
            throw std::runtime_error("Implausible EGT header counts");
        const std::size_t planeSize = static_cast<std::size_t>(mRows) * mCols;
        mSymModes.resize(symCount);
        for (Mode& mode : mSymModes)
        {
            mode.mScale = read<float>(stream);
            mode.mPlanes.resize(planeSize * 3);
            stream.read(
                reinterpret_cast<char*>(mode.mPlanes.data()), static_cast<std::streamsize>(mode.mPlanes.size()));
            if (!stream)
                throw std::runtime_error("Unexpected end of EGT file");
        }
        // FO3/FNV files always have 0 asym texture modes; skip any defensively.
        for (std::uint32_t i = 0; i < asymCount; ++i)
        {
            read<float>(stream);
            stream.ignore(static_cast<std::streamsize>(planeSize) * 3);
            if (!stream)
                throw std::runtime_error("Unexpected end of EGT file");
        }
    }

    osg::ref_ptr<osg::Image> EgtFile::createFaceGenMap(std::span<const float> symCoefficients) const
    {
        // Accumulate the coefficient-weighted offset once, in 0-255 colour units.
        const std::size_t planeSize = static_cast<std::size_t>(mRows) * mCols;
        std::vector<osg::Vec3f> offset(planeSize);
        const std::size_t count = std::min(mSymModes.size(), symCoefficients.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            if (symCoefficients[i] == 0.f)
                continue;
            const float factor = symCoefficients[i] * mSymModes[i].mScale;
            const std::int8_t* planes = mSymModes[i].mPlanes.data();
            for (std::size_t p = 0; p < planeSize; ++p)
                offset[p] += osg::Vec3f(planes[p], planes[p + planeSize], planes[p + 2 * planeSize]) * factor;
        }

        osg::ref_ptr<osg::Image> out = new osg::Image;
        out->allocateImage(static_cast<int>(mCols), static_cast<int>(mRows), 1, GL_RGBA, GL_UNSIGNED_BYTE);
        out->setInternalTextureFormat(GL_RGBA8);
        const auto encode = [](float value) {
            return static_cast<unsigned char>(std::clamp(128.f + value * 0.5f + 0.5f, 0.f, 255.f));
        };
        for (std::uint32_t y = 0; y < mRows; ++y)
        {
            // DDS rows run top-down and the basis grid bottom-up.
            const osg::Vec3f* source = offset.data() + static_cast<std::size_t>(mRows - 1 - y) * mCols;
            unsigned char* pixel = out->data(0, static_cast<int>(y));
            for (std::uint32_t x = 0; x < mCols; ++x, pixel += 4)
            {
                pixel[0] = encode(source[x].x());
                pixel[1] = encode(source[x].y());
                pixel[2] = encode(source[x].z());
                pixel[3] = 255;
            }
        }
        return out;
    }
}
