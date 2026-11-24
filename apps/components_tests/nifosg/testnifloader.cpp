#include "../nif/node.hpp"

#include <components/misc/osguservalues.hpp>
#include <components/nif/extra.hpp>
#include <components/nif/node.hpp>
#include <components/nif/property.hpp>
#include <components/nif/texture.hpp>
#include <components/nifosg/nifloader.hpp>
#include <components/resource/bgsmfilemanager.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/sceneutil/serialize.hpp>
#include <components/sceneutil/texturetype.hpp>
#include <components/vfs/manager.hpp>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <osg/Transform>

#include <osg/BlendFunc>
#include <osg/Material>
#include <osg/NodeVisitor>
#include <osg/PolygonOffset>
#include <osg/Uniform>
#include <osgDB/Registry>

#include <algorithm>
#include <array>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using namespace testing;
    using namespace NifOsg;
    using namespace Nif::Testing;

    constexpr VFS::Path::NormalizedView testNif("test.nif");

    struct BaseNifOsgLoaderTest
    {
        VFS::Manager mVfs;
        Resource::ImageManager mImageManager{ &mVfs, 0 };
        Resource::BgsmFileManager mMaterialManager{ &mVfs, 0 };
        const osgDB::ReaderWriter* mReaderWriter = osgDB::Registry::instance()->getReaderWriterForExtension("osgt");
        osg::ref_ptr<osgDB::Options> mOptions = new osgDB::Options;

        BaseNifOsgLoaderTest()
        {
            SceneUtil::registerSerializers();

            if (mReaderWriter == nullptr)
                throw std::runtime_error("osgt reader writer is not found");

            mOptions->setPluginStringData("fileType", "Ascii");
            mOptions->setPluginStringData("WriteImageHint", "UseExternal");
        }

        std::string serialize(const osg::Node& node) const
        {
            std::stringstream stream;
            mReaderWriter->writeNode(node, stream, mOptions);
            std::string result;
            for (std::string line; std::getline(stream, line);)
            {
                if (line.starts_with('#'))
                    continue;
                line.erase(line.find_last_not_of(" \t\n\r\f\v") + 1);
                result += line;
                result += '\n';
            }
            return result;
        }
    };

    struct NifOsgLoaderTest : Test, BaseNifOsgLoaderTest
    {
    };

    // Every value of a user value under the loaded result.
    struct FindStringUserValue : osg::NodeVisitor
    {
        explicit FindStringUserValue(const std::string& name)
            : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            , mName(name)
        {
        }

        void apply(osg::Node& node) override
        {
            std::string value;
            if (node.getUserValue(mName, value))
                mValues.push_back(value);
            traverse(node);
        }

        std::string mName;
        std::vector<std::string> mValues;
    };

    TEST_F(NifOsgLoaderTest, shouldRecordTheBoneARigidPartHangsFrom)
    {
        Nif::NiStringExtraData parent;
        parent.mRecordType = Nif::RC_NiStringExtraData;
        parent.mName = "Prn";
        parent.mData = "Bip01 Head";
        Nif::NiNode node;
        init(node);
        node.mExtraList.push_back(Nif::ExtraPtr(&parent));
        Nif::NIFFile file(testNif);
        file.mRoots.push_back(&node);

        auto result = Loader::load(file, &mImageManager, &mMaterialManager);

        // On the scene's own root, which the optimizer cannot remove: the node made for the file's root is
        // redundant to it.
        std::string bone;
        ASSERT_TRUE(result->getUserValue(Misc::OsgUserValues::sParentBone, bone));
        EXPECT_EQ(bone, "Bip01 Head");
        FindStringUserValue find(Misc::OsgUserValues::sParentBone);
        result->accept(find);
        EXPECT_EQ(find.mValues, std::vector<std::string>{ "Bip01 Head" });
    }

    // eyessetblue.nif of the dog: a half turn on the root, which puts the eyeballs into the sockets of the head
    // they hang from. The reader has dropped it from the node, as for every root.
    TEST_F(NifOsgLoaderTest, shouldRecordTheRootTransformOfAPartThatHangsFromABone)
    {
        Nif::NiStringExtraData parent;
        parent.mRecordType = Nif::RC_NiStringExtraData;
        parent.mName = "Prn";
        parent.mData = "Bip01 Head";
        Nif::NiNode node;
        init(node);
        node.mExtraList.push_back(Nif::ExtraPtr(&parent));
        Nif::NiTransform turn = Nif::NiTransform::getIdentity();
        turn.mRotation.mValues[0][0] = 0.f;
        turn.mRotation.mValues[0][1] = 1.f;
        turn.mRotation.mValues[1][0] = 1.f;
        turn.mRotation.mValues[1][1] = 0.f;
        turn.mRotation.mValues[2][2] = -1.f;
        node.mDiscardedRootTransform = turn;
        Nif::NIFFile file(testNif);
        file.mRoots.push_back(&node);

        auto result = Loader::load(file, &mImageManager, &mMaterialManager);

        osg::Matrixf matrix;
        ASSERT_TRUE(result->getUserValue(Misc::OsgUserValues::sParentBoneTransform, matrix));
        EXPECT_EQ(matrix, osg::Matrixf(turn.toMatrix()));
        // Not in the scene itself.
        EXPECT_EQ(osg::computeLocalToWorld(osg::NodePath{ result.get(), result->asGroup()->getChild(0) }),
            osg::Matrix::identity());
    }

    TEST_F(NifOsgLoaderTest, shouldNotRecordARootTransformThatIsIdentityOrHasNoBone)
    {
        Nif::NiStringExtraData parent;
        parent.mRecordType = Nif::RC_NiStringExtraData;
        parent.mName = "Prn";
        parent.mData = "Bip01 Head";
        Nif::NiNode attached;
        init(attached);
        attached.mExtraList.push_back(Nif::ExtraPtr(&parent));
        attached.mDiscardedRootTransform = Nif::NiTransform::getIdentity();
        Nif::NiNode placed;
        init(placed);
        Nif::NiTransform turn = Nif::NiTransform::getIdentity();
        turn.mScale = 2.f;
        placed.mDiscardedRootTransform = turn;

        for (Nif::NiNode* node : { &attached, &placed })
        {
            Nif::NIFFile file(testNif);
            file.mRoots.push_back(node);
            auto result = Loader::load(file, &mImageManager, &mMaterialManager);
            osg::Matrixf matrix;
            EXPECT_FALSE(result->getUserValue(Misc::OsgUserValues::sParentBoneTransform, matrix));
        }
    }

    // Only the file's root speaks for the file: all 56 creature parts of Fallout: New Vegas that name a bone do
    // it there.
    TEST_F(NifOsgLoaderTest, shouldNotTakeAParentBoneFromBelowTheRoot)
    {
        Nif::NiStringExtraData parent;
        parent.mRecordType = Nif::RC_NiStringExtraData;
        parent.mName = "Prn";
        parent.mData = "Bip01 Head";
        Nif::NiNode child;
        init(child);
        child.mExtraList.push_back(Nif::ExtraPtr(&parent));
        Nif::NiNode node;
        init(node);
        node.mChildren = Nif::NiAVObjectList{ Nif::NiAVObjectPtr(&child) };
        Nif::NIFFile file(testNif);
        file.mRoots.push_back(&node);

        auto result = Loader::load(file, &mImageManager, &mMaterialManager);

        FindStringUserValue find(Misc::OsgUserValues::sParentBone);
        result->accept(find);
        EXPECT_TRUE(find.mValues.empty());
    }

    TEST_F(NifOsgLoaderTest, shouldNotTakeOtherStringsForAParentBone)
    {
        Nif::NiStringExtraData other;
        other.mRecordType = Nif::RC_NiStringExtraData;
        other.mName = "UPB";
        other.mData = "Bip01 Head";
        Nif::NiStringExtraData empty;
        empty.mRecordType = Nif::RC_NiStringExtraData;
        empty.mName = "Prn";
        Nif::NiNode node;
        init(node);
        node.mExtraList.push_back(Nif::ExtraPtr(&other));
        node.mExtraList.push_back(Nif::ExtraPtr(&empty));
        Nif::NIFFile file(testNif);
        file.mRoots.push_back(&node);

        auto result = Loader::load(file, &mImageManager, &mMaterialManager);

        FindStringUserValue find(Misc::OsgUserValues::sParentBone);
        result->accept(find);
        EXPECT_TRUE(find.mValues.empty());
    }

    TEST_F(NifOsgLoaderTest, shouldLoadFileWithDefaultNode)
    {
        Nif::NiAVObject node;
        init(node);
        Nif::NIFFile file(testNif);
        file.mRoots.push_back(&node);
        auto result = Loader::load(file, &mImageManager, &mMaterialManager);
        EXPECT_EQ(serialize(*result), R"(
osg::Group {
  UniqueID 1
  DataVariance STATIC
  UserDataContainer TRUE {
    osg::DefaultUserDataContainer {
      UniqueID 2
      UDC_UserObjects 1 {
        osg::StringValueObject {
          UniqueID 3
          Name "fileHash"
        }
      }
    }
  }
  Children 1 {
    osg::Group {
      UniqueID 4
      DataVariance STATIC
      UserDataContainer TRUE {
        osg::DefaultUserDataContainer {
          UniqueID 5
          UDC_UserObjects 1 {
            osg::UIntValueObject {
              UniqueID 6
              Name "recordIndex"
              Value 4294967295
            }
          }
        }
      }
    }
  }
}
)");
    }

    std::string formatOsgNodeForBSShaderProperty(std::string_view shaderPrefix)
    {
        std::ostringstream oss;
        oss << R"(
osg::Group {
  UniqueID 1
  DataVariance STATIC
  UserDataContainer TRUE {
    osg::DefaultUserDataContainer {
      UniqueID 2
      UDC_UserObjects 1 {
        osg::StringValueObject {
          UniqueID 3
          Name "fileHash"
        }
      }
    }
  }
  Children 1 {
    osg::Group {
      UniqueID 4
      DataVariance STATIC
      UserDataContainer TRUE {
        osg::DefaultUserDataContainer {
          UniqueID 5
          UDC_UserObjects 2 {
            osg::UIntValueObject {
              UniqueID 6
              Name "recordIndex"
              Value 4294967295
            }
            osg::StringValueObject {
              UniqueID 7
              Name "shaderPrefix"
              Value ")"
            << shaderPrefix << R"("
            }
          }
        }
      }
      StateSet TRUE {
        osg::StateSet {
          UniqueID 8
        }
      }
    }
  }
}
)";
        return oss.str();
    }

    std::string formatOsgNodeForBSLightingShaderProperty(std::string_view shaderPrefix)
    {
        std::ostringstream oss;
        oss << R"(
osg::Group {
  UniqueID 1
  DataVariance STATIC
  UserDataContainer TRUE {
    osg::DefaultUserDataContainer {
      UniqueID 2
      UDC_UserObjects 1 {
        osg::StringValueObject {
          UniqueID 3
          Name "fileHash"
        }
      }
    }
  }
  Children 1 {
    osg::Group {
      UniqueID 4
      DataVariance STATIC
      UserDataContainer TRUE {
        osg::DefaultUserDataContainer {
          UniqueID 5
          UDC_UserObjects 2 {
            osg::UIntValueObject {
              UniqueID 6
              Name "recordIndex"
              Value 4294967295
            }
            osg::StringValueObject {
              UniqueID 7
              Name "shaderPrefix"
              Value ")"
            << shaderPrefix << R"("
            }
          }
        }
      }
      StateSet TRUE {
        osg::StateSet {
          UniqueID 8
          ModeList 1 {
            GL_DEPTH_TEST ON
          }
          AttributeList 1 {
            osg::Depth {
              UniqueID 9
              Function LEQUAL
            }
            Value OFF
          }
        }
      }
    }
  }
}
)";
        return oss.str();
    }

    struct ShaderPrefixParams
    {
        unsigned int mShaderType;
        std::string_view mExpectedShaderPrefix;
    };

    struct NifOsgLoaderBSShaderPrefixTest : TestWithParam<ShaderPrefixParams>, BaseNifOsgLoaderTest
    {
        static constexpr std::array sParams = {
            ShaderPrefixParams{ static_cast<unsigned int>(Nif::BSShaderType::ShaderType_Default), "bs/default" },
            ShaderPrefixParams{ static_cast<unsigned int>(Nif::BSShaderType::ShaderType_NoLighting), "bs/nolighting" },
            ShaderPrefixParams{ static_cast<unsigned int>(Nif::BSShaderType::ShaderType_Tile), "bs/default" },
            ShaderPrefixParams{ std::numeric_limits<unsigned int>::max(), "bs/default" },
        };
    };

    TEST_P(NifOsgLoaderBSShaderPrefixTest, shouldAddShaderPrefix)
    {
        Nif::NiAVObject node;
        init(node);
        Nif::BSShaderPPLightingProperty property;
        property.mRecordType = Nif::RC_BSShaderPPLightingProperty;
        property.mTextureSet = nullptr;
        property.mController = nullptr;
        property.mType = GetParam().mShaderType;
        node.mProperties.push_back(Nif::RecordPtrT<Nif::NiProperty>(&property));
        Nif::NIFFile file(testNif);
        file.mRoots.push_back(&node);
        auto result = Loader::load(file, &mImageManager, &mMaterialManager);
        EXPECT_EQ(serialize(*result), formatOsgNodeForBSShaderProperty(GetParam().mExpectedShaderPrefix));
    }

    INSTANTIATE_TEST_SUITE_P(Params, NifOsgLoaderBSShaderPrefixTest, ValuesIn(NifOsgLoaderBSShaderPrefixTest::sParams));

    struct NifOsgLoaderBSLightingShaderPrefixTest : TestWithParam<ShaderPrefixParams>, BaseNifOsgLoaderTest
    {
        static constexpr std::array sParams = {
            ShaderPrefixParams{
                static_cast<unsigned int>(Nif::BSLightingShaderType::ShaderType_Default), "bs/default" },
            ShaderPrefixParams{ static_cast<unsigned int>(Nif::BSLightingShaderType::ShaderType_Cloud), "bs/default" },
            ShaderPrefixParams{ std::numeric_limits<unsigned int>::max(), "bs/default" },
        };
    };

    TEST_P(NifOsgLoaderBSLightingShaderPrefixTest, shouldAddShaderPrefix)
    {
        Nif::NiAVObject node;
        init(node);
        Nif::BSLightingShaderProperty property;
        property.mRecordType = Nif::RC_BSLightingShaderProperty;
        property.mTextureSet = nullptr;
        property.mController = nullptr;
        property.mType = GetParam().mShaderType;
        property.mShaderFlags1 |= Nif::BSShaderFlags1::BSSFlag1_DepthTest;
        property.mShaderFlags2 |= Nif::BSShaderFlags2::BSSFlag2_DepthWrite;
        node.mProperties.push_back(Nif::RecordPtrT<Nif::NiProperty>(&property));
        Nif::NIFFile file(testNif);
        file.mRoots.push_back(&node);
        auto result = Loader::load(file, &mImageManager, &mMaterialManager);
        EXPECT_EQ(serialize(*result), formatOsgNodeForBSLightingShaderProperty(GetParam().mExpectedShaderPrefix));
    }

    INSTANTIATE_TEST_SUITE_P(
        Params, NifOsgLoaderBSLightingShaderPrefixTest, ValuesIn(NifOsgLoaderBSLightingShaderPrefixTest::sParams));

    // FO3/FNV shader properties can request blending and decal rendering through their own flags, without
    // an NiAlphaProperty on the shape (e.g. the baked blob shadow plane in clutter/hospital/gurney01.nif).
    struct NifOsgLoaderFO3ShaderFlagsTest : Test, BaseNifOsgLoaderTest
    {
        Nif::NiTriShape mShape;
        Nif::NiTriShapeData mData;
        Nif::NiAlphaProperty mAlphaProperty;

        NifOsgLoaderFO3ShaderFlagsTest()
        {
            init(mShape);
            mData.mVertices = { osg::Vec3f(0, 0, 0), osg::Vec3f(1, 0, 0), osg::Vec3f(0, 1, 0) };
            mData.mNumVertices = 3;
            mData.mColors = { osg::Vec4f(0, 0, 0, 0.6f), osg::Vec4f(0, 0, 0, 0.6f), osg::Vec4f(0, 0, 0, 0) };
            mData.mTriangles = { 0, 1, 2 };
            mShape.mData = Nif::NiGeometryDataPtr(&mData);
            mShape.mShaderProperty = nullptr;
            mShape.mAlphaProperty = nullptr;

            init(static_cast<Nif::NiObjectNET&>(mAlphaProperty));
            mAlphaProperty.mRecordType = Nif::RC_NiAlphaProperty;
            mAlphaProperty.mFlags = 0; // blending off
            mAlphaProperty.mThreshold = 0;
        }

        template <class Property>
        void initShaderProperty(Property& property, Nif::RecordType type, unsigned int flags1)
        {
            init(static_cast<Nif::NiObjectNET&>(property));
            property.mRecordType = type;
            property.mType = static_cast<unsigned int>(Nif::BSShaderType::ShaderType_NoLighting);
            property.mShaderFlags1 = flags1;
            mShape.mProperties.push_back(Nif::RecordPtrT<Nif::NiProperty>(&property));
        }

        osg::ref_ptr<osg::Node> load()
        {
            Nif::NIFFile file(testNif);
            file.mVersion = Nif::NIFFile::VER_BGS;
            file.mBethVersion = Nif::NIFFile::BethVersion::BETHVER_FO3;
            file.mRoots.push_back(&mShape);
            return Loader::load(file, &mImageManager, &mMaterialManager);
        }

        // The drawable properties land on the group the loader creates for the shape's NIF node.
        static const osg::StateSet* findStateSetWith(const osg::Node& node, osg::StateAttribute::Type type)
        {
            if (const osg::StateSet* stateset = node.getStateSet())
                if (stateset->getAttribute(type) != nullptr)
                    return stateset;
            if (const osg::Group* group = node.asGroup())
                for (unsigned int i = 0; i < group->getNumChildren(); ++i)
                    if (const osg::StateSet* found = findStateSetWith(*group->getChild(i), type))
                        return found;
            return nullptr;
        }
    };

    TEST_F(NifOsgLoaderFO3ShaderFlagsTest, shouldBlendNoLightingShapeWithVertexAlphaFlagAndNoAlphaProperty)
    {
        Nif::BSShaderNoLightingProperty property;
        initShaderProperty(property, Nif::RC_BSShaderNoLightingProperty, Nif::BSSFlag1_VertexAlpha);
        auto result = load();
        const osg::StateSet* stateset = findStateSetWith(*result, osg::StateAttribute::BLENDFUNC);
        ASSERT_NE(stateset, nullptr);
        const auto* blendFunc
            = static_cast<const osg::BlendFunc*>(stateset->getAttribute(osg::StateAttribute::BLENDFUNC));
        EXPECT_EQ(blendFunc->getSource(), osg::BlendFunc::SRC_ALPHA);
        EXPECT_EQ(blendFunc->getDestination(), osg::BlendFunc::ONE_MINUS_SRC_ALPHA);
        EXPECT_EQ(stateset->getMode(GL_BLEND) & osg::StateAttribute::ON, osg::StateAttribute::ON);
        EXPECT_EQ(stateset->getRenderingHint(), osg::StateSet::TRANSPARENT_BIN);
    }

    TEST_F(NifOsgLoaderFO3ShaderFlagsTest, shouldNotBlendNoLightingShapeWithoutVertexAlphaFlag)
    {
        Nif::BSShaderNoLightingProperty property;
        initShaderProperty(property, Nif::RC_BSShaderNoLightingProperty, 0);
        auto result = load();
        EXPECT_EQ(findStateSetWith(*result, osg::StateAttribute::BLENDFUNC), nullptr);
    }

    TEST_F(NifOsgLoaderFO3ShaderFlagsTest, shouldLetAlphaPropertyOverrideVertexAlphaFlag)
    {
        Nif::BSShaderNoLightingProperty property;
        initShaderProperty(property, Nif::RC_BSShaderNoLightingProperty, Nif::BSSFlag1_VertexAlpha);
        mShape.mProperties.push_back(Nif::RecordPtrT<Nif::NiProperty>(&mAlphaProperty));
        auto result = load();
        EXPECT_EQ(findStateSetWith(*result, osg::StateAttribute::BLENDFUNC), nullptr);
    }

    TEST_F(NifOsgLoaderFO3ShaderFlagsTest, shouldNotBlendLitShapeWithVertexAlphaFlag)
    {
        Nif::BSShaderPPLightingProperty property;
        property.mTextureSet = nullptr;
        initShaderProperty(property, Nif::RC_BSShaderPPLightingProperty, Nif::BSSFlag1_VertexAlpha);
        auto result = load();
        EXPECT_EQ(findStateSetWith(*result, osg::StateAttribute::BLENDFUNC), nullptr);
    }

    // FO3/FNV hair meshes are painted cyan with a varying red: the hair shader reads the green channel as
    // how strongly the hair tint applies. As a material colour that paint turns light hair teal (Doc
    // Mitchell's grey), and on dark hair nobody notices.
    TEST_F(NifOsgLoaderFO3ShaderFlagsTest, shouldNotUseHairVertexPaintAsMaterialColour)
    {
        Nif::BSShaderPPLightingProperty property;
        property.mTextureSet = nullptr;
        initShaderProperty(property, Nif::RC_BSShaderPPLightingProperty, Nif::BSSFlag1_Hair | Nif::BSSFlag1_Specular);
        auto result = load();
        const osg::StateSet* stateset = findStateSetWith(*result, osg::StateAttribute::MATERIAL);
        ASSERT_NE(stateset, nullptr);
        const auto* material = static_cast<const osg::Material*>(stateset->getAttribute(osg::StateAttribute::MATERIAL));
        EXPECT_EQ(material->getColorMode(), osg::Material::OFF);
    }

    TEST_F(NifOsgLoaderFO3ShaderFlagsTest, shouldKeepVertexColoursOfOtherLitShapesAsMaterialColour)
    {
        Nif::BSShaderPPLightingProperty property;
        property.mTextureSet = nullptr;
        initShaderProperty(property, Nif::RC_BSShaderPPLightingProperty, Nif::BSSFlag1_Specular);
        auto result = load();
        const osg::StateSet* stateset = findStateSetWith(*result, osg::StateAttribute::MATERIAL);
        ASSERT_NE(stateset, nullptr);
        const auto* material = static_cast<const osg::Material*>(stateset->getAttribute(osg::StateAttribute::MATERIAL));
        EXPECT_EQ(material->getColorMode(), osg::Material::AMBIENT_AND_DIFFUSE);
    }

    // The shader defines of the skin and hair shaders follow from which maps a shape has bound, and
    // the actor code finds the maps again by these names to swap in an NPC's own.
    struct NifOsgLoaderFO3TextureRolesTest : NifOsgLoaderFO3ShaderFlagsTest
    {
        Nif::BSShaderTextureSet mTextureSet;
        Nif::BSShaderPPLightingProperty mProperty;

        void initLitShape(Nif::BSShaderType type, unsigned int flags1, std::vector<std::string> textures)
        {
            mTextureSet.mTextures = std::move(textures);
            mProperty.mTextureSet = mTextureSet.mTextures.empty() ? nullptr : Nif::BSShaderTextureSetPtr(&mTextureSet);
            initShaderProperty(mProperty, Nif::RC_BSShaderPPLightingProperty, flags1 | Nif::BSSFlag1_Specular);
            mProperty.mType = static_cast<unsigned int>(type);
        }

        static void collectRoles(const osg::Node& node, std::vector<std::string>& roles, bool& hasHairTint)
        {
            if (const osg::StateSet* stateset = node.getStateSet())
            {
                for (unsigned int unit = 0; unit < stateset->getNumTextureAttributeLists(); ++unit)
                    if (const osg::StateAttribute* role
                        = stateset->getTextureAttribute(unit, SceneUtil::TextureType::AttributeType))
                        roles.push_back(role->getName());
                if (const osg::Uniform* tint = stateset->getUniform("hairTint"))
                {
                    osg::Vec3f value;
                    hasHairTint = tint->get(value) && value == osg::Vec3f(0.5f, 0.5f, 0.5f);
                }
            }
            if (const osg::Group* group = node.asGroup())
                for (unsigned int i = 0; i < group->getNumChildren(); ++i)
                    collectRoles(*group->getChild(i), roles, hasHairTint);
        }

        std::vector<std::string> loadRoles(bool* hasHairTint = nullptr)
        {
            const osg::ref_ptr<osg::Node> result = load();
            std::vector<std::string> roles;
            bool tint = false;
            collectRoles(*result, roles, tint);
            if (hasHairTint != nullptr)
                *hasHairTint = tint;
            std::sort(roles.begin(), roles.end());
            return roles;
        }
    };

    TEST_F(NifOsgLoaderFO3TextureRolesTest, skinShapeGetsANeutralFaceGenMapAndNoGlowSlot)
    {
        initLitShape(Nif::BSShaderType::ShaderType_Skin, 0, { "skin.dds", "skin_n.dds", "skin_sk.dds" });
        bool hairTint = true;
        EXPECT_EQ(loadRoles(&hairTint), (std::vector<std::string>{ "diffuseMap", "faceGenMap", "normalMap" }));
        EXPECT_FALSE(hairTint);
    }

    TEST_F(NifOsgLoaderFO3TextureRolesTest, skinShapeWithoutATextureSetStillGetsAFaceGenMap)
    {
        initLitShape(Nif::BSShaderType::ShaderType_Skin, 0, {});
        EXPECT_EQ(loadRoles(), (std::vector<std::string>{ "faceGenMap" }));
    }

    TEST_F(NifOsgLoaderFO3TextureRolesTest, hairShapeBindsItsThirdSlotAsTheHairLayerWithANeutralTint)
    {
        initLitShape(
            Nif::BSShaderType::ShaderType_Default, Nif::BSSFlag1_Hair, { "hair.dds", "hair_n.dds", "hair_hl.dds" });
        bool hairTint = false;
        EXPECT_EQ(loadRoles(&hairTint), (std::vector<std::string>{ "diffuseMap", "hairLayerMap", "normalMap" }));
        EXPECT_TRUE(hairTint);
    }

    TEST_F(NifOsgLoaderFO3TextureRolesTest, hairShapeWithoutALayerGetsATransparentOne)
    {
        initLitShape(Nif::BSShaderType::ShaderType_Default, Nif::BSSFlag1_Hair, { "hair.dds", "hair_n.dds", "" });
        bool hairTint = false;
        EXPECT_EQ(loadRoles(&hairTint), (std::vector<std::string>{ "diffuseMap", "hairLayerMap", "normalMap" }));
        EXPECT_TRUE(hairTint);
    }

    TEST_F(NifOsgLoaderFO3TextureRolesTest, hairShapeWithoutATextureSetGetsATransparentLayer)
    {
        initLitShape(Nif::BSShaderType::ShaderType_Default, Nif::BSSFlag1_Hair, {});
        bool hairTint = false;
        EXPECT_EQ(loadRoles(&hairTint), (std::vector<std::string>{ "hairLayerMap" }));
        EXPECT_TRUE(hairTint);
    }

    TEST_F(NifOsgLoaderFO3TextureRolesTest, otherLitShapeKeepsItsThirdSlotAsGlow)
    {
        initLitShape(Nif::BSShaderType::ShaderType_Default, 0, { "wall.dds", "wall_n.dds", "wall_g.dds" });
        bool hairTint = true;
        EXPECT_EQ(loadRoles(&hairTint), (std::vector<std::string>{ "diffuseMap", "emissiveMap", "normalMap" }));
        EXPECT_FALSE(hairTint);
    }

    TEST_F(NifOsgLoaderFO3ShaderFlagsTest, shouldOffsetDecalShape)
    {
        Nif::BSShaderNoLightingProperty property;
        initShaderProperty(property, Nif::RC_BSShaderNoLightingProperty, Nif::BSSFlag1_Decal);
        auto result = load();
        EXPECT_NE(findStateSetWith(*result, osg::StateAttribute::POLYGONOFFSET), nullptr);
    }

    TEST_F(NifOsgLoaderFO3ShaderFlagsTest, shouldNotOffsetShapeWithoutDecalFlag)
    {
        Nif::BSShaderNoLightingProperty property;
        initShaderProperty(property, Nif::RC_BSShaderNoLightingProperty, 0);
        auto result = load();
        EXPECT_EQ(findStateSetWith(*result, osg::StateAttribute::POLYGONOFFSET), nullptr);
    }
}
