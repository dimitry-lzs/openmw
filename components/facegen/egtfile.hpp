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
    // FaceGen texture basis (.egt, "FREGT003"), shipped next to FO3/FNV head,
    // body and hand meshes. Each mode holds a scale and planar int8 R/G/B texel
    // deltas; a face's texture offset is sum(coefficient * scale * delta).
    //
    // The game never bakes that offset into the skin texture. It stores it as a
    // texture of its own, centred on 128 at half amplitude -- the files under
    // textures/characters/facemods and bodymods are exactly this -- and the skin
    // shader adds it back to the diffuse texture per pixel.
    class EgtFile
    {
    public:
        explicit EgtFile(std::istream& stream);

        std::size_t getRowCount() const { return mRows; }
        std::size_t getColumnCount() const { return mCols; }

        /// The FaceGen map for a set of texture coefficients: an RGBA image at the
        /// basis resolution holding 128 + offset / 2 per channel, in the row order
        /// of a DDS file (the basis itself is stored bottom row first).
        osg::ref_ptr<osg::Image> createFaceGenMap(std::span<const float> symCoefficients) const;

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
