#include "falloutanimcommands.hpp"

#include <components/esm4/loadidle.hpp>
#include <components/misc/resourcehelpers.hpp>
#include <components/misc/strings/lower.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwrender/animation.hpp"
#include "../mwrender/blendmask.hpp"
#include "../mwrender/esm4npcanimation.hpp"

#include "../mwworld/class.hpp"

#include "character.hpp"

namespace MWMechanics::FalloutAnim
{
    namespace
    {
        MWRender::Animation* animationOf(const MWWorld::Ptr& ptr)
        {
            MWBase::World* world = MWBase::Environment::get().getWorld();
            return world == nullptr ? nullptr : world->getAnimation(ptr);
        }
    }

    bool playGroup(const MWWorld::Ptr& ptr, std::string_view group, int flags, std::string& why)
    {
        const std::string name = Misc::StringUtils::lowerCase(group);
        MWRender::Animation* animation = animationOf(ptr);
        if (animation == nullptr)
        {
            why = "no 3D";
            return false;
        }
        if (!animation->hasAnimation(name))
        {
            // The game finds the sequence in the mesh's own controller manager;
            // this engine adds no source for those yet, so an activator's
            // Forward/Left/... is not found.
            why = "no animation group '" + name + "' on its model";
            return false;
        }
        if (ptr.getClass().isActor())
            return MWBase::Environment::get().getMechanicsManager()->playAnimationGroup(ptr, name, 0, 1, true);
        // The original stops the object's other sequences and starts this one
        // once (its flags are a blend time, not a loop count).
        animation->play(
            name, MWMechanics::Priority_Scripted, MWRender::BlendMask_All, false, 1.f, "start", "stop", 0.f, 0, false);
        (void)flags;
        return true;
    }

    bool isAnimPlaying(const MWWorld::Ptr& ptr, std::string_view group)
    {
        const MWRender::Animation* animation = animationOf(ptr);
        if (animation == nullptr)
            return false;
        if (!group.empty())
            return animation->isPlaying(Misc::StringUtils::lowerCase(group));
        // No group: anything the scripts started is playing.
        return !animation->upperBodyReady();
    }

    std::string idleGroup(const ESM4::IdleAnimation& idle)
    {
        return "fnvidle_" + Misc::StringUtils::lowerCase(idle.mEditorId);
    }

    bool playIdle(const MWWorld::Ptr& actor, const ESM4::IdleAnimation& idle, std::string& why)
    {
        if (!actor.getClass().isActor())
        {
            why = "not an actor";
            return false;
        }
        auto* npc = dynamic_cast<MWRender::ESM4NpcAnimation*>(animationOf(actor));
        if (npc == nullptr)
        {
            why = "no FNV NPC animation (not in the scene, or a creature)";
            return false;
        }
        if (idle.mModel.empty())
        {
            why = "the idle names no animation file";
            return false;
        }
        const std::string group = idleGroup(idle);
        // Already playing that idle: the original does nothing.
        if (npc->isPlaying(group))
            return true;
        // An actor whose special idle has not finished is busy and starts no
        // other (Script::PlayIdleFunction). Sitting is the furniture's idle
        // here: laid over the seated pose, a standing idle pops the body
        // forward (filmed, report fnv-commands).
        for (std::string_view seated :
            { "sitloop", "stoolloop", "sitenterfront", "sitenterback", "sitenterleft", "sitenterright", "stoolenter",
                "sitexitfront", "sitexitback", "sitexitleft", "sitexitright", "stoolexit" })
            if (npc->isPlaying(seated))
            {
                why = "busy: seated (" + std::string(seated) + ")";
                return false;
            }
        const VFS::Path::Normalized kf = Misc::ResourceHelpers::correctMeshPath(idle.mModel.getNormalized());
        if (!npc->addScriptedIdleSource(kf, group))
        {
            why = "no sequence in " + kf.value();
            return false;
        }
        return MWBase::Environment::get().getMechanicsManager()->playAnimationGroup(actor, group, 0, 1, true);
    }
}
