#ifndef OPENMW_TEST_SUITE_NIF_NODE_H
#define OPENMW_TEST_SUITE_NIF_NODE_H

#include <components/nif/data.hpp>
#include <components/nif/node.hpp>
#include <components/nif/physics.hpp>

namespace Nif::Testing
{
    inline void init(NiTransform& value)
    {
        value = NiTransform::getIdentity();
    }

    inline void init(Extra& value)
    {
        value.mNext = ExtraPtr(nullptr);
    }

    inline void init(NiObjectNET& value)
    {
        value.mExtra = ExtraPtr(nullptr);
        value.mExtraList = ExtraList();
        value.mController = NiTimeControllerPtr(nullptr);
    }

    inline void init(NiAVObject& value)
    {
        init(static_cast<NiObjectNET&>(value));
        value.mFlags = 0;
        init(value.mTransform);
        value.mCollision = NiCollisionObjectPtr(nullptr);
    }

    inline void init(NiGeometry& value)
    {
        init(static_cast<NiAVObject&>(value));
        value.mData = NiGeometryDataPtr(nullptr);
        value.mSkin = NiSkinInstancePtr(nullptr);
    }

    inline void init(NiTriShape& value)
    {
        init(static_cast<NiGeometry&>(value));
        value.mRecordType = RC_NiTriShape;
    }

    inline void init(NiTriStrips& value)
    {
        init(static_cast<NiGeometry&>(value));
        value.mRecordType = RC_NiTriStrips;
    }

    inline void init(NiSkinInstance& value)
    {
        value.mData = NiSkinDataPtr(nullptr);
        value.mRoot = NiAVObjectPtr(nullptr);
        value.mPartitions = NiSkinPartitionPtr(nullptr);
    }

    inline void init(NiTimeController& value)
    {
        value.mNext = NiTimeControllerPtr(nullptr);
        value.mFlags = 0;
        value.mFrequency = 0;
        value.mPhase = 0;
        value.mTimeStart = 0;
        value.mTimeStop = 0;
        value.mTarget = NiObjectNETPtr(nullptr);
    }

    inline void init(bhkCollisionObject& value)
    {
        value.mRecordType = RC_bhkCollisionObject;
        value.mTarget = NiAVObjectPtr(nullptr);
        value.mFlags = 0;
        value.mBody = bhkWorldObjectPtr(nullptr);
    }

    inline void init(bhkWorldObject& value)
    {
        value.mShape = bhkShapePtr(nullptr);
        value.mHavokFilter = HavokFilter{};
        value.mWorldObjectInfo = bhkWorldObjectCInfo{};
    }

    inline void init(bhkRigidBody& value)
    {
        init(static_cast<bhkWorldObject&>(value));
        value.mRecordType = RC_bhkRigidBody;
        value.mInfo = bhkRigidBodyCInfo{};
        value.mConstraints.clear();
        value.mBodyFlags = 0;
    }

    inline void init(bhkBoxShape& value)
    {
        value.mRecordType = RC_bhkBoxShape;
        value.mHavokMaterial = HavokMaterial{};
        value.mRadius = 0;
        value.mExtents = osg::Vec3f();
    }

    inline void init(bhkSphereShape& value)
    {
        value.mRecordType = RC_bhkSphereShape;
        value.mHavokMaterial = HavokMaterial{};
        value.mRadius = 0;
    }

    inline void init(bhkMultiSphereShape& value)
    {
        value.mRecordType = RC_bhkMultiSphereShape;
        value.mHavokMaterial = HavokMaterial{};
        value.mShapeProperty = bhkWorldObjCInfoProperty{};
        value.mSpheres.clear();
    }

    inline void init(bhkCapsuleShape& value)
    {
        value.mRecordType = RC_bhkCapsuleShape;
        value.mHavokMaterial = HavokMaterial{};
        value.mRadius = 0;
        value.mPoint1 = osg::Vec3f();
        value.mPoint2 = osg::Vec3f();
        value.mRadius1 = 0;
        value.mRadius2 = 0;
    }

    inline void init(bhkCylinderShape& value)
    {
        value.mRecordType = RC_bhkCylinderShape;
        value.mHavokMaterial = HavokMaterial{};
        value.mRadius = 0;
        value.mVertexA = osg::Vec4f();
        value.mVertexB = osg::Vec4f();
        value.mCylinderRadius = 0;
    }

    inline void init(bhkConvexVerticesShape& value)
    {
        value.mRecordType = RC_bhkConvexVerticesShape;
        value.mHavokMaterial = HavokMaterial{};
        value.mRadius = 0;
        value.mVerticesProperty = bhkWorldObjCInfoProperty{};
        value.mNormalsProperty = bhkWorldObjCInfoProperty{};
        value.mVertices.clear();
        value.mNormals.clear();
    }

    inline void init(bhkConvexTransformShape& value)
    {
        value.mRecordType = RC_bhkConvexTransformShape;
        value.mShape = bhkShapePtr(nullptr);
        value.mHavokMaterial = HavokMaterial{};
        value.mRadius = 0;
        value.mTransform.makeIdentity();
    }

    inline void init(bhkListShape& value)
    {
        value.mRecordType = RC_bhkListShape;
        value.mSubshapes = bhkShapeList();
        value.mHavokMaterial = HavokMaterial{};
        value.mChildShapeProperty = bhkWorldObjCInfoProperty{};
        value.mChildFilterProperty = bhkWorldObjCInfoProperty{};
        value.mHavokFilters.clear();
    }

    inline void init(bhkMoppBvTreeShape& value)
    {
        value.mRecordType = RC_bhkMoppBvTreeShape;
        value.mShape = bhkShapePtr(nullptr);
        value.mScale = 0;
        value.mMopp = hkpMoppCode{};
    }

    inline void init(bhkPackedNiTriStripsShape& value)
    {
        value.mRecordType = RC_bhkPackedNiTriStripsShape;
        value.mSubshapes.clear();
        value.mUserData = 0;
        value.mRadius = 0;
        value.mScale = osg::Vec4f(1, 1, 1, 0);
        value.mData = hkPackedNiTriStripsDataPtr(nullptr);
    }

    inline void init(hkPackedNiTriStripsData& value)
    {
        value.mRecordType = RC_hkPackedNiTriStripsData;
        value.mTriangles.clear();
        value.mVertices.clear();
        value.mSubshapes.clear();
    }

    inline void init(bhkNiTriStripsShape& value)
    {
        value.mRecordType = RC_bhkNiTriStripsShape;
        value.mHavokMaterial = HavokMaterial{};
        value.mRadius = 0;
        value.mGrowBy = 0;
        value.mScale = osg::Vec4f(1, 1, 1, 0);
        value.mData = NiTriStripsDataList();
        value.mHavokFilters.clear();
    }
}

#endif
