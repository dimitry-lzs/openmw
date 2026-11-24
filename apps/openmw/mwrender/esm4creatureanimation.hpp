#ifndef GAME_RENDER_ESM4CREATUREANIMATION_H
#define GAME_RENDER_ESM4CREATUREANIMATION_H

#include "animation.hpp"

#include <functional>
#include <map>
#include <vector>

#include <components/vfs/pathutil.hpp>

namespace ESM4
{
    struct CreatureAnimationFile;
}

namespace MWRender
{
    /// Which kf file gives which movement group, for every creature skeleton asked about so far.
    ///
    /// What a file holds is the name of the sequence inside, so finding out means opening every candidate. That is
    /// done once per skeleton: the keyframe cache would drop the files nothing plays between one creature and the
    /// next, and each new creature would read them again.
    class ESM4CreatureAnimationFiles
    {
    public:
        ESM4CreatureAnimationFiles();
        ~ESM4CreatureAnimationFiles();

        const std::vector<ESM4::CreatureAnimationFile>& get(
            VFS::Path::NormalizedView skeleton, Resource::ResourceSystem& resourceSystem);

    private:
        std::map<VFS::Path::Normalized, std::vector<ESM4::CreatureAnimationFile>, std::less<>> mFiles;
    };

    /// A FO3/FNV creature: its skeleton file, dressed in the body-part files its record names.
    ///
    /// A part is either skinned, and binds to the skeleton's bones by name, or rigid, and hangs as a whole from the
    /// one bone it names. The animations are the files that lie beside the skeleton (see
    /// ESM4::selectCreatureAnimationFiles).
    class ESM4CreatureAnimation : public Animation
    {
    public:
        ESM4CreatureAnimation(const MWWorld::Ptr& ptr, osg::ref_ptr<osg::Group> parentNode,
            Resource::ResourceSystem* resourceSystem, ESM4CreatureAnimationFiles& animationFiles);

    private:
        /// @param nodeMap The skeleton's own nodes, taken before any part joined it.
        /// @return What was attached, to run visitors over; it is not necessarily a node of the scene.
        osg::ref_ptr<osg::Node> insertPart(VFS::Path::NormalizedView model, const NodeMap& nodeMap);

        void addAnimSources(VFS::Path::NormalizedView skeleton, ESM4CreatureAnimationFiles& animationFiles);
    };
}

#endif // GAME_RENDER_ESM4CREATUREANIMATION_H
