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

        constexpr unsigned int GL_COMPRESSED_RGB_DXT1 = 0x83F0;
        constexpr unsigned int GL_COMPRESSED_RGBA_DXT1 = 0x83F1;
        constexpr unsigned int GL_COMPRESSED_RGBA_DXT3 = 0x83F2;
        constexpr unsigned int GL_COMPRESSED_RGBA_DXT5 = 0x83F3;

        void decodeDxtColourBlock(const unsigned char* block, unsigned char colours[4][4])
        {
            const unsigned int c0 = block[0] | (block[1] << 8);
            const unsigned int c1 = block[2] | (block[3] << 8);
            const auto expand = [](unsigned int c, unsigned char* out) {
                out[0] = static_cast<unsigned char>(((c >> 11) & 0x1f) * 255 / 31);
                out[1] = static_cast<unsigned char>(((c >> 5) & 0x3f) * 255 / 63);
                out[2] = static_cast<unsigned char>((c & 0x1f) * 255 / 31);
                out[3] = 255;
            };
            expand(c0, colours[0]);
            expand(c1, colours[1]);
            if (c0 > c1)
            {
                for (int i = 0; i < 3; ++i)
                {
                    colours[2][i] = static_cast<unsigned char>((2 * colours[0][i] + colours[1][i]) / 3);
                    colours[3][i] = static_cast<unsigned char>((colours[0][i] + 2 * colours[1][i]) / 3);
                }
                colours[2][3] = colours[3][3] = 255;
            }
            else
            {
                for (int i = 0; i < 3; ++i)
                {
                    colours[2][i] = static_cast<unsigned char>((colours[0][i] + colours[1][i]) / 2);
                    colours[3][i] = 0;
                }
                colours[2][3] = 255;
                colours[3][3] = 0; // 3-colour mode: index 3 is transparent black
            }
        }

        // Decodes a DXT1/3/5 image (level 0) into tightly packed RGBA8 with the
        // same row order osg::Image::getColor uses. Returns empty for other
        // formats so callers can fall back to getColor.
        std::vector<unsigned char> decodeDxt(const osg::Image& image)
        {
            const unsigned int format = image.getPixelFormat();
            if (format != GL_COMPRESSED_RGB_DXT1 && format != GL_COMPRESSED_RGBA_DXT1
                && format != GL_COMPRESSED_RGBA_DXT3 && format != GL_COMPRESSED_RGBA_DXT5)
                return {};
            const int width = image.s();
            const int height = image.t();
            const bool dxt1 = format == GL_COMPRESSED_RGB_DXT1 || format == GL_COMPRESSED_RGBA_DXT1;
            const std::size_t blockSize = dxt1 ? 8 : 16;
            const int blocksX = (width + 3) / 4;
            const int blocksY = (height + 3) / 4;
            if (image.getTotalSizeInBytes() < static_cast<std::size_t>(blocksX) * blocksY * blockSize)
                return {};

            std::vector<unsigned char> out(static_cast<std::size_t>(width) * height * 4);
            const unsigned char* src = image.data();
            for (int by = 0; by < blocksY; ++by)
            {
                for (int bx = 0; bx < blocksX; ++bx)
                {
                    const unsigned char* block = src + (static_cast<std::size_t>(by) * blocksX + bx) * blockSize;
                    unsigned char alpha[16];
                    std::fill(std::begin(alpha), std::end(alpha), static_cast<unsigned char>(255));
                    if (format == GL_COMPRESSED_RGBA_DXT3)
                    {
                        for (int i = 0; i < 16; ++i)
                        {
                            const unsigned char pair = block[i / 2];
                            const unsigned char nibble = (i % 2 == 0) ? (pair & 0xf) : (pair >> 4);
                            alpha[i] = static_cast<unsigned char>(nibble * 17);
                        }
                        block += 8;
                    }
                    else if (format == GL_COMPRESSED_RGBA_DXT5)
                    {
                        const unsigned char a0 = block[0];
                        const unsigned char a1 = block[1];
                        std::uint64_t indices = 0;
                        for (int i = 5; i >= 0; --i)
                            indices = (indices << 8) | block[2 + i];
                        for (int i = 0; i < 16; ++i)
                        {
                            const unsigned int index = (indices >> (3 * i)) & 0x7;
                            if (index == 0)
                                alpha[i] = a0;
                            else if (index == 1)
                                alpha[i] = a1;
                            else if (a0 > a1)
                                alpha[i] = static_cast<unsigned char>(((8 - index) * a0 + (index - 1) * a1) / 7);
                            else if (index == 6)
                                alpha[i] = 0;
                            else if (index == 7)
                                alpha[i] = 255;
                            else
                                alpha[i] = static_cast<unsigned char>(((6 - index) * a0 + (index - 1) * a1) / 5);
                        }
                        block += 8;
                    }

                    unsigned char colours[4][4];
                    decodeDxtColourBlock(block, colours);
                    const std::uint32_t indices
                        = block[4] | (block[5] << 8) | (block[6] << 16) | (static_cast<std::uint32_t>(block[7]) << 24);
                    for (int py = 0; py < 4; ++py)
                    {
                        const int y = by * 4 + py;
                        if (y >= height)
                            break;
                        for (int px = 0; px < 4; ++px)
                        {
                            const int x = bx * 4 + px;
                            if (x >= width)
                                continue;
                            const unsigned int index = (indices >> (2 * (py * 4 + px))) & 0x3;
                            unsigned char* dst = out.data() + (static_cast<std::size_t>(y) * width + x) * 4;
                            dst[0] = colours[index][0];
                            dst[1] = colours[index][1];
                            dst[2] = colours[index][2];
                            dst[3] = (format == GL_COMPRESSED_RGB_DXT1) ? 255
                                : dxt1                                  ? colours[index][3]
                                                                        : alpha[py * 4 + px];
                        }
                    }
                }
            }
            return out;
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

    osg::ref_ptr<osg::Image> EgtFile::apply(const osg::Image& base, std::span<const float> symCoefficients) const
    {
        const int width = base.s();
        const int height = base.t();
        if (width <= 0 || height <= 0)
            return nullptr;

        // Accumulate the coefficient-weighted delta field once at basis resolution,
        // in 0-255 colour units.
        const std::size_t planeSize = static_cast<std::size_t>(mRows) * mCols;
        std::vector<osg::Vec3f> delta(planeSize);
        const std::size_t count = std::min(mSymModes.size(), symCoefficients.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            if (symCoefficients[i] == 0.f)
                continue;
            const float factor = symCoefficients[i] * mSymModes[i].mScale;
            const std::int8_t* planes = mSymModes[i].mPlanes.data();
            for (std::size_t p = 0; p < planeSize; ++p)
                delta[p] += osg::Vec3f(planes[p], planes[p + planeSize], planes[p + 2 * planeSize]) * factor;
        }

        // DXT bases are decoded once up front; per-texel osg::Image::getColor would
        // redundantly decode the containing block for every texel.
        const std::vector<unsigned char> decoded = decodeDxt(base);

        // Bilinear upsampling of the delta field, hoisted: per output row the two
        // source rows are pre-blended at basis resolution, leaving one lerp per
        // texel; the column indices/weights are precomputed once.
        std::vector<std::size_t> colIndex0(width);
        std::vector<std::size_t> colIndex1(width);
        std::vector<float> colWeight(width);
        for (int x = 0; x < width; ++x)
        {
            const float u = std::clamp(((x + 0.5f) / width) * mCols - 0.5f, 0.f, mCols - 1.f);
            colIndex0[x] = static_cast<std::size_t>(u);
            colIndex1[x] = std::min<std::size_t>(colIndex0[x] + 1, mCols - 1);
            colWeight[x] = u - colIndex0[x];
        }

        osg::ref_ptr<osg::Image> out = new osg::Image;
        out->allocateImage(width, height, 1, GL_RGBA, GL_UNSIGNED_BYTE);
        out->setInternalTextureFormat(GL_RGBA8);
        std::vector<osg::Vec3f> rowDelta(mCols);
        for (int y = 0; y < height; ++y)
        {
            // DDS images keep their top-down row order while the EGT grid is
            // bottom-up, so flip rows when sampling the delta field.
            const float v = std::clamp((1.f - (y + 0.5f) / height) * mRows - 0.5f, 0.f, mRows - 1.f);
            const std::size_t row0 = static_cast<std::size_t>(v);
            const std::size_t row1 = std::min<std::size_t>(row0 + 1, mRows - 1);
            const float rowWeight = v - row0;
            for (std::size_t c = 0; c < mCols; ++c)
                rowDelta[c] = delta[row0 * mCols + c] * (1.f - rowWeight) + delta[row1 * mCols + c] * rowWeight;

            unsigned char* pixel = out->data(0, y);
            for (int x = 0; x < width; ++x, pixel += 4)
            {
                osg::Vec4 colour;
                if (!decoded.empty())
                {
                    const unsigned char* texel = decoded.data() + (static_cast<std::size_t>(y) * width + x) * 4;
                    colour.set(texel[0] / 255.f, texel[1] / 255.f, texel[2] / 255.f, texel[3] / 255.f);
                }
                else
                {
                    colour = base.getColor(static_cast<unsigned int>(x), static_cast<unsigned int>(y));
                }
                const osg::Vec3f d
                    = rowDelta[colIndex0[x]] * (1.f - colWeight[x]) + rowDelta[colIndex1[x]] * colWeight[x];
                pixel[0] = static_cast<unsigned char>(std::clamp(colour.r() * 255.f + d.x(), 0.f, 255.f));
                pixel[1] = static_cast<unsigned char>(std::clamp(colour.g() * 255.f + d.y(), 0.f, 255.f));
                pixel[2] = static_cast<unsigned char>(std::clamp(colour.b() * 255.f + d.z(), 0.f, 255.f));
                pixel[3] = static_cast<unsigned char>(std::clamp(colour.a() * 255.f, 0.f, 255.f));
            }
        }
        return out;
    }
}
