#include <components/nifosg/controller.hpp>
#include <components/nifosg/nifloader.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <osg/StateSet>
#include <osg/TexMat>
#include <osg/Uniform>

#include <components/nif/controller.hpp>
#include <components/nif/data.hpp>
#include <components/nif/niffile.hpp>
#include <components/sceneutil/keyframe.hpp>

namespace NifOsg
{
    namespace
    {
        constexpr VFS::Path::NormalizedView testKf("test.kf");

        struct FixedTime : SceneUtil::ControllerSource
        {
            float mValue = 0.f;
            float getValue(osg::NodeVisitor*) override { return mValue; }
        };

        struct FloatTrack
        {
            Nif::NiFloatData mData;
            Nif::NiFloatInterpolator mInterp;

            explicit FloatTrack(std::initializer_list<std::pair<float, float>> keys)
            {
                auto map = std::make_shared<Nif::FloatKeyMap>();
                map->mInterpolationType = Nif::InterpolationType_Linear;
                for (const auto& [time, value] : keys)
                    map->mKeys.emplace_back(time, Nif::KeyT<float>{ value, 0.f, 0.f });
                mData.mKeyList = std::move(map);
                mInterp.mRecordType = Nif::RC_NiFloatInterpolator;
                mInterp.mDefaultValue = -3.4028235e38f;
                mInterp.mData = Nif::NiFloatDataPtr(&mData);
            }
        };

        struct ColourSpline
        {
            Nif::NiBSplineData mData;
            Nif::NiBSplineBasisData mBasis;
            Nif::NiBSplineCompPoint3Interpolator mInterp;

            ColourSpline(const std::vector<float>& greys, float offset, float halfRange)
            {
                mBasis.mNumControlPoints = static_cast<std::uint32_t>(greys.size());
                // Something else lies before the track in the file's pool of control points.
                mData.mCompactControlPoints = { 111, 222 };
                for (float grey : greys)
                    for (int channel = 0; channel < 3; ++channel)
                        mData.mCompactControlPoints.push_back(
                            static_cast<std::int16_t>((grey - offset) / halfRange * 32767.f));
                mInterp.mRecordType = Nif::RC_NiBSplineCompPoint3Interpolator;
                mInterp.mStartTime = 0.f;
                mInterp.mStopTime = 2.f;
                mInterp.mSplineData = Nif::NiBSplineDataPtr(&mData);
                mInterp.mBasisData = Nif::NiBSplineBasisDataPtr(&mBasis);
                mInterp.mHandle = 2;
                mInterp.mOffset = offset;
                mInterp.mHalfRange = halfRange;
            }
        };

        using Values = std::array<float, TextureTransformController::MemberCount>;

        osg::Vec2f transformed(const osg::Matrixf& matrix, float u, float v)
        {
            const osg::Vec3f result = osg::Vec3f(u, v, 0.f) * matrix;
            return osg::Vec2f(result.x(), result.y());
        }

        void expectNear(const osg::Vec2f& value, float u, float v)
        {
            EXPECT_NEAR(value.x(), u, 1e-4f);
            EXPECT_NEAR(value.y(), v, 1e-4f);
        }

        TEST(NifOsgTextureTransformTest, anUntransformedTextureKeepsItsCoordinates)
        {
            const osg::Matrixf matrix = TextureTransformController::makeMatrix(Values{ 0.f, 0.f, 0.f, 1.f, 1.f });
            expectNear(transformed(matrix, 0.2f, 0.9f), 0.2f, 0.9f);
        }

        TEST(NifOsgTextureTransformTest, scalesAboutTheCentreOfTheTexture)
        {
            const osg::Matrixf matrix = TextureTransformController::makeMatrix(Values{ 0.f, 0.f, 0.f, 1.f, 2.f });
            expectNear(transformed(matrix, 0.5f, 0.5f), 0.5f, 0.5f);
            expectNear(transformed(matrix, 0.25f, 1.f), 0.25f, 1.5f);
        }

        // 3ds Max order: the translation is in the units of the texture before it is scaled.
        TEST(NifOsgTextureTransformTest, translatesBeforeItScales)
        {
            const osg::Matrixf matrix = TextureTransformController::makeMatrix(Values{ 0.f, 0.25f, 0.f, 1.f, 2.f });
            expectNear(transformed(matrix, 0.5f, 0.5f), 0.5f, 1.f);
        }

        // The static on a securitron's screen drifts to the right in the original while its U translation
        // grows: the translation along U is taken off the coordinate, the one along V is added to it.
        TEST(NifOsgTextureTransformTest, takesTheTranslationAlongUOffTheCoordinate)
        {
            const osg::Matrixf matrix = TextureTransformController::makeMatrix(Values{ 0.25f, 0.f, 0.f, 1.f, 1.f });
            expectNear(transformed(matrix, 0.5f, 0.5f), 0.25f, 0.5f);
        }

        TEST(NifOsgTextureTransformTest, addsTheTranslationAlongVToTheCoordinate)
        {
            const osg::Matrixf matrix = TextureTransformController::makeMatrix(Values{ 0.f, 0.25f, 0.f, 1.f, 1.f });
            expectNear(transformed(matrix, 0.5f, 0.5f), 0.5f, 0.75f);
        }

        TEST(NifOsgTextureTransformTest, rotatesAboutTheCentreOfTheTexture)
        {
            const osg::Matrixf matrix
                = TextureTransformController::makeMatrix(Values{ 0.f, 0.f, osg::PIf / 2.f, 1.f, 1.f });
            expectNear(transformed(matrix, 0.5f, 0.5f), 0.5f, 0.5f);
        }

        // Gamebryo's rotations run the other way round from the mathematical one: a quarter turn takes the
        // coordinate at the right edge to the top edge (v grows downwards).
        TEST(NifOsgTextureTransformTest, rotatesFromTheUAxisTowardsNegativeV)
        {
            const osg::Matrixf matrix
                = TextureTransformController::makeMatrix(Values{ 0.f, 0.f, osg::PIf / 2.f, 1.f, 1.f });
            expectNear(transformed(matrix, 1.f, 0.5f), 0.5f, 0.f);
            expectNear(transformed(matrix, 0.5f, 1.f), 1.f, 0.5f);
        }

        // The whole transform at once.
        // The original reads the sine and cosine of a texture rotation from a table of 512 entries to the turn.
        const float sTableStep = 2.f * osg::PIf / 512.f;

        osg::Matrixf rotation(float angle)
        {
            return TextureTransformController::makeMatrix(Values{ 0.f, 0.f, angle, 1.f, 1.f });
        }

        void expectSame(const osg::Matrixf& lhs, const osg::Matrixf& rhs)
        {
            for (int row = 0; row < 4; ++row)
                for (int column = 0; column < 4; ++column)
                    EXPECT_NEAR(lhs(row, column), rhs(row, column), 1e-6f) << row << ", " << column;
        }

        TEST(NifOsgTextureTransformTest, aRotationOfLessThanATableEntryTurnsNothing)
        {
            expectSame(rotation(0.9f * sTableStep), osg::Matrixf::identity());
            expectSame(rotation(-0.9f * sTableStep), osg::Matrixf::identity());
        }

        TEST(NifOsgTextureTransformTest, aRotationTurnsByWholeTableEntries)
        {
            const osg::Matrixf three = rotation(3.5f * sTableStep);
            expectSame(rotation(3.1f * sTableStep), three);
            expectSame(rotation(3.9f * sTableStep), three);
            const float angle = 3.f * sTableStep;
            // About the centre, from the U axis towards negative V.
            expectNear(transformed(three, 1.f, 0.5f), 0.5f + 0.5f * std::cos(angle), 0.5f - 0.5f * std::sin(angle));
            // The next entry is a different matrix.
            EXPECT_GT(std::abs(rotation(4.1f * sTableStep)(0, 1) - three(0, 1)), 1e-3f);
        }

        TEST(NifOsgTextureTransformTest, aNegativeRotationIsCutOffTowardsNoRotation)
        {
            const osg::Matrixf three = rotation(-3.5f * sTableStep);
            expectSame(rotation(-3.1f * sTableStep), three);
            expectSame(rotation(-3.9f * sTableStep), three);
            const float angle = -3.f * sTableStep;
            expectNear(transformed(three, 1.f, 0.5f), 0.5f + 0.5f * std::cos(angle), 0.5f - 0.5f * std::sin(angle));
        }

        TEST(NifOsgTextureTransformTest, aRotationOfMoreThanATurnIsTheSameAsWhatIsLeftOfIt)
        {
            expectSame(rotation((512.f + 3.5f) * sTableStep), rotation(3.5f * sTableStep));
        }

        TEST(NifOsgTextureTransformTest, aRotationThatIsNoNumberTurnsNothing)
        {
            expectSame(rotation(std::numeric_limits<float>::quiet_NaN()), osg::Matrixf::identity());
            expectSame(rotation(std::numeric_limits<float>::infinity()), osg::Matrixf::identity());
        }

        TEST(NifOsgTextureTransformTest, theStepsOfTheRotationDoNotTouchTheOtherMembers)
        {
            // Within one table entry the translation still moves the picture smoothly.
            const osg::Matrixf a
                = TextureTransformController::makeMatrix(Values{ 1.f, 2.f, 3.2f * sTableStep, 0.5f, -0.75f });
            const osg::Matrixf b
                = TextureTransformController::makeMatrix(Values{ 1.01f, 2.f, 3.4f * sTableStep, 0.5f, -0.75f });
            const osg::Vec3f moved = osg::Vec3f(0.5f, 0.5f, 0.f) * b - osg::Vec3f(0.5f, 0.5f, 0.f) * a;
            const float angle = 3.f * sTableStep;
            EXPECT_NEAR(moved.x(), 0.5f * -0.01f * std::cos(angle), 1e-5f);
            EXPECT_NEAR(moved.y(), -0.75f * 0.01f * std::sin(angle), 1e-5f);
        }

        TEST(NifOsgTextureTransformTest, composesScaleRotationAndTranslationInThatOrder)
        {
            const float angle = 24.f * sTableStep;
            const osg::Matrixf matrix
                = TextureTransformController::makeMatrix(Values{ 2.f, 3.f, 24.5f * sTableStep, 0.5f, -1.f });
            // (0.7, 0.4) less the centre, moved by (-2, 3), turned by -angle, scaled, and the centre again
            const float u = 0.2f - 2.f;
            const float v = -0.1f + 3.f;
            const float turnedU = std::cos(angle) * u + std::sin(angle) * v;
            const float turnedV = -std::sin(angle) * u + std::cos(angle) * v;
            expectNear(transformed(matrix, 0.7f, 0.4f), 0.5f + 0.5f * turnedU, 0.5f - turnedV);
        }

        TEST(NifOsgTextureTransformTest, membersWithoutATrackAreThoseOfAnUntransformedTexture)
        {
            FloatTrack scaleV({ { 0.f, 1.f }, { 1.f, 3.f } });
            TextureTransformController controller;
            ASSERT_TRUE(controller.setMember(TextureTransformController::ScaleV, &scaleV.mInterp));
            const Values values = controller.getValues(0.5f);
            EXPECT_EQ(values[TextureTransformController::TranslateU], 0.f);
            EXPECT_EQ(values[TextureTransformController::TranslateV], 0.f);
            EXPECT_EQ(values[TextureTransformController::Rotate], 0.f);
            EXPECT_EQ(values[TextureTransformController::ScaleU], 1.f);
            EXPECT_NEAR(values[TextureTransformController::ScaleV], 2.f, 1e-5f);
        }

        // A float track as a compressed B-spline: control points in a pool other tracks share.
        struct FloatSpline
        {
            Nif::NiBSplineData mData;
            Nif::NiBSplineBasisData mBasis;
            Nif::NiBSplineCompFloatInterpolator mInterp;

            FloatSpline(const std::vector<float>& values, float offset, float halfRange)
            {
                mBasis.mNumControlPoints = static_cast<std::uint32_t>(values.size());
                mData.mCompactControlPoints = { 111, 222, 333 };
                for (float value : values)
                    mData.mCompactControlPoints.push_back(
                        static_cast<std::int16_t>((value - offset) / halfRange * 32767.f));
                mInterp.mRecordType = Nif::RC_NiBSplineCompFloatInterpolator;
                mInterp.mStartTime = 0.f;
                mInterp.mStopTime = 2.f;
                mInterp.mSplineData = Nif::NiBSplineDataPtr(&mData);
                mInterp.mBasisData = Nif::NiBSplineBasisDataPtr(&mBasis);
                mInterp.mHandle = 3;
                mInterp.mValue = -3.4028235e38f;
                mInterp.mOffset = offset;
                mInterp.mHalfRange = halfRange;
            }
        };

        TEST(NifOsgTextureTransformTest, readsASplinedTrack)
        {
            // Control points that all hold one value give that value at any time...
            FloatSpline level({ 0.75f, 0.75f, 0.75f, 0.75f, 0.75f }, 0.5f, 0.5f);
            TextureTransformController controller;
            ASSERT_TRUE(controller.setMember(TextureTransformController::ScaleU, &level.mInterp));
            EXPECT_NEAR(controller.getValues(0.f)[TextureTransformController::ScaleU], 0.75f, 1e-4f);
            EXPECT_NEAR(controller.getValues(1.3f)[TextureTransformController::ScaleU], 0.75f, 1e-4f);
            // ...and a ramp begins at its first control point and ends at its last.
            FloatSpline ramp({ 0.f, 0.25f, 0.5f, 0.75f, 1.f }, 0.5f, 0.5f);
            ASSERT_TRUE(controller.setMember(TextureTransformController::ScaleV, &ramp.mInterp));
            EXPECT_NEAR(controller.getValues(0.f)[TextureTransformController::ScaleV], 0.f, 1e-3f);
            EXPECT_NEAR(controller.getValues(2.f)[TextureTransformController::ScaleV], 1.f, 1e-3f);
            const float middle = controller.getValues(1.f)[TextureTransformController::ScaleV];
            EXPECT_GT(middle, 0.3f);
            EXPECT_LT(middle, 0.7f);
        }

        TEST(NifOsgTextureTransformTest, refusesASplinedTrackItCannotSample)
        {
            TextureTransformController controller;
            // A cubic spline needs four control points.
            FloatSpline few({ 1.f, 2.f, 3.f }, 2.f, 1.f);
            EXPECT_FALSE(controller.setMember(TextureTransformController::ScaleU, &few.mInterp));
            // Control points that begin past the end of the pool, or run off it.
            FloatSpline beyond({ 1.f, 2.f, 3.f, 4.f }, 2.f, 2.f);
            beyond.mInterp.mHandle = 400;
            EXPECT_FALSE(controller.setMember(TextureTransformController::ScaleU, &beyond.mInterp));
            beyond.mInterp.mHandle = 5;
            EXPECT_FALSE(controller.setMember(TextureTransformController::ScaleU, &beyond.mInterp));
            // No pool, no basis.
            FloatSpline bare({ 1.f, 2.f, 3.f, 4.f }, 2.f, 2.f);
            bare.mInterp.mSplineData = Nif::NiBSplineDataPtr(nullptr);
            EXPECT_FALSE(controller.setMember(TextureTransformController::ScaleU, &bare.mInterp));
            FloatSpline baseless({ 1.f, 2.f, 3.f, 4.f }, 2.f, 2.f);
            baseless.mInterp.mBasisData = Nif::NiBSplineBasisDataPtr(nullptr);
            EXPECT_FALSE(controller.setMember(TextureTransformController::ScaleU, &baseless.mInterp));
            EXPECT_EQ(controller.getValues(0.f)[TextureTransformController::ScaleU], 1.f);
        }

        TEST(NifOsgTextureTransformTest, aSplinedTrackThatIsNotSplinedHoldsItsOwnValue)
        {
            FloatSpline constant({ 1.f, 2.f, 3.f, 4.f }, 2.f, 2.f);
            constant.mInterp.mHandle = 0xFFFF;
            constant.mInterp.mValue = 0.4f;
            TextureTransformController controller;
            ASSERT_TRUE(controller.setMember(TextureTransformController::ScaleU, &constant.mInterp));
            EXPECT_EQ(controller.getValues(0.f)[TextureTransformController::ScaleU], 0.4f);
            EXPECT_EQ(controller.getValues(1.7f)[TextureTransformController::ScaleU], 0.4f);
            // With a value nobody set it is no track at all.
            constant.mInterp.mValue = -3.4028235e38f;
            TextureTransformController other;
            EXPECT_FALSE(other.setMember(TextureTransformController::ScaleU, &constant.mInterp));
            EXPECT_EQ(other.getValues(0.f)[TextureTransformController::ScaleU], 1.f);
        }

        TEST(NifOsgTextureTransformTest, aKeyedTrackWithoutKeysHoldsItsOwnValue)
        {
            FloatTrack constant({});
            constant.mInterp.mDefaultValue = 2.5f;
            TextureTransformController controller;
            ASSERT_TRUE(controller.setMember(TextureTransformController::TranslateU, &constant.mInterp));
            EXPECT_EQ(controller.getValues(3.f)[TextureTransformController::TranslateU], 2.5f);
            // The lowest float is what a value holds that nobody set: no track, and the member stays as it was.
            FloatTrack unset({});
            TextureTransformController other;
            EXPECT_FALSE(other.setMember(TextureTransformController::ScaleU, &unset.mInterp));
            EXPECT_EQ(other.getValues(0.f)[TextureTransformController::ScaleU], 1.f);
            // The data block may be missing altogether.
            unset.mInterp.mData = Nif::NiFloatDataPtr(nullptr);
            unset.mInterp.mDefaultValue = 0.25f;
            ASSERT_TRUE(other.setMember(TextureTransformController::ScaleU, &unset.mInterp));
            EXPECT_EQ(other.getValues(0.f)[TextureTransformController::ScaleU], 0.25f);
        }

        TEST(NifOsgTextureTransformTest, refusesAnInterpolatorThatIsNoFloatTrack)
        {
            Nif::NiTransformInterpolator transform;
            transform.mRecordType = Nif::RC_NiTransformInterpolator;
            TextureTransformController controller;
            EXPECT_FALSE(controller.setMember(TextureTransformController::ScaleV, &transform));
            EXPECT_FALSE(controller.setMember(TextureTransformController::ScaleV, nullptr));
            EXPECT_EQ(controller.getValues(0.f)[TextureTransformController::ScaleV], 1.f);
        }

        TEST(NifOsgTextureTransformTest, putsItsMatrixOnTheBaseTextureOfTheStateItIsGiven)
        {
            FloatTrack translateU({ { 0.f, 0.f }, { 2.f, 1.f } });
            TextureTransformController controller;
            ASSERT_TRUE(controller.setMember(TextureTransformController::TranslateU, &translateU.mInterp));
            auto time = std::make_shared<FixedTime>();
            time->mValue = 1.f;
            controller.setSource(time);

            osg::ref_ptr<osg::StateSet> stateset = new osg::StateSet;
            controller.setDefaults(stateset);
            controller.apply(stateset, nullptr);

            const auto* texMat
                = dynamic_cast<const osg::TexMat*>(stateset->getTextureAttribute(0, osg::StateAttribute::TEXMAT));
            ASSERT_NE(texMat, nullptr);
            expectNear(transformed(osg::Matrixf(texMat->getMatrix()), 0.f, 0.f), -0.5f, 0.f);
        }

        // Each copy of the state it writes to needs a matrix of its own: the two take turns between frames.
        TEST(NifOsgTextureTransformTest, givesEveryStateAMatrixOfItsOwn)
        {
            TextureTransformController controller;
            osg::ref_ptr<osg::StateSet> first = new osg::StateSet;
            osg::ref_ptr<osg::StateSet> second = new osg::StateSet;
            controller.setDefaults(first);
            controller.setDefaults(second);
            EXPECT_NE(first->getTextureAttribute(0, osg::StateAttribute::TEXMAT),
                second->getTextureAttribute(0, osg::StateAttribute::TEXMAT));
        }

        TEST(NifOsgSelfIlluminationTest, isTheColourOfTheTrackTimesTheEmissiveMultiple)
        {
            const ColourSpline spline({ 0.03f, 0.03f, 0.03f, 0.03f, 0.03f, 0.03f }, 0.0323f, 0.0098f);
            SelfIlluminationController controller;
            ASSERT_TRUE(controller.setData(&spline.mInterp));
            controller.setEmissiveMultiple(30.f);
            const osg::Vec3f value = controller.getValue(1.f);
            EXPECT_NEAR(value.x(), 0.9f, 1e-3f);
            EXPECT_NEAR(value.y(), 0.9f, 1e-3f);
            EXPECT_NEAR(value.z(), 0.9f, 1e-3f);
        }

        TEST(NifOsgSelfIlluminationTest, aTrackThatIsNotSplinedHoldsItsOwnColour)
        {
            ColourSpline spline({ 0.03f, 0.03f, 0.03f, 0.03f }, 0.0323f, 0.0098f);
            spline.mInterp.mHandle = 0xFFFF;
            spline.mInterp.mValue = osg::Vec3f(0.1f, 0.2f, 0.3f);
            SelfIlluminationController controller;
            ASSERT_TRUE(controller.setData(&spline.mInterp));
            controller.setEmissiveMultiple(2.f);
            const osg::Vec3f value = controller.getValue(1.f);
            EXPECT_NEAR(value.x(), 0.2f, 1e-5f);
            EXPECT_NEAR(value.y(), 0.4f, 1e-5f);
            EXPECT_NEAR(value.z(), 0.6f, 1e-5f);
            // A colour nobody set is no track.
            spline.mInterp.mValue = osg::Vec3f(-3.4028235e38f, -3.4028235e38f, -3.4028235e38f);
            SelfIlluminationController other;
            EXPECT_FALSE(other.setData(&spline.mInterp));
        }

        TEST(NifOsgSelfIlluminationTest, refusesASplinedTrackItCannotSample)
        {
            SelfIlluminationController controller;
            ColourSpline few({ 0.03f, 0.03f, 0.03f }, 0.0323f, 0.0098f);
            EXPECT_FALSE(controller.setData(&few.mInterp));
            ColourSpline beyond({ 0.03f, 0.03f, 0.03f, 0.03f }, 0.0323f, 0.0098f);
            beyond.mInterp.mHandle = 3;
            EXPECT_FALSE(controller.setData(&beyond.mInterp));
        }

        TEST(NifOsgSelfIlluminationTest, followsTheControlPointsOfTheTrack)
        {
            const ColourSpline spline({ 0.02f, 0.02f, 0.02f, 0.04f, 0.04f, 0.04f, 0.04f }, 0.03f, 0.01f);
            SelfIlluminationController controller;
            ASSERT_TRUE(controller.setData(&spline.mInterp));
            EXPECT_NEAR(controller.getValue(0.f).x(), 0.02f, 1e-4f);
            EXPECT_NEAR(controller.getValue(2.f).x(), 0.04f, 1e-4f);
            EXPECT_GT(controller.getValue(1.f).x(), 0.025f);
            EXPECT_LT(controller.getValue(1.f).x(), 0.04f);
        }

        TEST(NifOsgSelfIlluminationTest, readsKeyedColoursAsWell)
        {
            Nif::NiPosData data;
            auto map = std::make_shared<Nif::Vector3KeyMap>();
            map->mInterpolationType = Nif::InterpolationType_Linear;
            map->mKeys.emplace_back(0.f, Nif::KeyT<osg::Vec3f>{ osg::Vec3f(0.f, 0.f, 0.f), {}, {} });
            map->mKeys.emplace_back(1.f, Nif::KeyT<osg::Vec3f>{ osg::Vec3f(1.f, 0.5f, 0.f), {}, {} });
            data.mKeyList = std::move(map);
            Nif::NiPoint3Interpolator interp;
            interp.mRecordType = Nif::RC_NiPoint3Interpolator;
            interp.mData = Nif::NiPosDataPtr(&data);
            SelfIlluminationController controller;
            ASSERT_TRUE(controller.setData(&interp));
            controller.setEmissiveMultiple(2.f);
            const osg::Vec3f value = controller.getValue(0.5f);
            EXPECT_NEAR(value.x(), 1.f, 1e-5f);
            EXPECT_NEAR(value.y(), 0.5f, 1e-5f);
            EXPECT_NEAR(value.z(), 0.f, 1e-5f);
        }

        TEST(NifOsgSelfIlluminationTest, writesTheUniformTheShaderMultipliesTheTextureBy)
        {
            const ColourSpline spline({ 0.03f, 0.03f, 0.03f, 0.03f }, 0.03f, 0.01f);
            SelfIlluminationController controller;
            ASSERT_TRUE(controller.setData(&spline.mInterp));
            controller.setEmissiveMultiple(10.f);
            controller.setSource(std::make_shared<FixedTime>());

            osg::ref_ptr<osg::StateSet> stateset = new osg::StateSet;
            controller.setDefaults(stateset);
            controller.apply(stateset, nullptr);

            const osg::Uniform* uniform = stateset->getUniform("selfIllumination");
            ASSERT_NE(uniform, nullptr);
            osg::Vec3f value;
            ASSERT_TRUE(uniform->get(value));
            EXPECT_NEAR(value.x(), 0.3f, 1e-3f);
        }

        // A sequence named "Idle" over [0, 2] that animates the screen of a securitron the way mtidle.kf does:
        // texture transform members and the self-illumination of the shape "Screen01:0".
        struct ScreenSequence
        {
            FloatTrack mScaleV{ { 0.f, 1.f }, { 2.f, 2.f } };
            FloatTrack mTranslateU{ { 0.f, 0.f }, { 2.f, 4.f } };
            ColourSpline mIllum{ { 0.03f, 0.03f, 0.03f, 0.03f }, 0.03f, 0.01f };
            Nif::NiTransformInterpolator mBone;
            Nif::NiControllerSequence mSequence;

            ScreenSequence()
            {
                mBone.mRecordType = Nif::RC_NiTransformInterpolator;
                mBone.mDefaultValue.mTranslation = osg::Vec3f(1.f, 2.f, 3.f);
                mBone.mDefaultValue.mRotation = osg::Quat(0.f, 0.f, 0.f, 1.f);
                mBone.mDefaultValue.mScale = 1.f;
                mBone.mData = Nif::NiKeyframeDataPtr(nullptr);

                mSequence.mRecordType = Nif::RC_NiControllerSequence;
                mSequence.mName = "Idle";
                mSequence.mStartTime = 0.f;
                mSequence.mStopTime = 2.f;
                mSequence.mFrequency = 1.f;
                mSequence.mTextKeys = Nif::ExtraPtr(nullptr);

                add("Bip01 Head", "", "NiTransformController", "", &mBone);
                add("Screen01:0", "NiTexturingProperty", "NiTextureTransformController", "0-0-TT_SCALE_V",
                    &mScaleV.mInterp);
                add("Screen01:0", "NiTexturingProperty", "NiTextureTransformController", "0-0-TT_TRANSLATE_U",
                    &mTranslateU.mInterp);
                add("Screen01:0", "NiMaterialProperty", "NiMaterialColorController", "SELF_ILLUM", &mIllum.mInterp);
            }

            void add(const std::string& node, const std::string& property, const std::string& controller,
                const std::string& variable, Nif::NiInterpolator* interpolator)
            {
                Nif::ControlledBlock block;
                block.mNodeName = node;
                block.mPropertyType = property;
                block.mControllerType = controller;
                block.mControllerId = variable;
                block.mInterpolator = Nif::NiInterpolatorPtr(interpolator);
                mSequence.mControlledBlocks.push_back(block);
            }

            osg::ref_ptr<SceneUtil::KeyframeHolder> load(std::uint32_t version = Nif::NIFFile::VER_BGS,
                std::uint32_t bethVersion = Nif::NIFFile::BethVersion::BETHVER_FO3)
            {
                Nif::NIFFile file(testKf);
                file.mVersion = version;
                file.mBethVersion = bethVersion;
                file.mRoots.push_back(&mSequence);
                osg::ref_ptr<SceneUtil::KeyframeHolder> holder = new SceneUtil::KeyframeHolder;
                Loader::loadKf(Nif::FileView(file), *holder);
                return holder;
            }
        };

        template <class T>
        const T* findStateController(const SceneUtil::KeyframeHolder& holder, std::string_view node)
        {
            for (const auto& [name, controller] : holder.mStateControllers)
                if (name == node)
                    if (const T* found = dynamic_cast<const T*>(controller.get()))
                        return found;
            return nullptr;
        }

        TEST(NifOsgStateTrackLoaderTest, loadsTheTextureTransformOfAShapeAsOneController)
        {
            ScreenSequence sequence;
            const auto holder = sequence.load();

            const auto* transform = findStateController<TextureTransformController>(*holder, "Screen01:0");
            ASSERT_NE(transform, nullptr);
            const Values values = transform->getValues(1.f);
            EXPECT_NEAR(values[TextureTransformController::ScaleV], 1.5f, 1e-5f);
            EXPECT_NEAR(values[TextureTransformController::TranslateU], 2.f, 1e-5f);
            EXPECT_EQ(values[TextureTransformController::ScaleU], 1.f);
        }

        TEST(NifOsgStateTrackLoaderTest, loadsTheSelfIlluminationOfAShape)
        {
            ScreenSequence sequence;
            const auto holder = sequence.load();

            const auto* illum = findStateController<SelfIlluminationController>(*holder, "Screen01:0");
            ASSERT_NE(illum, nullptr);
            EXPECT_NEAR(illum->getValue(1.f).x(), 0.03f, 1e-4f);
            EXPECT_EQ(holder->mStateControllers.size(), 2u);
        }

        // The shape is no bone: nothing looks for it in the skeleton.
        TEST(NifOsgStateTrackLoaderTest, keepsShapeTracksOutOfTheBoneControllers)
        {
            ScreenSequence sequence;
            const auto holder = sequence.load();
            EXPECT_EQ(holder->mKeyframeControllers.size(), 1u);
            EXPECT_TRUE(holder->mKeyframeControllers.contains("Bip01 Head"));
        }

        TEST(NifOsgStateTrackLoaderTest, runsTheTracksOnTheTimeOfTheSequence)
        {
            ScreenSequence sequence;
            const auto holder = sequence.load();
            const auto* transform = findStateController<TextureTransformController>(*holder, "Screen01:0");
            ASSERT_NE(transform, nullptr);

            osg::ref_ptr<TextureTransformController> copy = osg::clone(transform, osg::CopyOp::SHALLOW_COPY);
            auto time = std::make_shared<FixedTime>();
            time->mValue = 1.f;
            copy->setSource(time);
            osg::ref_ptr<osg::StateSet> stateset = new osg::StateSet;
            copy->setDefaults(stateset);
            copy->apply(stateset, nullptr);
            const auto* texMat
                = dynamic_cast<const osg::TexMat*>(stateset->getTextureAttribute(0, osg::StateAttribute::TEXMAT));
            ASSERT_NE(texMat, nullptr);
            // translate U 2 (taken off the coordinate), scale V 1.5
            expectNear(transformed(osg::Matrixf(texMat->getMatrix()), 0.5f, 1.f), -1.5f, 1.25f);
        }

        // All 1,309 texture transform controllers of FalloutNV's mesh archive are on the base map; a block
        // that names another map is not what the controller was written for.
        TEST(NifOsgStateTrackLoaderTest, leavesTheTransformOfAnotherTextureAlone)
        {
            ScreenSequence sequence;
            FloatTrack other({ { 0.f, 5.f } });
            sequence.add("ScreenStatic:0", "NiTexturingProperty", "NiTextureTransformController", "0-4-TT_SCALE_U",
                &other.mInterp);
            sequence.add("ScreenStatic:0", "NiTexturingProperty", "NiTextureTransformController", "1-0-TT_SCALE_U",
                &other.mInterp);
            sequence.add("ScreenStatic:0", "NiTexturingProperty", "NiTextureTransformController", "0-0-TT_SHEAR",
                &other.mInterp);
            const auto holder = sequence.load();
            EXPECT_EQ(findStateController<TextureTransformController>(*holder, "ScreenStatic:0"), nullptr);
            EXPECT_EQ(holder->mStateControllers.size(), 2u);
        }

        TEST(NifOsgStateTrackLoaderTest, leavesTheOtherMaterialColoursAlone)
        {
            ScreenSequence sequence;
            sequence.add(
                "Light:0", "NiMaterialProperty", "NiMaterialColorController", "SPEC", &sequence.mIllum.mInterp);
            const auto holder = sequence.load();
            EXPECT_EQ(findStateController<SelfIlluminationController>(*holder, "Light:0"), nullptr);
        }

        // Only Fallout: New Vegas' files were surveyed for what these tracks mean.
        TEST(NifOsgStateTrackLoaderTest, leavesTheShapeTracksOfOtherGamesAlone)
        {
            ScreenSequence sequence;
            EXPECT_TRUE(sequence.load(Nif::NIFFile::VER_OB, 11)->mStateControllers.empty());
            EXPECT_TRUE(sequence.load(Nif::NIFFile::VER_BGS, Nif::NIFFile::BethVersion::BETHVER_SKY)
                            ->mStateControllers.empty());
        }
    }
}
