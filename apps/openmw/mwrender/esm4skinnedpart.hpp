#ifndef GAME_RENDER_ESM4SKINNEDPART_H
#define GAME_RENDER_ESM4SKINNEDPART_H

#include <osg/ref_ptr>

#include "animation.hpp"

namespace osg
{
    class Group;
    class Node;
}

namespace Resource
{
    class SceneManager;
}

namespace MWWorld
{
    class Ptr;
}

namespace MWRender
{
    /// Strips the controllers a FO3/FNV skeleton file carries on its own nodes.
    ///
    /// Such a skeleton.nif has a NiTransformController on every bone plus vis and morph controllers: the Gamebryo
    /// export rig's controller set, which the original engine drives through NiControllerManager by swapping
    /// interpolators in from kf sequences. OpenMW instead clones kf controllers directly onto the bones, so the
    /// embedded ones must go -- left in place, Animation's controller-source assignment wakes them the moment any
    /// animation plays and they override every bone with the rig's own curves.
    void removeControllerCallbacks(osg::Node& root);

    /// Binds a skinned FO3/FNV part to an actor's master skeleton.
    ///
    /// Part files embed a private skeleton fragment so that they can render standalone. Only their rigs are kept,
    /// each hung under the master bone named as its skin root.
    /// @param partTemplate The cached part; it is instanced, never modified.
    /// @param objectRoot The actor's object root, the parent for rigs whose skin root is not a bone of the actor.
    /// @param nodeMap The actor's nodes by lower-case name.
    /// @param actor Named in the warning about a part without rigs.
    /// @return A group holding every attached rig, which is not itself part of the scene; or, for a part without
    /// rigs, the whole instance, added to \a objectRoot.
    osg::ref_ptr<osg::Node> attachSkinnedEsm4Part(const osg::Node* partTemplate, osg::Group& objectRoot,
        const Animation::NodeMap& nodeMap, Resource::SceneManager& sceneManager, const MWWorld::Ptr& actor);
}

#endif // GAME_RENDER_ESM4SKINNEDPART_H
