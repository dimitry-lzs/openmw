#include <components/facegen/paths.hpp>

#include <components/testing/util.hpp>
#include <components/vfs/manager.hpp>

#include <gtest/gtest.h>

#include <memory>

namespace FaceGen
{
    namespace
    {
        constexpr VFS::Path::NormalizedView head("meshes/characters/head/headhuman.nif");
        constexpr VFS::Path::NormalizedView hair("meshes/characters/hair/hairbase.nif");

        TEST(FaceGenPathsTest, basisFilesSitNextToTheMeshUnderItsName)
        {
            EXPECT_EQ(getShapeBasisPath(head).value(), "meshes/characters/head/headhuman.egm");
            EXPECT_EQ(getTextureBasisPath(head).value(), "meshes/characters/head/headhuman.egt");
        }

        TEST(FaceGenPathsTest, aHairMeshHasOneShapeBasisPerVariant)
        {
            EXPECT_EQ(getShapeBasisPath(hair, sNoHatVariant).value(), "meshes/characters/hair/hairbasenohat.egm");
            EXPECT_EQ(getShapeBasisPath(hair, sHatVariant).value(), "meshes/characters/hair/hairbasehat.egm");
        }

        TEST(FaceGenPathsTest, aPathWithoutAnExtensionHasNoBasis)
        {
            EXPECT_TRUE(getShapeBasisPath(VFS::Path::NormalizedView("meshes/characters/head")).value().empty());
            // a dot in a directory name is not an extension
            EXPECT_TRUE(getTextureBasisPath(VFS::Path::NormalizedView("meshes/v1.2/head")).value().empty());
            EXPECT_TRUE(getShapeBasisPath(VFS::Path::NormalizedView()).value().empty());
        }

        TEST(FaceGenPathsTest, aMeshIsReshapedWhenAnyOfItsBasisFilesShips)
        {
            const std::unique_ptr<const VFS::Manager> vfs = TestingOpenMW::createTestVFS({
                { VFS::Path::Normalized("meshes/characters/head/headhuman.egm"), nullptr },
                { VFS::Path::Normalized("meshes/characters/hair/hairbasenohat.egm"), nullptr },
                { VFS::Path::Normalized("meshes/characters/hair/hairbunhat.egm"), nullptr },
                { VFS::Path::Normalized("meshes/clutter/bottle.nif"), nullptr },
            });
            EXPECT_TRUE(hasShapeBasis(head, *vfs));
            EXPECT_TRUE(hasShapeBasis(hair, *vfs));
            EXPECT_TRUE(hasShapeBasis(VFS::Path::NormalizedView("meshes/characters/hair/hairbun.nif"), *vfs));
            EXPECT_FALSE(hasShapeBasis(VFS::Path::NormalizedView("meshes/clutter/bottle.nif"), *vfs));
            EXPECT_FALSE(hasShapeBasis(VFS::Path::NormalizedView("meshes/clutter/bottle"), *vfs));
        }
    }
}
