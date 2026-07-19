#ifndef OPENMW_COMPONENTS_FACEGEN_EGMFILE_HPP
#define OPENMW_COMPONENTS_FACEGEN_EGMFILE_HPP

#include <cstdint>
#include <iosfwd>
#include <span>
#include <vector>

#include <osg/Array>

namespace FaceGen
{
    // FaceGen geometry morph basis (.egm, "FREGM002"), shipped next to FO3/FNV
    // head part meshes. Each mode holds a scale and per-vertex int16 deltas;
    // an NPC's face is base + sum(coefficient * scale * delta) over all modes.
    // The basis may have more vertices than the mesh (trailing entries belong
    // to the .tri file's static morphs); only the mesh's prefix applies.
    class EgmFile
    {
    public:
        explicit EgmFile(std::istream& stream);

        std::size_t getVertexCount() const { return mVertexCount; }

        /// Applies to at most getVertexCount() vertices; any further entries keep
        /// their base positions.
        void applyDeltas(osg::Vec3Array& verts, std::span<const float> symCoefficients,
            std::span<const float> asymCoefficients) const;

    private:
        struct Mode
        {
            float mScale = 0.f;
            std::vector<std::int16_t> mDeltas; // xyz interleaved, 3 * vertex count
        };

        static void applyModes(
            osg::Vec3Array& verts, const std::vector<Mode>& modes, std::span<const float> coefficients);

        std::uint32_t mVertexCount = 0;
        std::vector<Mode> mSymModes;
        std::vector<Mode> mAsymModes;
    };
}

#endif
