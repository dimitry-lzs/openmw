#include "esm4creatureanimation.hpp"

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <osg/Group>
#include <osg/MatrixTransform>
#include <osg/ValueObject>

#include <components/debug/debuglog.hpp>
#include <components/esm4/creaturemodel.hpp>
#include <components/misc/osguservalues.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/nifosg/materialcolour.hpp>
#include <components/resource/keyframemanager.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/resource/scenemanager.hpp>
#include <components/sceneutil/controller.hpp>
#include <components/sceneutil/crtscreen.hpp>
#include <components/sceneutil/keyframe.hpp>
#include <components/sceneutil/skeleton.hpp>
#include <components/settings/values.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/recursivedirectoryiterator.hpp>

#include "../mwclass/esm4creature.hpp"
#include "../mwworld/class.hpp"

#include "esm4skinnedpart.hpp"

namespace MWRender
{
    ESM4CreatureAnimationFiles::ESM4CreatureAnimationFiles() = default;

    ESM4CreatureAnimationFiles::~ESM4CreatureAnimationFiles() = default;

    const std::vector<ESM4::CreatureAnimationFile>& ESM4CreatureAnimationFiles::get(
        VFS::Path::NormalizedView skeleton, Resource::ResourceSystem& resourceSystem)
    {
        const auto known = mFiles.find(skeleton);
        if (known != mFiles.end())
            return known->second;

        std::vector<ESM4::CreatureAnimationCandidate> candidates;
        if (!skeleton.empty())
        {
            // Everything under the skeleton's directory (and whatever else starts with its name) is offered; the
            // candidates are picked out of it.
            for (const VFS::Path::Normalized& file :
                resourceSystem.getVFS()->getRecursiveDirectoryIterator(skeleton.parent()))
            {
                if (!ESM4::isCreatureAnimationCandidate(skeleton, file))
                    continue;
                try
                {
                    const osg::ref_ptr<const SceneUtil::KeyframeHolder> keyframes
                        = resourceSystem.getKeyframeManager()->get(file);
                    if (keyframes == nullptr)
                        continue;
                    for (const std::string& sequence : keyframes->mTextKeys.getGroups())
                        candidates.push_back({ file, sequence });
                }
                catch (const std::exception& e)
                {
                    Log(Debug::Warning) << "Creature animation " << file << " cannot be read: " << e.what();
                }
            }
        }
        std::vector<ESM4::CreatureAnimationFile> files = ESM4::selectCreatureAnimationFiles(candidates);
        Log(Debug::Verbose) << "ESM4 creature: " << skeleton << " has " << files.size() << " movement animations among "
                            << candidates.size() << " files beside it";
        return mFiles.emplace(VFS::Path::Normalized(skeleton), std::move(files)).first->second;
    }

    ESM4CreatureAnimation::ESM4CreatureAnimation(const MWWorld::Ptr& ptr, osg::ref_ptr<osg::Group> parentNode,
        Resource::ResourceSystem* resourceSystem, ESM4CreatureAnimationFiles& animationFiles)
        : Animation(ptr, std::move(parentNode), resourceSystem)
    {
        const VFS::Path::Normalized model = mPtr.getClass().getCorrectedModel(mPtr);
        const std::vector<VFS::Path::Normalized>& parts = MWClass::ESM4Creature::getPartModels(mPtr);

        // A creature made of parts takes only the bones from its skeleton file; one without parts is that file.
        setObjectRoot(model.value(), true, !parts.empty(), false);
        if (mObjectRoot == nullptr)
            return;
        removeControllerCallbacks(*mObjectRoot);

        // Taken before any part joins: part files repeat the names of the bones they bind to.
        const NodeMap& nodeMap = getNodeMap();

        // What a part animates by itself (a screen, a light, a tread) runs on the clock. Left without a source, it
        // would be handed the body's animation time along with the bones.
        const auto frameTime = std::make_shared<SceneUtil::FrameTimeSource>();
        for (const VFS::Path::Normalized& part : parts)
        {
            const osg::ref_ptr<osg::Node> attached = insertPart(part, nodeMap);
            if (attached == nullptr)
                continue;
            SceneUtil::AssignControllerSourcesVisitor assignSources(frameTime);
            attached->accept(assignSources);
        }

        // The screens of a securitron are drawn without lighting, at the brightness their materials state. Only
        // creatures are given this so far: the rest of the game's no-lighting shapes were not looked at.
        const unsigned int coloured = NifOsg::applyNoLightingMaterialColour(*mObjectRoot);
        if (coloured != 0)
            Log(Debug::Verbose) << "ESM4 creature: " << coloured << " no-lighting shapes of "
                                << mPtr.getCellRef().getRefId() << " take their material's emissive colour";

        addAnimSources(model, animationFiles);

        // An extra the game does not draw, for the models the setting names: their screens as cathode ray
        // tubes. A screen is told by the sequences that move its texture, so this comes after them.
        if (SceneUtil::isCrtScreenModel(model.value(), Settings::shaders().mCrtScreens))
            for (const osg::ref_ptr<osg::Node>& shape : getTextureAnimatedShapes())
            {
                SceneUtil::setCrtScreen(*shape);
                Log(Debug::Verbose) << "ESM4 creature: '" << shape->getName() << "' of " << mPtr.getCellRef().getRefId()
                                    << " is drawn as a cathode ray tube";
            }
    }

    osg::ref_ptr<osg::Node> ESM4CreatureAnimation::insertPart(VFS::Path::NormalizedView model, const NodeMap& nodeMap)
    {
        Resource::SceneManager& sceneManager = *mResourceSystem->getSceneManager();
        const osg::ref_ptr<const osg::Node> partTemplate = sceneManager.getTemplate(model);
        if (dynamic_cast<const SceneUtil::Skeleton*>(partTemplate.get()) != nullptr)
            return attachSkinnedEsm4Part(partTemplate.get(), *mObjectRoot, nodeMap, sceneManager, mPtr);

        // A rigid part names the bone it hangs from (the "Prn" string of its file, see NifOsg::Loader).
        std::string bone;
        partTemplate->getUserValue(Misc::OsgUserValues::sParentBone, bone);
        osg::Group* parent = mObjectRoot.get();
        const auto found = nodeMap.find(Misc::StringUtils::lowerCase(bone));
        if (found != nodeMap.end())
            parent = found->second;
        else
            Log(Debug::Warning) << "Creature part " << model << " of " << mPtr.getCellRef().getRefId()
                                << (bone.empty() ? " names no bone to hang from"
                                                 : " hangs from a bone its skeleton lacks: ")
                                << bone;
        // ...and is placed against it by its root's own transform, which the loader keeps out of the scene.
        osg::Matrixf frame;
        const bool hasFrame = partTemplate->getUserValue(Misc::OsgUserValues::sParentBoneTransform, frame);
        if (hasFrame)
        {
            osg::ref_ptr<osg::MatrixTransform> frameNode = new osg::MatrixTransform(frame);
            parent->addChild(frameNode);
            parent = frameNode;
        }
        osg::ref_ptr<osg::Node> instance = sceneManager.getInstance(partTemplate.get());
        sceneManager.attachTo(instance, parent);
        Log(Debug::Verbose) << "ESM4 creature: part " << model << " of " << mPtr.getCellRef().getRefId()
                            << " hangs from " << bone << (hasFrame ? " by its root's own transform" : " as it is");
        return instance;
    }

    void ESM4CreatureAnimation::addAnimSources(
        VFS::Path::NormalizedView skeleton, ESM4CreatureAnimationFiles& animationFiles)
    {
        const std::string baseModel(skeleton.value());
        for (const ESM4::CreatureAnimationFile& file : animationFiles.get(skeleton, *mResourceSystem))
        {
            // From the sequence's name in the file to the group the character controller asks for.
            const std::map<std::string, std::string, std::less<>> renames{ { file.mSequence,
                std::string(file.mGroup) } };
            addSingleAnimSource(file.mPath, baseModel, &renames);
        }
    }
}
