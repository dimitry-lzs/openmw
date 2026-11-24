#ifndef OPENMW_COMPONENTS_NIFOSG_BSPLINE_HPP
#define OPENMW_COMPONENTS_NIFOSG_BSPLINE_HPP

#include <cstdint>
#include <optional>
#include <vector>

#include <osg/Quat>
#include <osg/Vec3f>

namespace Nif
{
    struct NiBSplineCompTransformInterpolator;
}

namespace NifOsg
{
    // Samples the compact (int16-quantized) B-spline transform tracks used by
    // Bethesda Gamebryo animations: a clamped uniform cubic B-spline over n
    // control points, time normalized to the interpolator's start/stop range.
    // Control-point data is copied at construction; the source records may die.
    class BSplineTransform
    {
    public:
        BSplineTransform() = default;
        explicit BSplineTransform(const Nif::NiBSplineCompTransformInterpolator& interp);

        bool valid() const { return mControlPointCount >= sOrder; }

        bool hasRotation() const { return valid() && !mRotations.empty(); }
        /// Drops the rotation channel: sampleRotation() then returns nothing.
        void clearRotation() { mRotations = Channel(); }

        std::optional<osg::Vec3f> sampleTranslation(float time) const;
        std::optional<osg::Quat> sampleRotation(float time) const;
        std::optional<float> sampleScale(float time) const;

    private:
        static constexpr std::uint32_t sOrder = 4; // cubic

        struct Channel
        {
            std::vector<std::int16_t> mPoints; // control point count * components
            float mOffset = 0.f;
            float mHalfRange = 0.f;

            bool empty() const { return mPoints.empty(); }
        };

        void sample(const Channel& channel, float time, float* out, std::uint32_t components) const;

        Channel mTranslations; // 3 components
        Channel mRotations; // 4 components, stored w,x,y,z
        Channel mScales; // 1 component
        std::uint32_t mControlPointCount = 0;
        float mStartTime = 0.f;
        float mStopTime = 0.f;
    };
}

#endif
