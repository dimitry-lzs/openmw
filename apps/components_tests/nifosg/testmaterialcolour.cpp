#include <components/nifosg/materialcolour.hpp>

#include <gtest/gtest.h>

#include <string>

#include <osg/Geometry>
#include <osg/Group>
#include <osg/Material>
#include <osg/StateSet>
#include <osg/Uniform>
#include <osg/ValueObject>

namespace NifOsg
{
    namespace
    {
        /// A shape as the loader leaves it: the shader it is drawn with as a user value, its material on its
        /// state set, and the material's emissive multiple there as a uniform when it is not 1.
        osg::ref_ptr<osg::Group> makeShape(const std::string& shader, const osg::Vec3f& emissive, float multiple)
        {
            osg::ref_ptr<osg::Group> shape = new osg::Group;
            shape->setUserValue("shaderPrefix", shader);
            osg::ref_ptr<osg::Material> material = new osg::Material;
            material->setEmission(osg::Material::FRONT_AND_BACK, osg::Vec4f(emissive, 1.f));
            shape->getOrCreateStateSet()->setAttributeAndModes(material, osg::StateAttribute::ON);
            if (multiple != 1.f)
                shape->getStateSet()->addUniform(new osg::Uniform("emissiveMult", multiple));
            return shape;
        }

        osg::Vec3f getSelfIllumination(const osg::Node& node)
        {
            osg::Vec3f value(-1.f, -1.f, -1.f);
            if (const osg::StateSet* stateset = node.getStateSet())
                if (const osg::Uniform* uniform = stateset->getUniform("selfIllumination"))
                    uniform->get(value);
            return value;
        }

        TEST(NifOsgNoLightingMaterialColourTest, shouldGiveAShapeItsEmissiveColourTimesTheEmissiveMultiple)
        {
            // The securitron's static layer: emissive 0.098 times 3.
            osg::ref_ptr<osg::Group> shape = makeShape("bs/nolighting", osg::Vec3f(0.098f, 0.098f, 0.098f), 3.f);
            EXPECT_EQ(applyNoLightingMaterialColour(*shape), 1u);
            const osg::Vec3f value = getSelfIllumination(*shape);
            EXPECT_NEAR(value.x(), 0.294f, 1e-6f);
            EXPECT_NEAR(value.y(), 0.294f, 1e-6f);
            EXPECT_NEAR(value.z(), 0.294f, 1e-6f);
        }

        TEST(NifOsgNoLightingMaterialColourTest, shouldKeepTheColourOfTheEmissive)
        {
            osg::ref_ptr<osg::Group> shape = makeShape("bs/nolighting", osg::Vec3f(0.2f, 0.6f, 0.7f), 2.f);
            applyNoLightingMaterialColour(*shape);
            const osg::Vec3f value = getSelfIllumination(*shape);
            EXPECT_NEAR(value.x(), 0.4f, 1e-6f);
            EXPECT_NEAR(value.y(), 1.2f, 1e-6f);
            EXPECT_NEAR(value.z(), 1.4f, 1e-6f);
        }

        TEST(NifOsgNoLightingMaterialColourTest, shouldTakeTheMultipleAsOneWhereTheLoaderLeftNone)
        {
            osg::ref_ptr<osg::Group> shape = makeShape("bs/nolighting", osg::Vec3f(0.5f, 0.5f, 0.5f), 1.f);
            EXPECT_EQ(applyNoLightingMaterialColour(*shape), 1u);
            EXPECT_NEAR(getSelfIllumination(*shape).x(), 0.5f, 1e-6f);
        }

        TEST(NifOsgNoLightingMaterialColourTest, shouldLeaveTheSharedStateSetAsItWas)
        {
            // Instances of a model share its state sets: the colour goes on a copy that only this shape holds.
            osg::ref_ptr<osg::Group> shape = makeShape("bs/nolighting", osg::Vec3f(0.098f, 0.098f, 0.098f), 3.f);
            const osg::ref_ptr<osg::StateSet> shared = shape->getStateSet();
            applyNoLightingMaterialColour(*shape);
            EXPECT_NE(shape->getStateSet(), shared.get());
            EXPECT_EQ(shared->getUniform("selfIllumination"), nullptr);
            // ...and everything else the shape was drawn with comes along.
            EXPECT_NE(shape->getStateSet()->getUniform("emissiveMult"), nullptr);
            EXPECT_EQ(shape->getStateSet()->getAttribute(osg::StateAttribute::MATERIAL),
                shared->getAttribute(osg::StateAttribute::MATERIAL));
        }

        TEST(NifOsgNoLightingMaterialColourTest, shouldLeaveAShapeWithABlackEmissiveAlone)
        {
            // Black is what a material holds that nobody set: fake skies and flames are among those, and they
            // are not black in the game.
            osg::ref_ptr<osg::Group> shape = makeShape("bs/nolighting", osg::Vec3f(0.f, 0.f, 0.f), 3.f);
            const osg::StateSet* before = shape->getStateSet();
            EXPECT_EQ(applyNoLightingMaterialColour(*shape), 0u);
            EXPECT_EQ(shape->getStateSet(), before);
            EXPECT_EQ(before->getUniform("selfIllumination"), nullptr);
        }

        TEST(NifOsgNoLightingMaterialColourTest, shouldLeaveALitShapeAlone)
        {
            osg::ref_ptr<osg::Group> shape = makeShape("bs/default", osg::Vec3f(0.5f, 0.5f, 0.5f), 2.f);
            const osg::StateSet* before = shape->getStateSet();
            EXPECT_EQ(applyNoLightingMaterialColour(*shape), 0u);
            EXPECT_EQ(shape->getStateSet(), before);
        }

        TEST(NifOsgNoLightingMaterialColourTest, shouldLeaveAShapeWithoutAMaterialAlone)
        {
            osg::ref_ptr<osg::Group> bare = new osg::Group;
            bare->setUserValue("shaderPrefix", std::string("bs/nolighting"));
            EXPECT_EQ(applyNoLightingMaterialColour(*bare), 0u);
            EXPECT_EQ(bare->getStateSet(), nullptr);

            osg::ref_ptr<osg::Group> stateOnly = new osg::Group;
            stateOnly->setUserValue("shaderPrefix", std::string("bs/nolighting"));
            stateOnly->getOrCreateStateSet()->addUniform(new osg::Uniform("emissiveMult", 3.f));
            EXPECT_EQ(applyNoLightingMaterialColour(*stateOnly), 0u);
            EXPECT_EQ(stateOnly->getStateSet()->getUniform("selfIllumination"), nullptr);
        }

        TEST(NifOsgNoLightingMaterialColourTest, shouldLeaveADrawableAlone)
        {
            // Instances share their drawables: whatever state one carries belongs to all of them.
            osg::ref_ptr<osg::Geometry> drawable = new osg::Geometry;
            drawable->setUserValue("shaderPrefix", std::string("bs/nolighting"));
            osg::ref_ptr<osg::Material> material = new osg::Material;
            material->setEmission(osg::Material::FRONT_AND_BACK, osg::Vec4f(0.5f, 0.5f, 0.5f, 1.f));
            drawable->getOrCreateStateSet()->setAttributeAndModes(material, osg::StateAttribute::ON);
            const osg::StateSet* before = drawable->getStateSet();
            osg::ref_ptr<osg::Group> root = new osg::Group;
            root->addChild(drawable);

            EXPECT_EQ(applyNoLightingMaterialColour(*root), 0u);
            EXPECT_EQ(drawable->getStateSet(), before);
            EXPECT_EQ(before->getUniform("selfIllumination"), nullptr);
        }

        TEST(NifOsgNoLightingMaterialColourTest, shouldFindEveryShapeBelowTheRoot)
        {
            osg::ref_ptr<osg::Group> root = new osg::Group;
            osg::ref_ptr<osg::Group> part = new osg::Group;
            root->addChild(part);
            osg::ref_ptr<osg::Group> face = makeShape("bs/nolighting", osg::Vec3f(0.051f, 0.051f, 0.051f), 30.f);
            osg::ref_ptr<osg::Group> glass = makeShape("bs/default", osg::Vec3f(0.f, 0.f, 0.f), 1.f);
            osg::ref_ptr<osg::Group> noise = makeShape("bs/nolighting", osg::Vec3f(0.098f, 0.098f, 0.098f), 3.f);
            part->addChild(face);
            part->addChild(glass);
            root->addChild(noise);

            EXPECT_EQ(applyNoLightingMaterialColour(*root), 2u);
            EXPECT_NEAR(getSelfIllumination(*face).x(), 1.53f, 1e-5f);
            EXPECT_NEAR(getSelfIllumination(*noise).x(), 0.294f, 1e-6f);
            EXPECT_EQ(getSelfIllumination(*glass).x(), -1.f);
        }

        TEST(NifOsgNoLightingMaterialColourTest, shouldReplaceAColourItGaveBefore)
        {
            osg::ref_ptr<osg::Group> shape = makeShape("bs/nolighting", osg::Vec3f(0.098f, 0.098f, 0.098f), 3.f);
            applyNoLightingMaterialColour(*shape);
            applyNoLightingMaterialColour(*shape);
            EXPECT_EQ(shape->getStateSet()->getUniformList().count("selfIllumination"), 1u);
            EXPECT_NEAR(getSelfIllumination(*shape).x(), 0.294f, 1e-6f);
        }
    }
}
