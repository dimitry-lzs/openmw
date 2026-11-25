#include "bspline.hpp"

#include <algorithm>

#include <components/nif/controller.hpp>
#include <components/nif/data.hpp>

namespace NifOsg
{
    namespace
    {
        constexpr int sOrderInt = 4; // cubic B-spline, order = degree + 1

        // Clamped uniform cubic B-spline basis over integer knots — the
        // algorithm Gamebryo (and NifSkope) use for these files, based on the
        // public-domain b-spline code by Keith Vertanen (1994). With
        // n = pointCount - 1 and t = order, the knot vector is:
        // j < t -> 0, t <= j <= n -> j - t + 1, j > n -> n - t + 2.
        int knot(int j, int n)
        {
            if (j < sOrderInt)
                return 0;
            if (j <= n)
                return j - sOrderInt + 1;
            return n - sOrderInt + 2;
        }

        float blend(int k, int t, int n, float v)
        {
            if (t == 1)
                return (knot(k, n) <= v && v < knot(k + 1, n)) ? 1.f : 0.f;
            const int uk = knot(k, n);
            const int uk1 = knot(k + 1, n);
            const int ukt1 = knot(k + t - 1, n);
            const int ukt = knot(k + t, n);
            float value = 0.f;
            if (ukt1 != uk)
                value += (v - uk) / static_cast<float>(ukt1 - uk) * blend(k, t - 1, n, v);
            if (ukt != uk1)
                value += (ukt - v) / static_cast<float>(ukt - uk1) * blend(k + 1, t - 1, n, v);
            return value;
        }

        void sampleChannel(const std::vector<std::int16_t>& points, std::uint32_t components,
            std::uint32_t controlPointCount, float startTime, float stopTime, float offset, float halfRange, float time,
            float* out)
        {
            const int n = static_cast<int>(controlPointCount) - 1;
            const float duration = stopTime - startTime;
            float normalized = duration > 0.f ? (time - startTime) / duration : 0.f;
            normalized = std::clamp(normalized, 0.f, 1.f);
            // Map to the valid basis parameter range [0, n - order + 2); the top
            // end is exclusive (half-open basis intervals), so back off slightly.
            const float limit = static_cast<float>(n - sOrderInt + 2);
            const float v = std::min(normalized * limit, limit - 1e-4f);

            for (std::uint32_t c = 0; c < components; ++c)
                out[c] = 0.f;
            for (int k = 0; k <= n; ++k)
            {
                // The basis function is nonzero only on [knot(k), knot(k + order)).
                if (v < knot(k, n) || v >= knot(k + sOrderInt, n))
                    continue;
                const float weight = blend(k, sOrderInt, n, v);
                if (weight == 0.f)
                    continue;
                for (std::uint32_t c = 0; c < components; ++c)
                    out[c] += points[static_cast<std::size_t>(k) * components + c] / 32767.f * weight;
            }
            for (std::uint32_t c = 0; c < components; ++c)
                out[c] = out[c] * halfRange + offset;
        }
    }

    BSplineTransform::BSplineTransform(const Nif::NiBSplineCompTransformInterpolator& interp)
    {
        if (interp.mSplineData.empty() || interp.mBasisData.empty())
            return;
        mControlPointCount = interp.mBasisData->mNumControlPoints;
        if (mControlPointCount < sOrder)
        {
            mControlPointCount = 0;
            return;
        }
        mStartTime = interp.mStartTime;
        mStopTime = interp.mStopTime;

        const std::vector<std::int16_t>& points = interp.mSplineData->mCompactControlPoints;
        const auto copyChannel
            = [&](std::uint32_t handle, std::uint32_t components, float offset, float halfRange, Channel& channel) {
                  if (!Nif::isUsedBSplineHandle(handle))
                      return;
                  const std::size_t begin = handle;
                  const std::size_t count = static_cast<std::size_t>(mControlPointCount) * components;
                  if (begin + count > points.size())
                      return;
                  channel.mPoints.assign(points.begin() + begin, points.begin() + begin + count);
                  channel.mOffset = offset;
                  channel.mHalfRange = halfRange;
              };
        copyChannel(
            interp.mTranslationHandle, 3, interp.mTranslationOffset, interp.mTranslationHalfRange, mTranslations);
        copyChannel(interp.mRotationHandle, 4, interp.mRotationOffset, interp.mRotationHalfRange, mRotations);
        copyChannel(interp.mScaleHandle, 1, interp.mScaleOffset, interp.mScaleHalfRange, mScales);
    }

    void BSplineTransform::sample(const Channel& channel, float time, float* out, std::uint32_t components) const
    {
        sampleChannel(channel.mPoints, components, mControlPointCount, mStartTime, mStopTime, channel.mOffset,
            channel.mHalfRange, time, out);
    }

    std::optional<osg::Vec3f> BSplineTransform::sampleTranslation(float time) const
    {
        if (!valid() || mTranslations.empty())
            return std::nullopt;
        float out[3];
        sample(mTranslations, time, out, 3);
        return osg::Vec3f(out[0], out[1], out[2]);
    }

    std::optional<osg::Quat> BSplineTransform::sampleRotation(float time) const
    {
        if (!valid() || mRotations.empty())
            return std::nullopt;
        float out[4]; // stored w,x,y,z
        sample(mRotations, time, out, 4);
        osg::Quat rotation(out[1], out[2], out[3], out[0]);
        const double length = rotation.length();
        if (length == 0.0)
            return std::nullopt;
        return osg::Quat(rotation.x() / length, rotation.y() / length, rotation.z() / length, rotation.w() / length);
    }

    std::optional<float> BSplineTransform::sampleScale(float time) const
    {
        if (!valid() || mScales.empty())
            return std::nullopt;
        float out;
        sample(mScales, time, &out, 1);
        return out;
    }

    BSplineValues::BSplineValues(const Nif::NiBSplineCompFloatInterpolator& interp)
    {
        init(&interp, nullptr);
    }

    BSplineValues::BSplineValues(const Nif::NiBSplineCompPoint3Interpolator& interp)
    {
        init(nullptr, &interp);
    }

    void BSplineValues::init(
        const Nif::NiBSplineCompFloatInterpolator* interp1, const Nif::NiBSplineCompPoint3Interpolator* interp3)
    {
        const Nif::NiBSplineInterpolator& interp = interp1 != nullptr
            ? static_cast<const Nif::NiBSplineInterpolator&>(*interp1)
            : static_cast<const Nif::NiBSplineInterpolator&>(*interp3);
        const std::uint32_t handle = interp1 != nullptr ? interp1->mHandle : interp3->mHandle;
        const std::uint32_t components = interp1 != nullptr ? 1 : 3;
        if (interp.mSplineData.empty() || interp.mBasisData.empty() || !Nif::isUsedBSplineHandle(handle))
            return;
        const std::uint32_t controlPointCount = interp.mBasisData->mNumControlPoints;
        if (controlPointCount < static_cast<std::uint32_t>(sOrderInt))
            return;
        const std::vector<std::int16_t>& points = interp.mSplineData->mCompactControlPoints;
        const std::size_t begin = handle;
        const std::size_t count = static_cast<std::size_t>(controlPointCount) * components;
        if (begin + count > points.size())
            return;
        mPoints.assign(points.begin() + begin, points.begin() + begin + count);
        mComponents = components;
        mControlPointCount = controlPointCount;
        mOffset = interp1 != nullptr ? interp1->mOffset : interp3->mOffset;
        mHalfRange = interp1 != nullptr ? interp1->mHalfRange : interp3->mHalfRange;
        mStartTime = interp.mStartTime;
        mStopTime = interp.mStopTime;
    }

    float BSplineValues::sampleFloat(float time) const
    {
        if (!valid())
            return 0.f;
        float out[3];
        sampleChannel(mPoints, mComponents, mControlPointCount, mStartTime, mStopTime, mOffset, mHalfRange, time, out);
        return out[0];
    }

    osg::Vec3f BSplineValues::sampleVec3(float time) const
    {
        if (mComponents != 3)
            return osg::Vec3f();
        float out[3];
        sampleChannel(mPoints, mComponents, mControlPointCount, mStartTime, mStopTime, mOffset, mHalfRange, time, out);
        return osg::Vec3f(out[0], out[1], out[2]);
    }
}
