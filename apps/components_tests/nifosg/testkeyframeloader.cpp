#include <components/nifosg/nifloader.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include <components/nif/controller.hpp>
#include <components/nif/data.hpp>
#include <components/nif/extra.hpp>
#include <components/nif/niffile.hpp>
#include <components/sceneutil/keyframe.hpp>

namespace NifOsg
{
    namespace
    {
        constexpr VFS::Path::NormalizedView testKf("test.kf");

        // A NiControllerSequence named "Idle" over [0.5, 2.5] with one
        // constant-transform block on "Bip01 Spine". Records live on the
        // fixture; record pointers point at them (components-tests convention).
        struct SequenceFixture
        {
            Nif::NiTransformInterpolator mInterp;
            Nif::NiTextKeyExtraData mTextKeys;
            Nif::NiControllerSequence mSequence;

            SequenceFixture()
            {
                mInterp.mRecordType = Nif::RC_NiTransformInterpolator;
                mInterp.mDefaultValue.mTranslation = osg::Vec3f(1.f, 2.f, 3.f);
                mInterp.mDefaultValue.mRotation = osg::Quat(0.f, 0.f, 0.f, 1.f);
                mInterp.mDefaultValue.mScale = 1.f;
                mInterp.mData = Nif::NiKeyframeDataPtr(nullptr);

                mTextKeys.mRecordType = Nif::RC_NiTextKeyExtraData;
                mTextKeys.mNext = Nif::ExtraPtr(nullptr);
                mTextKeys.mList = { { 0.5f, "start" }, { 2.f, "EndLoop" }, { 2.5f, "end" } };

                mSequence.mRecordType = Nif::RC_NiControllerSequence;
                mSequence.mName = "Idle";
                mSequence.mStartTime = 0.5f;
                mSequence.mStopTime = 2.5f;
                mSequence.mFrequency = 1.f;
                mSequence.mTextKeys = Nif::ExtraPtr(&mTextKeys);

                Nif::ControlledBlock block;
                block.mNodeName = "Bip01 Spine";
                block.mInterpolator = Nif::NiInterpolatorPtr(&mInterp);
                mSequence.mControlledBlocks.push_back(block);
            }
        };

        bool hasTextKey(const SceneUtil::TextKeyMap& keys, float time, std::string_view text)
        {
            return std::any_of(keys.begin(), keys.end(),
                [&](const auto& entry) { return std::abs(entry.first - time) < 1e-4f && entry.second == text; });
        }

        TEST(NifOsgKeyframeLoaderTest, loadsControllerSequenceIntoHolder)
        {
            SequenceFixture fixture;
            Nif::NIFFile file(testKf);
            file.mRoots.push_back(&fixture.mSequence);

            SceneUtil::KeyframeHolder holder;
            Loader::loadKf(Nif::FileView(file), holder);

            ASSERT_EQ(holder.mKeyframeControllers.size(), 1u);
            const auto it = holder.mKeyframeControllers.find("Bip01 Spine");
            ASSERT_NE(it, holder.mKeyframeControllers.end());
            // Constant default transform: translation is available at any time.
            EXPECT_EQ(it->second->getTranslation(1.f), osg::Vec3f(1.f, 2.f, 3.f));

            EXPECT_TRUE(hasTextKey(holder.mTextKeys, 0.5f, "idle: start"));
            EXPECT_TRUE(hasTextKey(holder.mTextKeys, 2.5f, "idle: stop"));
            EXPECT_TRUE(hasTextKey(holder.mTextKeys, 0.5f, "idle: loop start"));
            EXPECT_TRUE(hasTextKey(holder.mTextKeys, 2.f, "idle: loop stop"));
        }

        TEST(NifOsgKeyframeLoaderTest, skipsUnsupportedInterpolatorsAndEmptyNodeNames)
        {
            SequenceFixture fixture;
            Nif::NiFloatInterpolator floatInterp;
            floatInterp.mRecordType = Nif::RC_NiFloatInterpolator;
            Nif::ControlledBlock visBlock;
            visBlock.mNodeName = "HeadAnims:0";
            visBlock.mInterpolator = Nif::NiInterpolatorPtr(&floatInterp);
            fixture.mSequence.mControlledBlocks.push_back(visBlock);
            Nif::ControlledBlock nameless;
            nameless.mNodeName.clear();
            nameless.mInterpolator = Nif::NiInterpolatorPtr(&fixture.mInterp);
            fixture.mSequence.mControlledBlocks.push_back(nameless);

            Nif::NIFFile file(testKf);
            file.mRoots.push_back(&fixture.mSequence);
            SceneUtil::KeyframeHolder holder;
            Loader::loadKf(Nif::FileView(file), holder);

            EXPECT_EQ(holder.mKeyframeControllers.size(), 1u);
            EXPECT_TRUE(holder.mKeyframeControllers.contains("Bip01 Spine"));
        }

        TEST(NifOsgKeyframeLoaderTest, samplesBSplineBlockThroughTheController)
        {
            SequenceFixture fixture;
            Nif::NiBSplineData splineData;
            Nif::NiBSplineBasisData basisData;
            basisData.mNumControlPoints = 4;
            for (int i = 0; i < 4; ++i)
            {
                // Constant translation (6, 0, 0) with halfRange 12.
                splineData.mCompactControlPoints.push_back(16384); // ~0.5 * 12
                splineData.mCompactControlPoints.push_back(0);
                splineData.mCompactControlPoints.push_back(0);
            }
            Nif::NiBSplineCompTransformInterpolator splineInterp;
            splineInterp.mRecordType = Nif::RC_NiBSplineCompTransformInterpolator;
            splineInterp.mStartTime = 0.5f;
            splineInterp.mStopTime = 2.5f;
            splineInterp.mSplineData = Nif::NiBSplineDataPtr(&splineData);
            splineInterp.mBasisData = Nif::NiBSplineBasisDataPtr(&basisData);
            splineInterp.mTranslationHandle = 0;
            splineInterp.mRotationHandle = 0xFFFF;
            splineInterp.mScaleHandle = 0xFFFF;
            splineInterp.mTranslationOffset = 0.f;
            splineInterp.mTranslationHalfRange = 12.f;
            splineInterp.mRotationOffset = 0.f;
            splineInterp.mRotationHalfRange = 0.f;
            splineInterp.mScaleOffset = 0.f;
            splineInterp.mScaleHalfRange = 0.f;

            Nif::ControlledBlock splineBlock;
            splineBlock.mNodeName = "Bip01 Head";
            splineBlock.mInterpolator = Nif::NiInterpolatorPtr(&splineInterp);
            fixture.mSequence.mControlledBlocks.push_back(splineBlock);

            Nif::NIFFile file(testKf);
            file.mRoots.push_back(&fixture.mSequence);
            SceneUtil::KeyframeHolder holder;
            Loader::loadKf(Nif::FileView(file), holder);

            const auto it = holder.mKeyframeControllers.find("Bip01 Head");
            ASSERT_NE(it, holder.mKeyframeControllers.end());
            EXPECT_NEAR(it->second->getTranslation(1.5f).x(), 16384.f / 32767.f * 12.f, 0.01f);
        }

        // FNV kf sequences declare Bip01 as their accumulation root and leave it
        // to the engine: vanilla pins it at the actor origin and turns its motion
        // into actor displacement, with the standing height carried by
        // "Bip01 NonAccum". Left at the skeleton's rest transform (z 67.77) the
        // whole rig hovers, so the loader must pin an unanimated accum root with
        // a constant zero-translation track.
        TEST(NifOsgKeyframeLoaderTest, pinsUnanimatedAccumRootTranslationAtOrigin)
        {
            SequenceFixture fixture;
            fixture.mSequence.mAccumRootName = "Bip01";

            Nif::NIFFile file(testKf);
            file.mRoots.push_back(&fixture.mSequence);
            SceneUtil::KeyframeHolder holder;
            Loader::loadKf(Nif::FileView(file), holder);

            EXPECT_EQ(holder.mKeyframeControllers.size(), 2u);
            const auto it = holder.mKeyframeControllers.find("Bip01");
            ASSERT_NE(it, holder.mKeyframeControllers.end());
            EXPECT_EQ(it->second->getTranslation(1.f), osg::Vec3f(0.f, 0.f, 0.f));
        }

        TEST(NifOsgKeyframeLoaderTest, keepsAccumRootTrackWhenSequenceAnimatesIt)
        {
            SequenceFixture fixture;
            fixture.mSequence.mAccumRootName = "Bip01";
            Nif::NiTransformInterpolator rootInterp;
            rootInterp.mRecordType = Nif::RC_NiTransformInterpolator;
            rootInterp.mDefaultValue.mTranslation = osg::Vec3f(5.f, 6.f, 7.f);
            rootInterp.mDefaultValue.mRotation = osg::Quat(0.f, 0.f, 0.f, 1.f);
            rootInterp.mDefaultValue.mScale = 1.f;
            rootInterp.mData = Nif::NiKeyframeDataPtr(nullptr);
            Nif::ControlledBlock rootBlock;
            rootBlock.mNodeName = "Bip01";
            rootBlock.mInterpolator = Nif::NiInterpolatorPtr(&rootInterp);
            fixture.mSequence.mControlledBlocks.push_back(rootBlock);

            Nif::NIFFile file(testKf);
            file.mRoots.push_back(&fixture.mSequence);
            SceneUtil::KeyframeHolder holder;
            Loader::loadKf(Nif::FileView(file), holder);

            EXPECT_EQ(holder.mKeyframeControllers.size(), 2u);
            const auto it = holder.mKeyframeControllers.find("Bip01");
            ASSERT_NE(it, holder.mKeyframeControllers.end());
            EXPECT_EQ(it->second->getTranslation(1.f), osg::Vec3f(5.f, 6.f, 7.f));
        }

        TEST(NifOsgKeyframeLoaderTest, sequenceWithoutUsableBlocksYieldsEmptyHolder)
        {
            SequenceFixture fixture;
            fixture.mSequence.mControlledBlocks.clear();
            Nif::NIFFile file(testKf);
            file.mRoots.push_back(&fixture.mSequence);
            SceneUtil::KeyframeHolder holder;
            Loader::loadKf(Nif::FileView(file), holder);
            EXPECT_TRUE(holder.mKeyframeControllers.empty());
        }

        TEST(NifOsgKeyframeLoaderTest, fileWithNoSequenceRootYieldsEmptyHolder)
        {
            Nif::NIFFile file(testKf);
            file.mRoots.push_back(nullptr);
            SceneUtil::KeyframeHolder holder;
            Loader::loadKf(Nif::FileView(file), holder);
            EXPECT_TRUE(holder.mTextKeys.empty());
            EXPECT_TRUE(holder.mKeyframeControllers.empty());
        }
    }
}
