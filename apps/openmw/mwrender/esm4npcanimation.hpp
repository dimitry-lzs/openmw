#ifndef GAME_RENDER_ESM4NPCANIMATION_H
#define GAME_RENDER_ESM4NPCANIMATION_H

#include "animation.hpp"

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

    private:
        osg::ref_ptr<osg::Node> insertPart(std::string_view model, osg::Group* rigidParent = nullptr);
        osg::ref_ptr<osg::Node> attachSkinnedPart(const osg::Node* partTemplate);
        void applyFaceGenMorphs(osg::Node* partNode, std::string_view model, const ESM4::Npc& traits);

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
