#include "esm4skinnedpart.hpp"

#include <vector>

#include <osg/Group>
#include <osg/NodeVisitor>
#include <osg/StateSet>

#include <components/debug/debuglog.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/resource/scenemanager.hpp>
#include <components/sceneutil/controller.hpp>
#include <components/sceneutil/riggeometry.hpp>

#include "../mwworld/cellref.hpp"
#include "../mwworld/ptr.hpp"

namespace MWRender
{
    namespace
    {
        class RemoveControllerCallbacksVisitor : public osg::NodeVisitor
        {
        public:
            RemoveControllerCallbacksVisitor()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            void apply(osg::Node& node) override
            {
                osg::Callback* callback = node.getUpdateCallback();
                while (callback != nullptr)
                {
                    osg::Callback* next = callback->getNestedCallback();
                    if (dynamic_cast<SceneUtil::Controller*>(callback) != nullptr)
                        node.removeUpdateCallback(callback);
                    callback = next;
                }
                traverse(node);
            }
        };

        class CollectRigGeometriesVisitor : public osg::NodeVisitor
        {
        public:
            struct CollectedRig
            {
                osg::ref_ptr<SceneUtil::RigGeometry> mRig;
                // Statesets of the rig's ancestors, outermost first: textures and
                // materials often sit on parent groups rather than the drawable.
                std::vector<osg::ref_ptr<osg::StateSet>> mInheritedState;
            };

            CollectRigGeometriesVisitor()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            void apply(osg::Drawable& drawable) override
            {
                auto* rig = dynamic_cast<SceneUtil::RigGeometry*>(&drawable);
                if (rig == nullptr)
                    return;
                CollectedRig& collected = mRigs.emplace_back();
                collected.mRig = rig;
                for (osg::Node* node : getNodePath())
                    if (node != &drawable && node->getStateSet() != nullptr)
                        collected.mInheritedState.emplace_back(node->getStateSet());
            }

            std::vector<CollectedRig> mRigs;
        };
    }

    void removeControllerCallbacks(osg::Node& root)
    {
        RemoveControllerCallbacksVisitor visitor;
        root.accept(visitor);
    }

    osg::ref_ptr<osg::Node> attachSkinnedEsm4Part(const osg::Node* partTemplate, osg::Group& objectRoot,
        const Animation::NodeMap& nodeMap, Resource::SceneManager& sceneManager, const MWWorld::Ptr& actor)
    {
        // FNV part files embed a private skeleton fragment so they can render
        // standalone; instancing them wholesale would add duplicate bone-named
        // chains next to the master skeleton. Keep only the rigs, and hang
        // each one under the master bone named as its skin root — the frame
        // RigGeometry's skin-to-skeleton cancellation expects to find on its
        // parent path.
        osg::ref_ptr<osg::Node> instance = sceneManager.getInstance(partTemplate);
        CollectRigGeometriesVisitor collector;
        instance->accept(collector);
        if (collector.mRigs.empty())
        {
            Log(Debug::Warning) << "No rig geometry in skinned part for " << actor.getCellRef().getRefId();
            objectRoot.addChild(instance);
            return instance;
        }
        // The holder is never part of the scene: it exists so callers can run
        // their visitors over every attached rig with one accept().
        osg::ref_ptr<osg::Group> holder = new osg::Group;
        for (const CollectRigGeometriesVisitor::CollectedRig& collected : collector.mRigs)
        {
            // FNV ships two skin conventions: body/armor parts are model-space
            // skins, head parts are root-relative ones (verts and inverse binds
            // in a frame at the head's bind position, recorded as the overall
            // skin transform — translation-only in practice, which keeps the
            // baked verts aligned with the head-local FaceGen morph deltas
            // applied later). The pipeline computes bone matrices against the
            // master skeleton, which pairs only with the model-space kind, so
            // rewrite root-relative skins before binding.
            collected.mRig->normalizeSkinTransform();
            osg::Group* parent = &objectRoot;
            const auto found = nodeMap.find(Misc::StringUtils::lowerCase(collected.mRig->getRootBone()));
            if (found != nodeMap.end())
                parent = found->second;
            // Rebuild the dropped ancestry's state as a chain of plain groups
            // (they carry no transforms, so the skin-to-skeleton frame search
            // still finds the bone on the rig's parent path).
            osg::ref_ptr<osg::Node> nodeToAdd = collected.mRig;
            for (auto it = collected.mInheritedState.rbegin(); it != collected.mInheritedState.rend(); ++it)
            {
                osg::ref_ptr<osg::Group> stateGroup = new osg::Group;
                stateGroup->setStateSet(*it);
                stateGroup->addChild(nodeToAdd);
                nodeToAdd = stateGroup;
            }
            parent->addChild(nodeToAdd);
            collected.mRig->getOrCreateUserDataContainer()->addUserObject(new Resource::TemplateRef(partTemplate));
            // The chain rather than the bare rig: the shape's textures can sit
            // on any link of it, and callers swap them per actor.
            holder->addChild(nodeToAdd);
        }
        return holder;
    }
}
