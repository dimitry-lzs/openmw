#ifndef COMPONENTS_NIFOSG_CONTROLLER_H
#define COMPONENTS_NIFOSG_CONTROLLER_H

#include <array>
#include <optional>
#include <set>
#include <type_traits>

#include <osg/Texture2D>

#include <components/nif/controller.hpp>
#include <components/nif/data.hpp>
#include <components/nif/nifkey.hpp>
#include <components/nifosg/bspline.hpp>
#include <components/sceneutil/keyframe.hpp>
#include <components/sceneutil/nodecallback.hpp>
#include <components/sceneutil/statesetupdater.hpp>

namespace osg
{
    class Material;
    class MatrixTransform;
}

namespace osgParticle
{
    class ParticleProcessor;
}

namespace SceneUtil
{
    class MorphGeometry;
}

namespace NifOsg
{

    class MatrixTransform;

    // interpolation of keyframes
    template <typename MapT>
    class ValueInterpolator
    {
        typename MapT::MapType::const_iterator retrieveKey(float time) const
        {
            // retrieve the current position in the map, optimized for the most common case
            // where time moves linearly along the keyframe track
            if (mLastHighKey != mKeys->mKeys.end())
            {
                if (time > mLastHighKey->first)
                {
                    // try if we're there by incrementing one
                    ++mLastLowKey;
                    ++mLastHighKey;
                }
                if (mLastHighKey != mKeys->mKeys.end() && time >= mLastLowKey->first && time <= mLastHighKey->first)
                    return mLastHighKey;
            }

            return std::lower_bound(mKeys->mKeys.begin(), mKeys->mKeys.end(), time,
                [](const typename MapT::MapType::value_type& key, float t) { return key.first < t; });
        }

    public:
        using ValueT = typename MapT::ValueType;

        ValueInterpolator() = default;

        template <class T,
            typename = std::enable_if_t<
                std::conjunction_v<std::disjunction<std::is_same<ValueT, float>, std::is_same<ValueT, osg::Vec3f>,
                                       std::is_same<ValueT, bool>, std::is_same<ValueT, osg::Vec4f>>,
                    std::is_same<decltype(T::mDefaultValue), ValueT>>,
                T>>
        ValueInterpolator(const T* interpolator)
            : mDefaultVal(interpolator->mDefaultValue)
        {
            if (interpolator->mData.empty())
                return;
            mKeys = interpolator->mData->mKeyList;
            if (mKeys)
            {
                mLastLowKey = mKeys->mKeys.end();
                mLastHighKey = mKeys->mKeys.end();
            }
        }

        ValueInterpolator(std::shared_ptr<const MapT> keys, ValueT defaultVal = ValueT())
            : mKeys(keys)
            , mDefaultVal(defaultVal)
        {
            if (keys)
            {
                mLastLowKey = mKeys->mKeys.end();
                mLastHighKey = mKeys->mKeys.end();
            }
        }

        ValueT interpKey(float time) const
        {
            if (empty())
                return mDefaultVal;

            const typename MapT::MapType& keys = mKeys->mKeys;

            if (time <= keys.front().first)
                return keys.front().second.mValue;

            typename MapT::MapType::const_iterator it = retrieveKey(time);

            // now do the actual interpolation
            if (it != keys.end())
            {
                // cache for next time
                mLastHighKey = it;
                mLastLowKey = --it;

                const float highTime = mLastHighKey->first;
                const float lowTime = mLastLowKey->first;
                if (highTime == lowTime)
                    return mLastLowKey->second.mValue;

                const float a = (time - lowTime) / (highTime - lowTime);

                return interpolate(mLastLowKey->second, mLastHighKey->second, a, mKeys->mInterpolationType);
            }

            return keys.back().second.mValue;
        }

        bool empty() const { return !mKeys || mKeys->mKeys.empty(); }

    private:
        template <typename ValueType>
        ValueType interpolate(
            const Nif::KeyT<ValueType>& a, const Nif::KeyT<ValueType>& b, float fraction, unsigned int type) const
        {
            switch (type)
            {
                case Nif::InterpolationType_Constant:
                    return fraction > 0.5f ? b.mValue : a.mValue;
                case Nif::InterpolationType_Quadratic:
                case Nif::InterpolationType_TCB:
                {
                    // Using a cubic Hermite spline.
                    // b1(t) = 2t^3  - 3t^2 + 1
                    // b2(t) = -2t^3 + 3t^2
                    // b3(t) = t^3 - 2t^2 + t
                    // b4(t) = t^3 - t^2
                    // f(t) = a.mValue * b1(t) + b.mValue * b2(t) + a.mOutTan * b3(t) + b.mInTan * b4(t)
                    const float t = fraction;
                    const float t2 = t * t;
                    const float t3 = t2 * t;
                    const float b1 = 2.f * t3 - 3.f * t2 + 1;
                    const float b2 = -2.f * t3 + 3.f * t2;
                    const float b3 = t3 - 2.f * t2 + t;
                    const float b4 = t3 - t2;
                    return a.mValue * b1 + b.mValue * b2 + a.mOutTan * b3 + b.mInTan * b4;
                }
                default:
                    return a.mValue + ((b.mValue - a.mValue) * fraction);
            }
        }
        osg::Quat interpolate(
            const Nif::KeyT<osg::Quat>& a, const Nif::KeyT<osg::Quat>& b, float fraction, unsigned int type) const
        {
            switch (type)
            {
                case Nif::InterpolationType_Constant:
                    return fraction > 0.5f ? b.mValue : a.mValue;
                // TODO: Implement Quadratic and TBC interpolation
                default:
                {
                    osg::Quat result;
                    result.slerp(fraction, a.mValue, b.mValue);
                    return result;
                }
            }
        }

        mutable typename MapT::MapType::const_iterator mLastLowKey;
        mutable typename MapT::MapType::const_iterator mLastHighKey;

        std::shared_ptr<const MapT> mKeys;

        ValueT mDefaultVal = ValueT();
    };

    using QuaternionInterpolator = ValueInterpolator<Nif::QuaternionKeyMap>;
    using FloatInterpolator = ValueInterpolator<Nif::FloatKeyMap>;
    using Vec3Interpolator = ValueInterpolator<Nif::Vector3KeyMap>;
    using Vec4Interpolator = ValueInterpolator<Nif::Vector4KeyMap>;
    using BoolInterpolator = ValueInterpolator<Nif::BoolKeyMap>;

    class ControllerFunction : public SceneUtil::ControllerFunction
    {
    private:
        float mFrequency;
        float mPhase;
        float mStartTime;
        float mStopTime;
        Nif::NiTimeController::ExtrapolationMode mExtrapolationMode;

    public:
        ControllerFunction(const Nif::NiTimeController* ctrl);
        /// Timing from a NiControllerSequence (Gamebryo kf). The sequence's
        /// mPhase is unread for Bethesda streams (defaulting to 1), so phase
        /// is pinned to 0.
        ControllerFunction(const Nif::NiControllerSequence* sequence);

        float calculate(float value) const override;

        float getMaximum() const override;
    };

    class GeomMorpherController : public SceneUtil::Controller,
                                  public SceneUtil::NodeCallback<GeomMorpherController, SceneUtil::MorphGeometry*>
    {
    public:
        GeomMorpherController(const Nif::NiGeomMorpherController* ctrl);
        GeomMorpherController();
        GeomMorpherController(const GeomMorpherController& copy, const osg::CopyOp& copyop);

        META_Object(NifOsg, GeomMorpherController)

        void operator()(SceneUtil::MorphGeometry*, osg::NodeVisitor*);

    private:
        std::vector<FloatInterpolator> mKeyFrames;
        std::vector<float> mWeights;
    };

#ifdef _MSC_VER
#pragma warning(push)
    /*
     * Warning C4250: 'NifOsg::KeyframeController': inherits 'osg::Callback::osg::Callback::asCallback' via dominance,
     * there is no way to solved this if an object must inherit from both osg::Object and osg::Callback
     */
#pragma warning(disable : 4250)
#endif
    class KeyframeController : public SceneUtil::KeyframeController,
                               public SceneUtil::NodeCallback<KeyframeController, NifOsg::MatrixTransform*>
    {
    public:
        KeyframeController();
        KeyframeController(const KeyframeController& copy, const osg::CopyOp& copyop);
        KeyframeController(const Nif::NiKeyframeController* keyctrl);
        /// Directly from a kf ControlledBlock's interpolator (Gamebryo
        /// NiControllerSequence files have no per-track NiTimeController).
        ///
        /// Gamebryo evaluates a track into the interpolator's own transform and applies what of it is valid, so a
        /// channel without keys, or one left out of the spline data, holds the constant stored beside it; only a
        /// constant made of the "unused" sentinel leaves the bone's channel alone.
        KeyframeController(const Nif::NiTransformInterpolator* interp);
        KeyframeController(const Nif::NiBSplineCompTransformInterpolator* interp);

        /// Whether the track states a rotation, with keys or with a constant.
        bool hasRotation() const;
        /// Replaces the rotation channel with a constant, or with nothing: a bone whose track states no
        /// rotation keeps its rest rotation.
        void setConstantRotation(const std::optional<osg::Quat>& rotation);

        META_Object(NifOsg, KeyframeController)

        osg::Vec3f getTranslation(float time) const override;
        osg::Callback* getAsCallback() override { return this; }

        KfTransform getCurrentTransformation(osg::NodeVisitor* nv) override;

        void operator()(NifOsg::MatrixTransform*, osg::NodeVisitor*);

    private:
        QuaternionInterpolator mRotations;

        FloatInterpolator mXRotations;
        FloatInterpolator mYRotations;
        FloatInterpolator mZRotations;

        Vec3Interpolator mTranslations;
        FloatInterpolator mScales;

        Nif::NiKeyframeData::AxisOrder mAxisOrder{ Nif::NiKeyframeData::AxisOrder::Order_XYZ };

        BSplineTransform mBSpline;

        void loadTransformInterpolator(const Nif::NiTransformInterpolator* interp);

        void loadStaticChannels(const Nif::NiQuatTransform& transform, bool rotation, bool translation, bool scale);

        osg::Quat getXYZRotation(float time) const;
    };
#ifdef _MSC_VER
#pragma warning(pop)
#endif

    class UVController : public SceneUtil::StateSetUpdater, public SceneUtil::Controller
    {
    public:
        UVController() = default;
        UVController(const UVController&, const osg::CopyOp&);
        UVController(const Nif::NiUVData* data, const std::set<unsigned int>& textureUnits);

        META_Object(NifOsg, UVController)

        void setDefaults(osg::StateSet* stateset) override;
        void apply(osg::StateSet* stateset, osg::NodeVisitor* nv) override;

    private:
        FloatInterpolator mUTrans;
        FloatInterpolator mVTrans;
        FloatInterpolator mUScale;
        FloatInterpolator mVScale;
        std::set<unsigned int> mTextureUnits;
    };

    /// The transform of a shape's base texture as an animation sequence of Fallout 3 or New Vegas drives it: one
    /// NiTextureTransformController block per member, gathered here for the shape they all name.
    ///
    /// A member without a track has the value of an untransformed texture. Neither the order of the operations
    /// nor the centre is in the sequence. They are those of every texture transform in FalloutNV's mesh archive
    /// that carries such a controller (729 of 729): 3ds Max order, about the centre of the texture.
    ///
    /// Which way a translation and a rotation go is in no file. The matrix is the one the original game builds
    /// for a transform of that method: the coordinate less the centre, moved by (-U, +V), turned from the U axis
    /// towards negative V, scaled, and the centre added again.
    ///
    /// The original takes the sine and cosine of the rotation from a table of 512 entries to the turn, so a
    /// rotation does not sweep: it stands for as long as the angle stays within one entry (0.7 degrees) and
    /// then moves on by one. That is kept, because it is what the game shows. The static of a securitron's
    /// screen is translated by up to 23 widths of its texture while it turns, so every entry moves the picture
    /// by up to a third of the screen at once, three times a second, and between two entries the static drifts
    /// in a straight line.
    ///
    /// Both were checked against a recording of the game, by the drift of that static over a whole idle
    /// sequence: this matrix misses it by 0.8 pixels a frame (root mean square) where the drift is 14 to 30, the
    /// same with a rotation that sweeps by 2.6, the same with the signs of the mathematical convention by 20;
    /// and the recording's picture jumps on the frames where the table's entry changes. See the creature
    /// report.
    class TextureTransformController : public SceneUtil::StateSetUpdater, public SceneUtil::Controller
    {
    public:
        /// In the order NiTextureTransformController numbers them.
        enum Member
        {
            TranslateU = 0,
            TranslateV = 1,
            Rotate = 2,
            ScaleU = 3,
            ScaleV = 4,
            MemberCount
        };
        using Values = std::array<float, MemberCount>;

        TextureTransformController() = default;
        TextureTransformController(const TextureTransformController& copy, const osg::CopyOp& copyop);

        META_Object(NifOsg, TextureTransformController)

        /// @return Whether the interpolator is one that yields a float; the member is left alone otherwise.
        bool setMember(Member member, const Nif::NiInterpolator* interpolator);

        Values getValues(float time) const;

        /// The angle a rotation is drawn at: that of the entry it falls in, of a table of 512 to the turn. What
        /// is left of an entry is dropped towards no rotation, whichever way the rotation goes. An angle that is
        /// no number is no rotation.
        static float getTableAngle(float angle);

        /// What a texture coordinate is multiplied by: centre * scale * rotation * translation * (-centre),
        /// applied to a column vector, so the translation is in the texture's own units. The translation is
        /// (-U, V) and the rotation, at its table angle, turns the U axis towards negative V.
        static osg::Matrixf makeMatrix(const Values& values);

        void setDefaults(osg::StateSet* stateset) override;
        void apply(osg::StateSet* stateset, osg::NodeVisitor* nv) override;

    private:
        struct Channel
        {
            bool mSet = false;
            FloatInterpolator mKeys;
            BSplineValues mSpline;
        };

        std::array<Channel, MemberCount> mChannels;
    };

    /// The emissive colour of a shape's material as an animation sequence of Fallout 3 or New Vegas drives it (a
    /// NiMaterialColorController block for "SELF_ILLUM"), for a shape the games draw without lighting.
    ///
    /// The colour times the material's emissive multiple goes into the `selfIllumination` uniform, by which
    /// bs/nolighting multiplies the texture: the screen of a securitron is as bright as that product says, frame
    /// for frame (measured against a recording of the original, see the creature report). A shape drawn with
    /// lighting does not read the uniform.
    class SelfIlluminationController : public SceneUtil::StateSetUpdater, public SceneUtil::Controller
    {
    public:
        SelfIlluminationController() = default;
        SelfIlluminationController(const SelfIlluminationController& copy, const osg::CopyOp& copyop);

        META_Object(NifOsg, SelfIlluminationController)

        /// @return Whether the interpolator is one that yields a colour.
        bool setData(const Nif::NiInterpolator* interpolator);

        /// The emissive multiple of the material the colour belongs to; 1 until it is set.
        void setEmissiveMultiple(float multiple) { mEmissiveMultiple = multiple; }

        /// The colour at that time, times the emissive multiple.
        osg::Vec3f getValue(float time) const;

        void setDefaults(osg::StateSet* stateset) override;
        void apply(osg::StateSet* stateset, osg::NodeVisitor* nv) override;

    private:
        Vec3Interpolator mKeys;
        BSplineValues mSpline;
        float mEmissiveMultiple = 1.f;
    };

    class VisController : public SceneUtil::NodeCallback<VisController>, public SceneUtil::Controller
    {
    private:
        std::shared_ptr<std::vector<std::pair<float, bool>>> mData;
        BoolInterpolator mInterpolator;
        unsigned int mMask{ 0u };

        bool calculate(float time) const;

    public:
        VisController(const Nif::NiVisController* ctrl, unsigned int mask);
        VisController();
        VisController(const VisController& copy, const osg::CopyOp& copyop);

        META_Object(NifOsg, VisController)

        void operator()(osg::Node* node, osg::NodeVisitor* nv);
    };

    class RollController : public SceneUtil::NodeCallback<RollController, osg::MatrixTransform*>,
                           public SceneUtil::Controller
    {
    private:
        FloatInterpolator mData;
        double mStartingTime{ 0 };

    public:
        RollController(const Nif::NiRollController* interpolator);
        RollController() = default;
        RollController(const RollController& copy, const osg::CopyOp& copyop);

        void operator()(osg::MatrixTransform* node, osg::NodeVisitor* nv);

        META_Object(NifOsg, RollController)
    };

    class AlphaController : public SceneUtil::StateSetUpdater, public SceneUtil::Controller
    {
    private:
        FloatInterpolator mData;
        osg::ref_ptr<const osg::Material> mBaseMaterial;

    public:
        AlphaController(const Nif::NiAlphaController* ctrl, const osg::Material* baseMaterial);
        AlphaController();
        AlphaController(const AlphaController& copy, const osg::CopyOp& copyop);

        void setDefaults(osg::StateSet* stateset) override;

        void apply(osg::StateSet* stateset, osg::NodeVisitor* nv) override;

        META_Object(NifOsg, AlphaController)
    };

    class MaterialColorController : public SceneUtil::StateSetUpdater, public SceneUtil::Controller
    {
    public:
        MaterialColorController(const Nif::NiMaterialColorController* ctrl, const osg::Material* baseMaterial);
        MaterialColorController();
        MaterialColorController(const MaterialColorController& copy, const osg::CopyOp& copyop);

        META_Object(NifOsg, MaterialColorController)

        void setDefaults(osg::StateSet* stateset) override;

        void apply(osg::StateSet* stateset, osg::NodeVisitor* nv) override;

    private:
        Vec3Interpolator mData;
        Nif::NiMaterialColorController::TargetColor mTargetColor{
            Nif::NiMaterialColorController::TargetColor::Ambient
        };
        osg::ref_ptr<const osg::Material> mBaseMaterial;
    };

    class FlipController : public SceneUtil::StateSetUpdater, public SceneUtil::Controller
    {
    private:
        int mTexSlot{ 0 };
        float mDelta{ 0.f };
        std::vector<osg::ref_ptr<osg::Texture2D>> mTextures;
        FloatInterpolator mData;

    public:
        FlipController(const Nif::NiFlipController* ctrl, const std::vector<osg::ref_ptr<osg::Texture2D>>& textures);
        FlipController(int texSlot, float delta, const std::vector<osg::ref_ptr<osg::Texture2D>>& textures);
        FlipController() = default;
        FlipController(const FlipController& copy, const osg::CopyOp& copyop);

        META_Object(NifOsg, FlipController)

        std::vector<osg::ref_ptr<osg::Texture2D>>& getTextures() { return mTextures; }

        void apply(osg::StateSet* stateset, osg::NodeVisitor* nv) override;
    };

    class ParticleSystemController
        : public SceneUtil::NodeCallback<ParticleSystemController, osgParticle::ParticleProcessor*>,
          public SceneUtil::Controller
    {
    public:
        ParticleSystemController(const Nif::NiParticleSystemController* ctrl);
        ParticleSystemController() = default;
        ParticleSystemController(const ParticleSystemController& copy, const osg::CopyOp& copyop);

        META_Object(NifOsg, ParticleSystemController)

        void operator()(osgParticle::ParticleProcessor* node, osg::NodeVisitor* nv);

    private:
        float mEmitStart{ 0.f };
        float mEmitStop{ 0.f };
    };

    class PathController : public SceneUtil::NodeCallback<PathController, NifOsg::MatrixTransform*>,
                           public SceneUtil::Controller
    {
    public:
        PathController(const Nif::NiPathController* ctrl);
        PathController() = default;
        PathController(const PathController& copy, const osg::CopyOp& copyop);

        META_Object(NifOsg, PathController)

        void operator()(NifOsg::MatrixTransform*, osg::NodeVisitor*);

    private:
        Vec3Interpolator mPath;
        FloatInterpolator mPercent;
        int mFlags{ 0 };

        float getPercent(float time) const;
    };

}

#endif
