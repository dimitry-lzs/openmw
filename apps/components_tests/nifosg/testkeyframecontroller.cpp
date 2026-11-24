#include <components/nifosg/controller.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <components/nif/controller.hpp>
#include <components/nif/data.hpp>

namespace NifOsg
{
    namespace
    {
        constexpr float sUnusedComponent = -3.4028235e+38f; // Gamebryo's -FLT_MAX sentinel

        struct FixedTime : SceneUtil::ControllerSource
        {
            float mValue = 0.f;
            float getValue(osg::NodeVisitor*) override { return mValue; }
        };

        // A cubic-capable B-spline interpolator whose translation channel is a
        // constant, with the rotation and scale channels left unsplined so the
        // static transform beside the handles supplies them, as Gamebryo
        // evaluates such a track for any bone.
        struct BSplineFixture
        {
            Nif::NiBSplineData mData;
            Nif::NiBSplineBasisData mBasis;
            Nif::NiBSplineCompTransformInterpolator mInterp;

            BSplineFixture()
            {
                mBasis.mNumControlPoints = 4;
                for (int i = 0; i < 4; ++i)
                {
                    mData.mCompactControlPoints.push_back(16384); // x = halfRange / 2
                    mData.mCompactControlPoints.push_back(0);
                    mData.mCompactControlPoints.push_back(0);
                }
                mInterp.mStartTime = 0.f;
                mInterp.mStopTime = 1.f;
                mInterp.mSplineData = Nif::NiBSplineDataPtr(&mData);
                mInterp.mBasisData = Nif::NiBSplineBasisDataPtr(&mBasis);
                mInterp.mTranslationHandle = 0;
                mInterp.mRotationHandle = 0xFFFF;
                mInterp.mScaleHandle = 0xFFFF;
                mInterp.mTranslationOffset = 0.f;
                mInterp.mTranslationHalfRange = 10.f;
                mInterp.mRotationOffset = 0.f;
                mInterp.mRotationHalfRange = 0.f;
                mInterp.mScaleOffset = 0.f;
                mInterp.mScaleHalfRange = 0.f;
                // Splined channels carry the sentinel in the static transform;
                // unsplined ones carry their constant.
                mInterp.mValue.mTranslation = osg::Vec3f(sUnusedComponent, sUnusedComponent, sUnusedComponent);
                mInterp.mValue.mRotation = osg::Quat(0.f, 0.f, 0.f, 1.f);
                mInterp.mValue.mScale = 1.f;
            }
        };

        SceneUtil::KeyframeController::KfTransform sample(KeyframeController& controller, float time)
        {
            auto source = std::make_shared<FixedTime>();
            source->mValue = time;
            controller.setSource(source);
            return controller.getCurrentTransformation(nullptr);
        }

        TEST(NifOsgKeyframeControllerTest, unsplinedBSplineRotationComesFromTheStaticTransform)
        {
            BSplineFixture fixture;
            fixture.mInterp.mValue.mRotation = osg::Quat(osg::PI_2f, osg::Vec3f(0.f, 0.f, 1.f));
            KeyframeController controller(&fixture.mInterp);
            const auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mRotation.has_value());
            EXPECT_NEAR(transform.mRotation->z(), std::sin(osg::PI_4f), 1e-5f);
            EXPECT_NEAR(transform.mRotation->w(), std::cos(osg::PI_4f), 1e-5f);
        }

        // The FNV chair enter/exit sequences pin Bip01 to identity this way; if
        // the identity is dropped the bone keeps whatever the previous sequence
        // left and the actor renders rotated for the whole animation.
        TEST(NifOsgKeyframeControllerTest, unsplinedBSplineRotationKeepsAnIdentityConstant)
        {
            BSplineFixture fixture;
            KeyframeController controller(&fixture.mInterp);
            const auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mRotation.has_value());
            EXPECT_NEAR(transform.mRotation->w(), 1.f, 1e-5f);
            EXPECT_NEAR(transform.mRotation->x(), 0.f, 1e-5f);
            EXPECT_NEAR(transform.mRotation->y(), 0.f, 1e-5f);
            EXPECT_NEAR(transform.mRotation->z(), 0.f, 1e-5f);
        }

        TEST(NifOsgKeyframeControllerTest, unsplinedBSplineScaleComesFromTheStaticTransform)
        {
            BSplineFixture fixture;
            fixture.mInterp.mValue.mScale = 0.75f;
            KeyframeController controller(&fixture.mInterp);
            const auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mScale.has_value());
            EXPECT_NEAR(*transform.mScale, 0.75f, 1e-5f);
        }

        TEST(NifOsgKeyframeControllerTest, splinedBSplineChannelIgnoresTheStaticTransform)
        {
            BSplineFixture fixture;
            KeyframeController controller(&fixture.mInterp);
            const auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mTranslation.has_value());
            // 16384/32767 * halfRange 10 == 5, not the -FLT_MAX static value.
            EXPECT_NEAR(transform.mTranslation->x(), 5.f, 0.01f);
        }

        TEST(NifOsgKeyframeControllerTest, sentinelStaticComponentsLeaveTheChannelAbsent)
        {
            BSplineFixture fixture;
            fixture.mInterp.mScaleHandle = 0xFFFFFFFF; // the 32-bit spelling of "unused"
            fixture.mInterp.mValue.mScale = sUnusedComponent;
            fixture.mInterp.mValue.mRotation = osg::Quat(0.f, 0.f, 0.f, 0.f); // degenerate
            KeyframeController controller(&fixture.mInterp);
            const auto transform = sample(controller, 0.5f);
            EXPECT_FALSE(transform.mScale.has_value());
            EXPECT_FALSE(transform.mRotation.has_value());
        }

        TEST(NifOsgKeyframeControllerTest, unsplinedBSplineTranslationComesFromTheStaticTransform)
        {
            BSplineFixture fixture;
            fixture.mInterp.mTranslationHandle = 0xFFFF;
            fixture.mInterp.mValue.mTranslation = osg::Vec3f(1.f, 2.f, 3.f);
            KeyframeController controller(&fixture.mInterp);
            const auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mTranslation.has_value());
            EXPECT_EQ(*transform.mTranslation, osg::Vec3f(1.f, 2.f, 3.f));
            EXPECT_EQ(controller.getTranslation(0.5f), osg::Vec3f(1.f, 2.f, 3.f));
        }

        // The walk of the female set (locomotion/female/mtforward.kf) holds the quarter turn of
        // "Bip01 NonAccum" this way, on a bone that is not the accumulation root; dropped, the
        // body is drawn a quarter turn off the way the actor walks.
        TEST(NifOsgKeyframeControllerTest, anyBoneHoldsTheConstantsBesideItsHandles)
        {
            BSplineFixture fixture;
            fixture.mInterp.mValue.mRotation = osg::Quat(osg::PI_2f, osg::Vec3f(0.f, 0.f, 1.f));
            fixture.mInterp.mValue.mScale = 0.75f;
            KeyframeController controller(&fixture.mInterp);
            EXPECT_TRUE(controller.hasRotation());
            const auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mRotation.has_value());
            EXPECT_NEAR(transform.mRotation->z(), std::sin(osg::PI_4f), 1e-5f);
            ASSERT_TRUE(transform.mScale.has_value());
            EXPECT_NEAR(*transform.mScale, 0.75f, 1e-5f);
            // The splined channel is still driven.
            ASSERT_TRUE(transform.mTranslation.has_value());
            EXPECT_NEAR(transform.mTranslation->x(), 5.f, 0.01f);
        }

        TEST(NifOsgKeyframeControllerTest, hasNoRotationWhenTheConstantIsTheSentinel)
        {
            BSplineFixture fixture;
            fixture.mInterp.mValue.mRotation
                = osg::Quat(sUnusedComponent, sUnusedComponent, sUnusedComponent, sUnusedComponent);
            KeyframeController controller(&fixture.mInterp);
            EXPECT_FALSE(controller.hasRotation());
            EXPECT_FALSE(sample(controller, 0.5f).mRotation.has_value());
        }

        TEST(NifOsgKeyframeControllerTest, rotationCanBeReplacedByAConstantOrRemoved)
        {
            BSplineFixture fixture;
            fixture.mInterp.mValue.mRotation = osg::Quat(osg::PI_2f, osg::Vec3f(0.f, 0.f, 1.f));
            KeyframeController controller(&fixture.mInterp);

            controller.setConstantRotation(osg::Quat());
            EXPECT_TRUE(controller.hasRotation());
            auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mRotation.has_value());
            EXPECT_NEAR(transform.mRotation->w(), 1.f, 1e-5f);
            EXPECT_NEAR(transform.mRotation->z(), 0.f, 1e-5f);

            controller.setConstantRotation(std::nullopt);
            EXPECT_FALSE(controller.hasRotation());
            transform = sample(controller, 0.5f);
            EXPECT_FALSE(transform.mRotation.has_value());
            // Nothing else is touched.
            ASSERT_TRUE(transform.mTranslation.has_value());
            EXPECT_NEAR(transform.mTranslation->x(), 5.f, 0.01f);
        }

        // dynamicidle_sitstool.kf: "Bip01 NonAccum" has rotation keys and no
        // translation keys, and the hip height of the seated pose is the
        // interpolator's own translation.
        struct RotationOnlyFixture
        {
            Nif::NiKeyframeData mData;
            Nif::NiTransformInterpolator mInterp;

            RotationOnlyFixture()
            {
                auto rotations = std::make_shared<Nif::QuaternionKeyMap>();
                rotations->mInterpolationType = Nif::InterpolationType_Linear;
                rotations->mKeys.emplace_back(
                    0.f, Nif::QuaternionKeyMap::KeyType{ osg::Quat(osg::PI_2f, osg::Vec3f(0.f, 0.f, 1.f)), {}, {} });
                rotations->mKeys.emplace_back(
                    1.f, Nif::QuaternionKeyMap::KeyType{ osg::Quat(osg::PI_2f, osg::Vec3f(0.f, 0.f, 1.f)), {}, {} });
                mData.mRotations = rotations;
                mInterp.mData = Nif::NiKeyframeDataPtr(&mData);
                mInterp.mDefaultValue.mTranslation = osg::Vec3f(0.f, 0.f, 54.546f);
                mInterp.mDefaultValue.mRotation = osg::Quat(0.f, 0.f, 0.f, 1.f);
                mInterp.mDefaultValue.mScale = 1.f;
            }
        };

        TEST(NifOsgKeyframeControllerTest, keylessTranslationOfAKeyedInterpolatorHoldsItsDefault)
        {
            RotationOnlyFixture fixture;
            KeyframeController controller(&fixture.mInterp);
            const auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mTranslation.has_value());
            EXPECT_EQ(*transform.mTranslation, osg::Vec3f(0.f, 0.f, 54.546f));
            // The keyed channel is still the keys, not the default beside them.
            ASSERT_TRUE(transform.mRotation.has_value());
            EXPECT_NEAR(transform.mRotation->z(), std::sin(osg::PI_4f), 1e-5f);
        }

        TEST(NifOsgKeyframeControllerTest, keylessTranslationWithASentinelDefaultStaysAbsent)
        {
            RotationOnlyFixture fixture;
            fixture.mInterp.mDefaultValue.mTranslation
                = osg::Vec3f(sUnusedComponent, sUnusedComponent, sUnusedComponent);
            KeyframeController controller(&fixture.mInterp);
            const auto transform = sample(controller, 0.5f);
            EXPECT_FALSE(transform.mTranslation.has_value());
            EXPECT_TRUE(transform.mRotation.has_value());
        }

        TEST(NifOsgKeyframeControllerTest, keyedTranslationIgnoresTheDefault)
        {
            RotationOnlyFixture fixture;
            auto translations = std::make_shared<Nif::Vector3KeyMap>();
            translations->mInterpolationType = Nif::InterpolationType_Linear;
            translations->mKeys.emplace_back(0.f, Nif::Vector3KeyMap::KeyType{ osg::Vec3f(1.f, 0.f, 0.f), {}, {} });
            translations->mKeys.emplace_back(1.f, Nif::Vector3KeyMap::KeyType{ osg::Vec3f(3.f, 0.f, 0.f), {}, {} });
            fixture.mData.mTranslations = translations;
            KeyframeController controller(&fixture.mInterp);
            const auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mTranslation.has_value());
            EXPECT_NEAR(transform.mTranslation->x(), 2.f, 1e-5f);
            EXPECT_NEAR(transform.mTranslation->z(), 0.f, 1e-5f);
        }

        // locomotion/male/mtforward.kf: "Bip01 NonAccum" has translation keys and no rotation
        // keys, and the quarter turn of the walking pose is the interpolator's own rotation.
        struct TranslationOnlyFixture
        {
            Nif::NiKeyframeData mData;
            Nif::NiTransformInterpolator mInterp;

            TranslationOnlyFixture()
            {
                auto translations = std::make_shared<Nif::Vector3KeyMap>();
                translations->mInterpolationType = Nif::InterpolationType_Linear;
                translations->mKeys.emplace_back(
                    0.f, Nif::Vector3KeyMap::KeyType{ osg::Vec3f(0.f, 0.f, 65.f), {}, {} });
                translations->mKeys.emplace_back(
                    1.f, Nif::Vector3KeyMap::KeyType{ osg::Vec3f(0.f, 0.f, 67.f), {}, {} });
                mData.mTranslations = translations;
                mInterp.mData = Nif::NiKeyframeDataPtr(&mData);
                mInterp.mDefaultValue.mTranslation = osg::Vec3f(0.f, 0.f, 0.f);
                mInterp.mDefaultValue.mRotation = osg::Quat(osg::PI_2f, osg::Vec3f(0.f, 0.f, 1.f));
                mInterp.mDefaultValue.mScale = 1.f;
            }
        };

        TEST(NifOsgKeyframeControllerTest, keylessRotationOfAKeyedInterpolatorHoldsItsDefault)
        {
            TranslationOnlyFixture fixture;
            KeyframeController controller(&fixture.mInterp);
            EXPECT_TRUE(controller.hasRotation());
            const auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mRotation.has_value());
            EXPECT_NEAR(transform.mRotation->z(), std::sin(osg::PI_4f), 1e-5f);
            EXPECT_NEAR(transform.mRotation->w(), std::cos(osg::PI_4f), 1e-5f);
            // The keyed channel is still the keys.
            ASSERT_TRUE(transform.mTranslation.has_value());
            EXPECT_NEAR(transform.mTranslation->z(), 66.f, 1e-4f);
        }

        TEST(NifOsgKeyframeControllerTest, keylessRotationWithASentinelDefaultStaysAbsent)
        {
            TranslationOnlyFixture fixture;
            fixture.mInterp.mDefaultValue.mRotation
                = osg::Quat(sUnusedComponent, sUnusedComponent, sUnusedComponent, sUnusedComponent);
            KeyframeController controller(&fixture.mInterp);
            EXPECT_FALSE(controller.hasRotation());
            const auto transform = sample(controller, 0.5f);
            EXPECT_FALSE(transform.mRotation.has_value());
            EXPECT_TRUE(transform.mTranslation.has_value());
        }

        TEST(NifOsgKeyframeControllerTest, keyedRotationIgnoresTheDefault)
        {
            RotationOnlyFixture fixture;
            fixture.mInterp.mDefaultValue.mRotation = osg::Quat(osg::PIf, osg::Vec3f(0.f, 0.f, 1.f));
            KeyframeController controller(&fixture.mInterp);
            const auto transform = sample(controller, 0.5f);
            ASSERT_TRUE(transform.mRotation.has_value());
            EXPECT_NEAR(transform.mRotation->z(), std::sin(osg::PI_4f), 1e-5f);
        }

        // Data-less NiTransformInterpolators keep working the way they did
        // before the B-spline path started sharing the same code.
        TEST(NifOsgKeyframeControllerTest, dataLessTransformInterpolatorPinsAllFiniteChannels)
        {
            Nif::NiTransformInterpolator interp;
            interp.mData = Nif::NiKeyframeDataPtr(nullptr);
            interp.mDefaultValue.mTranslation = osg::Vec3f(4.f, 5.f, 6.f);
            interp.mDefaultValue.mRotation = osg::Quat(0.f, 0.f, 0.f, 1.f);
            interp.mDefaultValue.mScale = 2.f;
            KeyframeController controller(&interp);
            const auto transform = sample(controller, 0.25f);
            ASSERT_TRUE(transform.mTranslation.has_value());
            EXPECT_EQ(*transform.mTranslation, osg::Vec3f(4.f, 5.f, 6.f));
            ASSERT_TRUE(transform.mRotation.has_value());
            EXPECT_NEAR(transform.mRotation->w(), 1.f, 1e-5f);
            ASSERT_TRUE(transform.mScale.has_value());
            EXPECT_NEAR(*transform.mScale, 2.f, 1e-5f);
        }
    }
}
