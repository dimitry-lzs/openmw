#include <components/sceneutil/riggeometry.hpp>

#include <gtest/gtest.h>

#include <osg/BoundingSphere>
#include <osg/Geometry>
#include <osg/Math>
#include <osg/Matrixf>

namespace
{
    using namespace SceneUtil;

    constexpr float sEpsilon = 1e-4f;

    void expectNear(const osg::Vec3f& actual, const osg::Vec3f& expected)
    {
        EXPECT_NEAR(actual.x(), expected.x(), sEpsilon);
        EXPECT_NEAR(actual.y(), expected.y(), sEpsilon);
        EXPECT_NEAR(actual.z(), expected.z(), sEpsilon);
    }

    void expectNear(const osg::Matrixf& actual, const osg::Matrixf& expected)
    {
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                EXPECT_NEAR(actual(i, j), expected(i, j), sEpsilon) << "component (" << i << ", " << j << ")";
    }

    osg::ref_ptr<osg::Geometry> makeSourceGeometry()
    {
        osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
        osg::ref_ptr<osg::Vec3Array> verts = new osg::Vec3Array;
        verts->push_back(osg::Vec3f(0.f, 0.f, 0.f));
        verts->push_back(osg::Vec3f(1.f, 2.f, 3.f));
        verts->push_back(osg::Vec3f(-4.f, 5.f, -6.f));
        geometry->setVertexArray(verts);
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        normals->push_back(osg::Vec3f(0.f, 0.f, 1.f));
        normals->push_back(osg::Vec3f(0.f, 1.f, 0.f));
        normals->push_back(osg::Vec3f(1.f, 0.f, 0.f));
        geometry->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
        osg::ref_ptr<osg::Vec4Array> tangents = new osg::Vec4Array;
        tangents->push_back(osg::Vec4f(1.f, 0.f, 0.f, 1.f));
        tangents->push_back(osg::Vec4f(0.f, 0.f, 1.f, -1.f));
        tangents->push_back(osg::Vec4f(0.f, 1.f, 0.f, 1.f));
        geometry->setTexCoordArray(7, tangents, osg::Array::BIND_PER_VERTEX);
        return geometry;
    }

    osg::ref_ptr<RigGeometry> makeRig(const osg::Matrixf& skinTransform)
    {
        osg::ref_ptr<RigGeometry> rig = new RigGeometry;
        rig->setSourceGeometry(makeSourceGeometry());
        std::vector<RigGeometry::BoneInfo> bones(2);
        bones[0].mName = "bip01 head";
        bones[0].mBoundSphere = osg::BoundingSpheref(osg::Vec3f(0.f, 1.f, 2.f), 5.f);
        bones[0].mInvBindMatrix
            = osg::Matrixf::rotate(osg::PI_2f, osg::Vec3f(1.f, 0.f, 0.f)) * osg::Matrixf::translate(0.f, 0.f, 0.004f);
        bones[1].mName = "bip01 neck";
        bones[1].mBoundSphere = osg::BoundingSpheref(osg::Vec3f(1.f, 0.f, -3.f), 4.f);
        bones[1].mInvBindMatrix
            = osg::Matrixf::rotate(osg::PI_4f, osg::Vec3f(0.f, 1.f, 0.f)) * osg::Matrixf::translate(5.7f, 2.3f, 0.004f);
        rig->setBoneInfo(std::move(bones));
        std::vector<RigGeometry::BoneWeights> influences(3);
        influences[0] = { { 0, 1.f } };
        influences[1] = { { 0, 0.5f }, { 1, 0.5f } };
        influences[2] = { { 1, 1.f } };
        rig->setInfluences(influences);
        rig->setTransform(osg::Matrixf(skinTransform));
        rig->setRootBone("scene root");
        return rig;
    }

    // FNV head parts are root-relative skins: verts in a frame offset (and
    // potentially rotated/scaled) from model space, with the offset stored as the
    // overall NiSkinData transform. Normalization must rewrite them as the
    // model-space skins the skinning pipeline assumes, without changing the
    // skinned output.
    TEST(SceneUtilRigGeometryTest, normalizeSkinTransformShouldRewriteRootRelativeSkinAsModelSpace)
    {
        const osg::Matrixf skinTransform = osg::Matrixf::scale(2.f, 2.f, 2.f)
            * osg::Matrixf::rotate(osg::PI_2f, osg::Vec3f(0.f, 0.f, 1.f))
            * osg::Matrixf::translate(0.004f, -0.29f, -112.843f);
        const osg::Matrixf skinToModel = osg::Matrixf::inverse(skinTransform);

        osg::ref_ptr<RigGeometry> rig = makeRig(skinTransform);
        const osg::ref_ptr<osg::Geometry> oldSource = rig->getSourceGeometry();
        const std::vector<RigGeometry::BoneInfo> oldBones = rig->getBoneInfo();

        rig->normalizeSkinTransform();

        EXPECT_TRUE(rig->getTransform().isIdentity());
        EXPECT_EQ(rig->getRootBone(), "scene root");

        const osg::ref_ptr<osg::Geometry> newSource = rig->getSourceGeometry();
        ASSERT_NE(newSource, oldSource);
        const auto& oldVerts = static_cast<const osg::Vec3Array&>(*oldSource->getVertexArray());
        const auto& newVerts = static_cast<const osg::Vec3Array&>(*newSource->getVertexArray());
        ASSERT_EQ(newVerts.size(), oldVerts.size());
        for (std::size_t i = 0; i < newVerts.size(); ++i)
            expectNear(newVerts[i], skinToModel.preMult(oldVerts[i]));

        const auto& oldNormals = static_cast<const osg::Vec3Array&>(*oldSource->getNormalArray());
        const auto& newNormals = static_cast<const osg::Vec3Array&>(*newSource->getNormalArray());
        ASSERT_EQ(newNormals.size(), oldNormals.size());
        for (std::size_t i = 0; i < newNormals.size(); ++i)
        {
            osg::Vec3f expected = osg::Matrixf::transform3x3(oldNormals[i], skinToModel);
            expected.normalize();
            expectNear(newNormals[i], expected);
            EXPECT_NEAR(newNormals[i].length(), 1.f, sEpsilon);
        }

        const auto& oldTangents = static_cast<const osg::Vec4Array&>(*oldSource->getTexCoordArray(7));
        const auto& newTangents = static_cast<const osg::Vec4Array&>(*newSource->getTexCoordArray(7));
        ASSERT_EQ(newTangents.size(), oldTangents.size());
        for (std::size_t i = 0; i < newTangents.size(); ++i)
        {
            osg::Vec3f expected = osg::Matrixf::transform3x3(
                osg::Vec3f(oldTangents[i].x(), oldTangents[i].y(), oldTangents[i].z()), skinToModel);
            expected.normalize();
            expectNear(osg::Vec3f(newTangents[i].x(), newTangents[i].y(), newTangents[i].z()), expected);
            EXPECT_EQ(newTangents[i].w(), oldTangents[i].w());
        }

        const std::vector<RigGeometry::BoneInfo>& newBones = rig->getBoneInfo();
        ASSERT_EQ(newBones.size(), oldBones.size());
        for (std::size_t i = 0; i < newBones.size(); ++i)
        {
            EXPECT_EQ(newBones[i].mName, oldBones[i].mName);
            // Bone-space bounds describe verts already mapped through the
            // inverse bind, so they must survive the rewrite untouched.
            expectNear(newBones[i].mBoundSphere.center(), oldBones[i].mBoundSphere.center());
            EXPECT_EQ(newBones[i].mBoundSphere.radius(), oldBones[i].mBoundSphere.radius());
            expectNear(newBones[i].mInvBindMatrix, skinTransform * oldBones[i].mInvBindMatrix);
        }

        // The invariant the rewrite must uphold: for any bone pose, skinning the
        // baked verts with the folded inverse binds lands exactly where skinning
        // the original verts with the original inverse binds does.
        const osg::Matrixf bonePose
            = osg::Matrixf::rotate(0.3f, osg::Vec3f(0.f, 1.f, 0.f)) * osg::Matrixf::translate(1.f, -2.f, 112.84f);
        for (std::size_t bone = 0; bone < newBones.size(); ++bone)
            for (std::size_t i = 0; i < newVerts.size(); ++i)
                expectNear((newBones[bone].mInvBindMatrix * bonePose).preMult(newVerts[i]),
                    (oldBones[bone].mInvBindMatrix * bonePose).preMult(oldVerts[i]));
    }

    // FNV body parts are already model-space skins: their overall transform is
    // identity up to export float noise. They must pass through untouched — no
    // geometry copies, no matrix churn.
    TEST(SceneUtilRigGeometryTest, normalizeSkinTransformShouldNotTouchNearIdentitySkins)
    {
        osg::Matrixf nearIdentity;
        nearIdentity(3, 1) = 3.4248e-08f;
        nearIdentity(2, 0) = 1.7484555e-07f;

        osg::ref_ptr<RigGeometry> rig = makeRig(nearIdentity);
        const osg::ref_ptr<osg::Geometry> oldSource = rig->getSourceGeometry();
        const std::vector<RigGeometry::BoneInfo> oldBones = rig->getBoneInfo();

        rig->normalizeSkinTransform();

        EXPECT_EQ(rig->getSourceGeometry(), oldSource);
        expectNear(rig->getTransform(), nearIdentity);
        ASSERT_EQ(rig->getBoneInfo().size(), oldBones.size());
        for (std::size_t i = 0; i < oldBones.size(); ++i)
            expectNear(rig->getBoneInfo()[i].mInvBindMatrix, oldBones[i].mInvBindMatrix);
    }

    // Instances share influence data and source geometry with the cached
    // template they were copied from; normalizing the instance must leave the
    // template's data byte-identical.
    TEST(SceneUtilRigGeometryTest, normalizeSkinTransformShouldNotMutateSharedTemplateData)
    {
        const osg::Matrixf skinTransform = osg::Matrixf::translate(0.004f, -0.29f, -112.843f);
        osg::ref_ptr<RigGeometry> templateRig = makeRig(skinTransform);
        osg::ref_ptr<RigGeometry> instance = new RigGeometry(*templateRig, osg::CopyOp::SHALLOW_COPY);

        const auto& templateArray
            = static_cast<const osg::Vec3Array&>(*templateRig->getSourceGeometry()->getVertexArray());
        const std::vector<osg::Vec3f> templateVerts(templateArray.begin(), templateArray.end());
        const osg::Matrixf templateInvBind = templateRig->getBoneInfo()[0].mInvBindMatrix;

        instance->normalizeSkinTransform();

        EXPECT_TRUE(instance->getTransform().isIdentity());
        EXPECT_NE(instance->getSourceGeometry(), templateRig->getSourceGeometry());
        EXPECT_NE(instance->getSourceGeometry()->getVertexArray(), templateRig->getSourceGeometry()->getVertexArray());

        expectNear(templateRig->getTransform(), skinTransform);
        expectNear(templateRig->getBoneInfo()[0].mInvBindMatrix, templateInvBind);
        const auto& templateVertsAfter
            = static_cast<const osg::Vec3Array&>(*templateRig->getSourceGeometry()->getVertexArray());
        for (std::size_t i = 0; i < templateVerts.size(); ++i)
            expectNear(templateVertsAfter[i], templateVerts[i]);
    }

    TEST(SceneUtilRigGeometryTest, normalizeSkinTransformShouldTolerateMissingData)
    {
        osg::ref_ptr<RigGeometry> rig = new RigGeometry;
        rig->normalizeSkinTransform();
        EXPECT_TRUE(rig->getTransform().isIdentity());
        EXPECT_TRUE(rig->getBoneInfo().empty());
    }
}
