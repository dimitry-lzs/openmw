#ifndef OPENMW_COMPONENTS_FACEGEN_EGTFILE_HPP
#define OPENMW_COMPONENTS_FACEGEN_EGTFILE_HPP

#include <cstdint>
#include <iosfwd>
#include <span>
#include <vector>

#include <osg/Image>
#include <osg/ref_ptr>

namespace FaceGen
{
    // FaceGen texture tint basis (.egt, "FREGT003"), shipped next to FO3/FNV head
    // and eye meshes. Each mode holds a scale and planar int8 R/G/B texel deltas;
    // the NPC's skin texture is base + sum(coefficient * scale * delta), applied
    // here at the base texture's resolution with bilinear delta upsampling.
    class EgtFile
    {
    public:
        explicit EgtFile(std::istream& stream);

        std::size_t getRowCount() const { return mRows; }
        std::size_t getColumnCount() const { return mCols; }

        /// Returns a new RGBA image of the base image's size, or nullptr if the
        /// base image's pixels can't be read.
        osg::ref_ptr<osg::Image> apply(const osg::Image& base, std::span<const float> symCoefficients) const;

    private:
        struct Mode
        {
            float mScale = 0.f;
            std::vector<std::int8_t> mPlanes; // R plane, then G, then B; rows*cols each
        };

        std::uint32_t mRows = 0;
        std::uint32_t mCols = 0;
        std::vector<Mode> mSymModes;
    };
}

#endif
