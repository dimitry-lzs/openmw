#ifndef GAME_MWCLASS_ESM4CREATURE_H
#define GAME_MWCLASS_ESM4CREATURE_H

#include <vector>

#include <components/esm4/loadcrea.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwgui/tooltips.hpp"

#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/registeredclass.hpp"

#include "esm4base.hpp"

namespace FalloutAV
{
    class Sheet;
}

namespace MWClass
{
    class ESM4CreatureCustomData;

    /// FO3/FNV creatures: animals, robots, mutants. A mechanics actor like ESM4Npc, built from a
    /// skeleton and the body-part files its record names.
    ///
    /// A creature record can defer each of its aspects to a template, which may be a levelled
    /// list, so what stands at a reference is settled per reference (see
    /// ESM4::resolveCreatureChain); a reference whose list comes up with nothing, or with the
    /// game's "void" creature, is in the cell without a model, a body or a place in the mechanics.
    class ESM4Creature final : public MWWorld::RegisteredClass<ESM4Creature>
    {
    public:
        ESM4Creature()
            : MWWorld::RegisteredClass<ESM4Creature>(ESM4::Creature::sRecordId)
        {
        }

        MWWorld::Ptr copyToCellImpl(const MWWorld::ConstPtr& ptr, MWWorld::CellStore& cell) const override
        {
            const MWWorld::LiveCellRef<ESM4::Creature>* ref = ptr.get<ESM4::Creature>();
            return MWWorld::Ptr(cell.insert(ref), &cell);
        }

        void insertObjectRendering(const MWWorld::Ptr& ptr, const std::string& model,
            MWRender::RenderingInterface& renderingInterface) const override;

        void insertObject(const MWWorld::Ptr& ptr, const std::string& model, const osg::Quat& rotation,
            MWPhysics::PhysicsSystem& physics) const override
        {
            insertObjectPhysics(ptr, model, rotation, physics);
        }

        void insertObjectPhysics(const MWWorld::Ptr& ptr, const std::string& model, const osg::Quat& rotation,
            MWPhysics::PhysicsSystem& physics) const override;

        bool hasToolTip(const MWWorld::ConstPtr& ptr) const override { return !getModel(ptr).empty(); }
        MWGui::ToolTipInfo getToolTipInfo(const MWWorld::ConstPtr& ptr, int count) const override
        {
            return ESM4Impl::getToolTipInfo(getName(ptr), count);
        }

        /// The skeleton; empty for a creature that is not there.
        VFS::Path::NormalizedView getModel(const MWWorld::ConstPtr& ptr) const override;
        std::string_view getName(const MWWorld::ConstPtr& ptr) const override;

        bool useAnim() const override { return true; }

        // See ESM4Npc: the mechanics' actor path, without the ESM3-only NPC paths.
        bool isActor() const override { return true; }

        // Not immobile (turrets), and with a walking gait among its animation files.
        bool canWalk(const MWWorld::ConstPtr& ptr) const override;

        MWMechanics::CreatureStats& getCreatureStats(const MWWorld::Ptr& ptr) const override;
        MWMechanics::Movement& getMovementSettings(const MWWorld::Ptr& ptr) const override;
        osg::Vec3f getRotationVector(const MWWorld::Ptr& ptr) const override;
        void adjustPosition(const MWWorld::Ptr& ptr, bool force) const override;

        /// The creature's base scale, which the game applies on top of the reference's.
        void adjustScale(const MWWorld::ConstPtr& ptr, osg::Vec3f& scale, bool rendering) const override;
        float getGaitScale(const MWWorld::ConstPtr& ptr) const override;

        /// What its own gait animations cover in a second, at its base scale and speed multiplier:
        /// at that speed the animation plays at its authored rate times the multiplier and the
        /// feet do not slide.
        float getWalkSpeed(const MWWorld::Ptr& ptr) const override;
        float getRunSpeed(const MWWorld::Ptr& ptr) const override;
        float getMaxSpeed(const MWWorld::Ptr& ptr) const override;
        float getCurrentSpeed(const MWWorld::Ptr& ptr) const override;

        float getSkill(const MWWorld::Ptr& ptr, ESM::RefId id) const override { return 0.f; }
        float getCapacity(const MWWorld::Ptr& ptr) const override { return 1000.f; }
        float getEncumbrance(const MWWorld::Ptr& ptr) const override { return 0.f; }

        MWWorld::ContainerStore& getContainerStore(const MWWorld::Ptr& ptr) const override;

        /// The body-part files, beside the skeleton; none for a creature that is not there.
        static const std::vector<VFS::Path::Normalized>& getPartModels(const MWWorld::ConstPtr& ptr);
        /// The FNV actor values (MWMechanics::FalloutActorValues).
        static FalloutAV::Sheet& getActorValues(const MWWorld::Ptr& ptr);

    private:
        static ESM4CreatureCustomData& getCustomData(const MWWorld::ConstPtr& ptr);
    };
}

#endif // GAME_MWCLASS_ESM4CREATURE_H
