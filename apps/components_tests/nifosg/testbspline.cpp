#include <components/nifosg/bspline.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include <components/nif/controller.hpp>
#include <components/nif/data.hpp>

namespace NifOsg
{
    namespace
    {
        // Builds an interpolator over [0, 1] whose translation X channel is
        // quantized from the given values (halfRange 10, offset 0 by default).
        struct SplineFixture
        {
            Nif::NiBSplineData mData;
            Nif::NiBSplineBasisData mBasis;
            Nif::NiBSplineCompTransformInterpolator mInterp;

            explicit SplineFixture(const std::vector<float>& translationsX, float offset = 0.f, float halfRange = 10.f)
            {
                mBasis.mNumControlPoints = static_cast<std::uint32_t>(translationsX.size());
                for (float x : translationsX)
                {
                    mData.mCompactControlPoints.push_back(
                        static_cast<std::int16_t>((x - offset) / halfRange * 32767.f));
                    mData.mCompactControlPoints.push_back(0); // y
                    mData.mCompactControlPoints.push_back(0); // z
                }
                mInterp.mStartTime = 0.f;
                mInterp.mStopTime = 1.f;
                mInterp.mSplineData = Nif::NiBSplineDataPtr(&mData);
                mInterp.mBasisData = Nif::NiBSplineBasisDataPtr(&mBasis);
                mInterp.mTranslationHandle = 0;
                mInterp.mRotationHandle = 0xFFFF;
                mInterp.mScaleHandle = 0xFFFF;
                mInterp.mTranslationOffset = offset;
                mInterp.mTranslationHalfRange = halfRange;
                mInterp.mRotationOffset = 0.f;
                mInterp.mRotationHalfRange = 0.f;
                mInterp.mScaleOffset = 0.f;
                mInterp.mScaleHalfRange = 0.f;
            }
        };

        TEST(NifOsgBSplineTransformTest, constantControlPointsReproduceValueEverywhere)
        {
            const SplineFixture fixture({ 4.f, 4.f, 4.f, 4.f, 4.f, 4.f });
            const BSplineTransform spline(fixture.mInterp);
            ASSERT_TRUE(spline.valid());
            for (float t : { 0.f, 0.25f, 0.5f, 0.75f, 1.f })
            {
                const auto translation = spline.sampleTranslation(t);
                ASSERT_TRUE(translation.has_value());
                EXPECT_NEAR(translation->x(), 4.f, 0.01f) << "t=" << t;
                EXPECT_NEAR(translation->y(), 0.f, 0.01f);
            }
        }

        TEST(NifOsgBSplineTransformTest, clampedEndpointsHitFirstAndLastControlPoint)
        {
            const SplineFixture fixture({ -5.f, 1.f, 2.f, 3.f, 4.f, 8.f });
            const BSplineTransform spline(fixture.mInterp);
            ASSERT_TRUE(spline.valid());
            EXPECT_NEAR(spline.sampleTranslation(0.f)->x(), -5.f, 0.01f);
            EXPECT_NEAR(spline.sampleTranslation(1.f)->x(), 8.f, 0.01f);
            // Out-of-range times clamp to the endpoints.
            EXPECT_NEAR(spline.sampleTranslation(-1.f)->x(), -5.f, 0.01f);
            EXPECT_NEAR(spline.sampleTranslation(2.f)->x(), 8.f, 0.01f);
        }

        TEST(NifOsgBSplineTransformTest, curveStaysInsideControlHullAndMovesMonotonically)
        {
            const SplineFixture fixture({ 0.f, 0.f, 0.f, 9.f, 9.f, 9.f });
            const BSplineTransform spline(fixture.mInterp);
            float last = spline.sampleTranslation(0.f)->x();
            EXPECT_NEAR(last, 0.f, 0.01f);
            for (int i = 1; i <= 20; ++i)
            {
                const float x = spline.sampleTranslation(i / 20.f)->x();
                EXPECT_GE(x, last - 0.01f); // monotone for monotone control points
                EXPECT_GE(x, -0.01f);
                EXPECT_LE(x, 9.01f); // convex hull property
                last = x;
            }
            EXPECT_NEAR(last, 9.f, 0.01f);
        }

        TEST(NifOsgBSplineTransformTest, invalidHandlesYieldEmptyChannels)
        {
            const SplineFixture fixture({ 1.f, 2.f, 3.f, 4.f });
            const BSplineTransform spline(fixture.mInterp);
            EXPECT_TRUE(spline.sampleTranslation(0.5f).has_value());
            EXPECT_FALSE(spline.sampleRotation(0.5f).has_value());
            EXPECT_FALSE(spline.sampleScale(0.5f).has_value());
        }

        TEST(NifOsgBSplineTransformTest, fewerControlPointsThanOrderIsInvalid)
        {
            const SplineFixture fixture({ 1.f, 2.f, 3.f }); // cubic needs >= 4
            const BSplineTransform spline(fixture.mInterp);
            EXPECT_FALSE(spline.valid());
            EXPECT_FALSE(spline.sampleTranslation(0.5f).has_value());
        }

        TEST(NifOsgBSplineTransformTest, outOfBoundsHandleYieldsEmptyChannel)
        {
            SplineFixture fixture({ 1.f, 2.f, 3.f, 4.f });
            fixture.mInterp.mTranslationHandle = 100; // beyond the data array
            const BSplineTransform spline(fixture.mInterp);
            EXPECT_FALSE(spline.sampleTranslation(0.5f).has_value());
        }

        TEST(NifOsgBSplineTransformTest, rotationSamplesAreNormalizedQuats)
        {
            Nif::NiBSplineData data;
            Nif::NiBSplineBasisData basis;
            basis.mNumControlPoints = 4;
            // Constant identity rotation, stored w,x,y,z quantized with halfRange 1.
            for (int i = 0; i < 4; ++i)
            {
                data.mCompactControlPoints.push_back(32767); // w = 1
                data.mCompactControlPoints.push_back(0); // x
                data.mCompactControlPoints.push_back(0); // y
                data.mCompactControlPoints.push_back(0); // z
            }
            Nif::NiBSplineCompTransformInterpolator interp;
            interp.mStartTime = 0.f;
            interp.mStopTime = 1.f;
            interp.mSplineData = Nif::NiBSplineDataPtr(&data);
            interp.mBasisData = Nif::NiBSplineBasisDataPtr(&basis);
            interp.mTranslationHandle = 0xFFFF;
            interp.mRotationHandle = 0;
            interp.mScaleHandle = 0xFFFF;
            interp.mRotationOffset = 0.f;
            interp.mRotationHalfRange = 1.f;
            interp.mTranslationOffset = 0.f;
            interp.mTranslationHalfRange = 0.f;
            interp.mScaleOffset = 0.f;
            interp.mScaleHalfRange = 0.f;

            const BSplineTransform spline(interp);
            const auto rotation = spline.sampleRotation(0.5f);
            ASSERT_TRUE(rotation.has_value());
            EXPECT_NEAR(rotation->length(), 1.f, 1e-4f);
            EXPECT_NEAR(rotation->w(), 1.f, 0.01f);
        }
    }
}
