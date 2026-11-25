#include <components/sceneutil/crtscreen.hpp>

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include <osg/BlendFunc>
#include <osg/Group>
#include <osg/StateSet>
#include <osg/Uniform>

namespace SceneUtil
{
    namespace
    {
        std::string getDefine(const osg::Node& node)
        {
            const osg::StateSet* stateset = node.getStateSet();
            if (stateset == nullptr)
                return "no state";
            const auto found = stateset->getDefineList().find("CRT_SCREEN");
            if (found == stateset->getDefineList().end())
                return "none";
            return found->second.first;
        }

        osg::ref_ptr<osg::Group> makeShape(bool blended)
        {
            osg::ref_ptr<osg::Group> shape = new osg::Group;
            osg::StateSet* stateset = shape->getOrCreateStateSet();
            stateset->addUniform(new osg::Uniform("emissiveMult", 3.f));
            if (blended)
            {
                stateset->setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE), osg::StateAttribute::ON);
                stateset->setMode(GL_BLEND, osg::StateAttribute::ON);
            }
            return shape;
        }

        TEST(SceneUtilCrtScreenTest, shouldMatchAModelUnderAListedDirectory)
        {
            const std::vector<std::string> list{ "meshes/creatures/nvsecuritron/" };
            EXPECT_TRUE(isCrtScreenModel("meshes/creatures/nvsecuritron/skeleton.nif", list));
            EXPECT_TRUE(isCrtScreenModel("meshes/creatures/nvsecuritron/nvsecuritronvictorscreen01.nif", list));
            EXPECT_FALSE(isCrtScreenModel("meshes/creatures/nvmrhouse/skeleton.nif", list));
            // The start of the path, not any part of it.
            EXPECT_FALSE(isCrtScreenModel("meshes/dlc/meshes/creatures/nvsecuritron/skeleton.nif", list));
        }

        TEST(SceneUtilCrtScreenTest, shouldReadAnEntryHoweverItIsWritten)
        {
            // As a person types it into a settings file: either slash, any case, spaces round it.
            const std::vector<std::string> list{ " Meshes\\Creatures\\NVSecuritron\\ " };
            EXPECT_TRUE(isCrtScreenModel("meshes/creatures/nvsecuritron/skeleton.nif", list));
        }

        TEST(SceneUtilCrtScreenTest, shouldMatchNothingWithAnEmptyList)
        {
            EXPECT_FALSE(isCrtScreenModel("meshes/creatures/nvsecuritron/skeleton.nif", {}));
            // An empty entry (a trailing comma in the file) is not "every model".
            EXPECT_FALSE(isCrtScreenModel("meshes/creatures/nvsecuritron/skeleton.nif", { "", "  " }));
        }

        TEST(SceneUtilCrtScreenTest, shouldMatchOneOfSeveralEntries)
        {
            const std::vector<std::string> list{ "meshes/creatures/nvmrhouse/", "meshes/creatures/nvsecuritron/" };
            EXPECT_TRUE(isCrtScreenModel("meshes/creatures/nvsecuritron/skeleton.nif", list));
        }

        TEST(SceneUtilCrtScreenTest, shouldMarkAnOpaqueShapeAsThePicture)
        {
            osg::ref_ptr<osg::Group> shape = makeShape(false);
            setCrtScreen(*shape);
            EXPECT_EQ(getDefine(*shape), "1");
        }

        TEST(SceneUtilCrtScreenTest, shouldMarkABlendedShapeAsALayerOverThePicture)
        {
            osg::ref_ptr<osg::Group> shape = makeShape(true);
            setCrtScreen(*shape);
            EXPECT_EQ(getDefine(*shape), "2");
        }

        TEST(SceneUtilCrtScreenTest, shouldLeaveTheSharedStateSetAsItWas)
        {
            osg::ref_ptr<osg::Group> shape = makeShape(true);
            const osg::ref_ptr<osg::StateSet> shared = shape->getStateSet();
            setCrtScreen(*shape);
            EXPECT_NE(shape->getStateSet(), shared.get());
            EXPECT_TRUE(shared->getDefineList().empty());
            // What the shape was drawn with comes along.
            EXPECT_NE(shape->getStateSet()->getUniform("emissiveMult"), nullptr);
            EXPECT_EQ(shape->getStateSet()->getMode(GL_BLEND) & osg::StateAttribute::ON, osg::StateAttribute::ON);
        }

        TEST(SceneUtilCrtScreenTest, shouldMarkAShapeThatHadNoStateOfItsOwn)
        {
            osg::ref_ptr<osg::Group> shape = new osg::Group;
            setCrtScreen(*shape);
            EXPECT_EQ(getDefine(*shape), "1");
        }
    }
}
