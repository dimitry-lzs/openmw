#include <components/nifosg/nifloader.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <string>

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

        struct FixedTime : SceneUtil::ControllerSource
        {
            float mValue = 1.f;
            float getValue(osg::NodeVisitor*) override { return mValue; }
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

        // The rig rests with a quarter turn on the accum root and none on its
        // "NonAccum" child, and no sequence of the game plays that way round.
        // The root is the engine's: it carries the actor's heading, and of its
        // track only the motion counts. The child states the body's turn, with
        // keys or with the constant beside a track that has none (Gamebryo
        // evaluates a track into the interpolator's own transform and applies
        // what of it is valid). So a sequence whose child states a rotation
        // needs the root at identity, whatever the root's own block says, and
        // only a sequence that leaves the child alone leaves the rest pair
        // alone. Taking the root's rest rotation for the child's constant
        // works while the two agree; in locomotion/female/mtforward.kf the
        // root is pinned to identity and the constant was dropped, and women
        // walked a quarter turn off the way they faced.
        constexpr float sUnused = std::numeric_limits<float>::lowest();
        const osg::Quat sUnusedRotation(sUnused, sUnused, sUnused, sUnused);
        const osg::Quat sQuarterTurn(osg::PI_2f, osg::Vec3f(0.f, 0.f, 1.f));

        struct ChildFixture : SequenceFixture
        {
            Nif::NiKeyframeData mChildData;
            Nif::NiTransformInterpolator mChildInterp;

            explicit ChildFixture(bool keyed, const osg::Quat& constant = osg::Quat())
            {
                mSequence.mAccumRootName = "Bip01";
                if (keyed)
                {
                    auto rotations = std::make_shared<Nif::QuaternionKeyMap>();
                    rotations->mInterpolationType = Nif::InterpolationType_Linear;
                    rotations->mKeys.emplace_back(0.5f, Nif::QuaternionKeyMap::KeyType{ sQuarterTurn, {}, {} });
                    mChildData.mRotations = rotations;
                }
                mChildInterp.mRecordType = Nif::RC_NiTransformInterpolator;
                mChildInterp.mData = Nif::NiKeyframeDataPtr(&mChildData);
                mChildInterp.mDefaultValue.mTranslation = osg::Vec3f(0.f, 0.f, 54.546f);
                mChildInterp.mDefaultValue.mRotation = constant;
                mChildInterp.mDefaultValue.mScale = 1.f;
                Nif::ControlledBlock block;
                block.mNodeName = "Bip01 NonAccum";
                block.mInterpolator = Nif::NiInterpolatorPtr(&mChildInterp);
                mSequence.mControlledBlocks.push_back(block);
            }
        };

        // A block for the root itself, as the gaits have: no rotation keys and a
        // rotation of its own beside them.
        struct RootBlock
        {
            Nif::NiKeyframeData mData;
            Nif::NiTransformInterpolator mInterp;

            RootBlock(SequenceFixture& fixture, const osg::Quat& constant, bool keyed = false)
            {
                auto translations = std::make_shared<Nif::Vector3KeyMap>();
                translations->mInterpolationType = Nif::InterpolationType_Linear;
                translations->mKeys.emplace_back(
                    0.5f, Nif::Vector3KeyMap::KeyType{ osg::Vec3f(0.f, 0.f, 0.f), {}, {} });
                translations->mKeys.emplace_back(
                    2.5f, Nif::Vector3KeyMap::KeyType{ osg::Vec3f(0.f, 100.f, 0.f), {}, {} });
                mData.mTranslations = translations;
                if (keyed)
                {
                    auto rotations = std::make_shared<Nif::QuaternionKeyMap>();
                    rotations->mInterpolationType = Nif::InterpolationType_Linear;
                    rotations->mKeys.emplace_back(0.5f, Nif::QuaternionKeyMap::KeyType{ sQuarterTurn, {}, {} });
                    mData.mRotations = rotations;
                }
                mInterp.mRecordType = Nif::RC_NiTransformInterpolator;
                mInterp.mData = Nif::NiKeyframeDataPtr(&mData);
                mInterp.mDefaultValue.mTranslation = osg::Vec3f(0.f, 0.f, 0.f);
                mInterp.mDefaultValue.mRotation = constant;
                mInterp.mDefaultValue.mScale = 1.f;
                fixture.mSequence.mAccumRootName = "Bip01";
                Nif::ControlledBlock block;
                block.mNodeName = "Bip01";
                block.mInterpolator = Nif::NiInterpolatorPtr(&mInterp);
                fixture.mSequence.mControlledBlocks.push_back(block);
            }
        };

        std::optional<osg::Quat> rotationOf(SequenceFixture& fixture, const std::string& bone)
        {
            Nif::NIFFile file(testKf);
            file.mRoots.push_back(&fixture.mSequence);
            SceneUtil::KeyframeHolder holder;
            Loader::loadKf(Nif::FileView(file), holder);
            const auto it = holder.mKeyframeControllers.find(bone);
            if (it == holder.mKeyframeControllers.end())
                return std::nullopt;
            // The holder's controllers are shared; each user samples a copy with its own clock.
            const osg::ref_ptr<SceneUtil::KeyframeController> controller
                = osg::clone(it->second.get(), osg::CopyOp::SHALLOW_COPY);
            controller->setSource(std::make_shared<FixedTime>());
            return controller->getCurrentTransformation(nullptr).mRotation;
        }

        std::optional<osg::Quat> accumRootRotation(SequenceFixture& fixture)
        {
            return rotationOf(fixture, "Bip01");
        }

        void expectIdentity(const std::optional<osg::Quat>& rotation)
        {
            ASSERT_TRUE(rotation.has_value());
            EXPECT_NEAR(rotation->w(), 1.f, 1e-5f);
            EXPECT_NEAR(rotation->z(), 0.f, 1e-5f);
        }

        void expectQuarterTurn(const std::optional<osg::Quat>& rotation)
        {
            ASSERT_TRUE(rotation.has_value());
            EXPECT_NEAR(rotation->w(), std::cos(osg::PI_4f), 1e-5f);
            EXPECT_NEAR(rotation->z(), std::sin(osg::PI_4f), 1e-5f);
        }

        // dynamicidle_sitstool.kf: no root block, the turn keyed on the child.
        TEST(NifOsgKeyframeLoaderTest, accumRootWithoutBlockIsIdentityWhenTheChildKeysTheTurn)
        {
            ChildFixture fixture(true);
            expectIdentity(accumRootRotation(fixture));
        }

        // mtidle.kf, and locomotion/male/mtforward.kf with its root block: the
        // turn is the constant beside the child's keyless track.
        TEST(NifOsgKeyframeLoaderTest, accumRootIsIdentityWhenTheChildHoldsTheTurnAsAConstant)
        {
            ChildFixture fixture(false, sQuarterTurn);
            expectIdentity(accumRootRotation(fixture));
            expectQuarterTurn(rotationOf(fixture, "Bip01 NonAccum"));
        }

        TEST(NifOsgKeyframeLoaderTest, accumRootKeepsItsRestRotationWhenTheChildStatesNoRotation)
        {
            ChildFixture fixture(false, sUnusedRotation);
            EXPECT_FALSE(accumRootRotation(fixture).has_value());
            EXPECT_FALSE(rotationOf(fixture, "Bip01 NonAccum").has_value());
        }

        TEST(NifOsgKeyframeLoaderTest, accumRootWithoutBlockKeepsItsRestRotationWithoutAChildBlock)
        {
            SequenceFixture fixture;
            fixture.mSequence.mAccumRootName = "Bip01";
            EXPECT_FALSE(accumRootRotation(fixture).has_value());
        }

        // The root's own block never turns the root: what it says of rotation
        // is a constant in all but a handful of the game's sequences, identity
        // where the child carries the turn...
        TEST(NifOsgKeyframeLoaderTest, accumRootBlockIsIdentityWhenTheChildStatesTheTurn)
        {
            ChildFixture fixture(false, sQuarterTurn);
            RootBlock root(fixture, sQuarterTurn);
            expectIdentity(accumRootRotation(fixture));
            expectQuarterTurn(rotationOf(fixture, "Bip01 NonAccum"));
        }

        // ...and the rest quarter turn in the four that have no child block
        // (2haholster.kf), which amounts to leaving the rest pair alone.
        TEST(NifOsgKeyframeLoaderTest, accumRootBlockKeepsTheRestRotationWithoutAChildBlock)
        {
            SequenceFixture fixture;
            RootBlock root(fixture, sQuarterTurn);
            EXPECT_FALSE(accumRootRotation(fixture).has_value());
            // Its motion is still the track's.
            Nif::NIFFile file(testKf);
            file.mRoots.push_back(&fixture.mSequence);
            SceneUtil::KeyframeHolder holder;
            Loader::loadKf(Nif::FileView(file), holder);
            EXPECT_NEAR(holder.mKeyframeControllers.at("Bip01")->getTranslation(1.5f).y(), 50.f, 1e-4f);
        }

        TEST(NifOsgKeyframeLoaderTest, accumRootKeepsRotationKeysOfItsOwn)
        {
            ChildFixture fixture(false, sQuarterTurn);
            RootBlock root(fixture, osg::Quat(), true);
            expectQuarterTurn(accumRootRotation(fixture));
        }

        // locomotion/female/mtforward.kf: both blocks are B-splines that leave
        // the rotation out of the spline data, the root with identity beside
        // the handle and the child with the quarter turn.
        struct SplineBlock
        {
            Nif::NiBSplineData mSplineData;
            Nif::NiBSplineBasisData mBasisData;
            Nif::NiBSplineCompTransformInterpolator mInterp;

            SplineBlock(SequenceFixture& fixture, const std::string& bone, const osg::Quat& constant)
            {
                mBasisData.mNumControlPoints = 4;
                for (int i = 0; i < 16; ++i)
                    mSplineData.mCompactControlPoints.push_back(i % 4 == 0 ? 32767 : 0);
                mInterp.mRecordType = Nif::RC_NiBSplineCompTransformInterpolator;
                mInterp.mStartTime = 0.5f;
                mInterp.mStopTime = 2.5f;
                mInterp.mSplineData = Nif::NiBSplineDataPtr(&mSplineData);
                mInterp.mBasisData = Nif::NiBSplineBasisDataPtr(&mBasisData);
                mInterp.mTranslationHandle = 0;
                mInterp.mRotationHandle = 0xFFFF;
                mInterp.mScaleHandle = 0xFFFF;
                mInterp.mTranslationOffset = 0.f;
                mInterp.mTranslationHalfRange = 1.f;
                mInterp.mRotationOffset = 0.f;
                mInterp.mRotationHalfRange = 1.f;
                mInterp.mScaleOffset = 0.f;
                mInterp.mScaleHalfRange = 0.f;
                mInterp.mValue.mTranslation = osg::Vec3f(sUnused, sUnused, sUnused);
                mInterp.mValue.mRotation = constant;
                mInterp.mValue.mScale = sUnused;
                fixture.mSequence.mAccumRootName = "Bip01";
                Nif::ControlledBlock block;
                block.mNodeName = bone;
                block.mInterpolator = Nif::NiInterpolatorPtr(&mInterp);
                fixture.mSequence.mControlledBlocks.push_back(block);
            }
        };

        TEST(NifOsgKeyframeLoaderTest, unsplinedChildRotationIsItsConstantUnderAnIdentityRoot)
        {
            SequenceFixture fixture;
            SplineBlock root(fixture, "Bip01", osg::Quat());
            SplineBlock child(fixture, "Bip01 NonAccum", sQuarterTurn);
            expectIdentity(accumRootRotation(fixture));
            expectQuarterTurn(rotationOf(fixture, "Bip01 NonAccum"));
        }

        TEST(NifOsgKeyframeLoaderTest, unsplinedChildRotationWithoutARootBlockPutsTheRootAtIdentity)
        {
            SequenceFixture fixture;
            SplineBlock child(fixture, "Bip01 NonAccum", sQuarterTurn);
            expectIdentity(accumRootRotation(fixture));
            expectQuarterTurn(rotationOf(fixture, "Bip01 NonAccum"));
        }

        TEST(NifOsgKeyframeLoaderTest, unsplinedChildRotationWithoutAConstantLeavesTheRestPair)
        {
            SequenceFixture fixture;
            SplineBlock root(fixture, "Bip01", osg::Quat());
            SplineBlock child(fixture, "Bip01 NonAccum", sUnusedRotation);
            EXPECT_FALSE(accumRootRotation(fixture).has_value());
            EXPECT_FALSE(rotationOf(fixture, "Bip01 NonAccum").has_value());
        }

        // chair_forwardenter.kf: the child's rotation is in the spline data.
        TEST(NifOsgKeyframeLoaderTest, splinedChildRotationPutsTheRootAtIdentity)
        {
            SequenceFixture fixture;
            SplineBlock child(fixture, "Bip01 NonAccum", sUnusedRotation);
            child.mInterp.mRotationHandle = 0;
            expectIdentity(accumRootRotation(fixture));
            // w = 32767 / 32767 at every control point: identity.
            expectIdentity(rotationOf(fixture, "Bip01 NonAccum"));
        }

        // Every other bone holds the constants beside its handles too.
        TEST(NifOsgKeyframeLoaderTest, unsplinedRotationOfAnOrdinaryBoneIsItsConstant)
        {
            SequenceFixture fixture;
            SplineBlock finger(fixture, "Bip01 L Finger1", sQuarterTurn);
            expectQuarterTurn(rotationOf(fixture, "Bip01 L Finger1"));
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
