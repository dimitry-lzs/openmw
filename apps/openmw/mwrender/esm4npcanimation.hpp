#ifndef GAME_RENDER_ESM4NPCANIMATION_H
#define GAME_RENDER_ESM4NPCANIMATION_H

#include "animation.hpp"

#include <vector>

#include <components/vfs/pathutil.hpp>

namespace osg
{
    class Texture2D;
}

namespace ESM4
{
    struct Npc;
}

namespace MWRender
{
    class ESM4NpcAnimation : public Animation
    {
    public:
        ESM4NpcAnimation(
            const MWWorld::Ptr& ptr, osg::ref_ptr<osg::Group> parentNode, Resource::ResourceSystem* resourceSystem);

        /// Adds the kf file of an IDLE record as an animation source whose
        /// sequence plays as \a group (PlayIdle, falloutanimcommands.cpp).
        /// \return false when the file is missing or holds no sequence.
        bool addScriptedIdleSource(VFS::Path::NormalizedView kf, const std::string& group);

    private:
        /// @param rigid Set to whether the part hangs off a bone as a whole (true) or is skinned (false).
        osg::ref_ptr<osg::Node> insertPart(
            std::string_view model, osg::Group* rigidParent = nullptr, bool* rigid = nullptr);
        osg::ref_ptr<osg::Node> attachSkinnedPart(const osg::Node* partTemplate);
        /// insertPart() for the parts of a head the game builds through FaceGen: the race's eyes,
        /// mouth and teeth, and an NPC's hair, brows and beard.
        osg::ref_ptr<osg::Node> insertFaceGenPart(std::string_view model, osg::Group* headNode);

        // The FaceGen coordinates the actor's face is built from: its race's
        // face for its sex plus its own offsets (FaceGen::combineCoefficients).
        struct FaceGenFace
        {
            std::vector<float> mSymShape;
            std::vector<float> mAsymShape;
            std::vector<float> mSymTexture;

            bool hasShape() const;
        };

        /// Conforms every shape under the part to the face, with the given .egm basis.
        void morphPart(osg::Node* partNode, const VFS::Path::Normalized& egmPath, const FaceGenFace& face);
        /// The texture the skin shader adds to the diffuse map, from the given .egt
        /// basis; nullptr when there is no such file.
        osg::ref_ptr<osg::Texture2D> createFaceGenMap(const VFS::Path::Normalized& egtPath, const FaceGenFace& face);

        // Works for FO3/FONV/TES5
        void insertHeadParts(const std::vector<ESM::FormId>& partIds, std::set<uint32_t>& usedHeadPartTypes);

        void updateParts();
        void updatePartsTES4(const ESM4::Npc& traits);
        void updatePartsFONV(const ESM4::Npc& traits);
        void updatePartsTES5(const ESM4::Npc& traits);

        void addFonvAnimSources(const std::string& baseModel);
    };
}

#endif // GAME_RENDER_ESM4NPCANIMATION_H
