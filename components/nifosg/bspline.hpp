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
    struct NiBSplineCompFloatInterpolator;
    struct NiBSplineCompPoint3Interpolator;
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

    // The same kind of track for a plain value: a float (a member of a texture's
    // transform) or three of them (a material colour). Sampled the same way.
    class BSplineValues
    {
    public:
        BSplineValues() = default;
        explicit BSplineValues(const Nif::NiBSplineCompFloatInterpolator& interp);
        explicit BSplineValues(const Nif::NiBSplineCompPoint3Interpolator& interp);

        bool valid() const { return mComponents != 0; }

        /// @return The first component; 0 for a track that is not valid.
        float sampleFloat(float time) const;
        /// @return Zero for a track that is not valid or holds single floats.
        osg::Vec3f sampleVec3(float time) const;

    private:
        void init(
            const Nif::NiBSplineCompFloatInterpolator* interp1, const Nif::NiBSplineCompPoint3Interpolator* interp3);

        std::vector<std::int16_t> mPoints; // control point count * components
        std::uint32_t mComponents = 0;
        std::uint32_t mControlPointCount = 0;
        float mOffset = 0.f;
        float mHalfRange = 0.f;
        float mStartTime = 0.f;
        float mStopTime = 0.f;
    };
}

#endif
