#ifndef GAME_MWCLASS_ESM4ACTOR_H
#define GAME_MWCLASS_ESM4ACTOR_H

#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loadnpc.hpp>

#include "../mwgui/tooltips.hpp"

#include "../mwrender/objects.hpp"
#include "../mwrender/renderinginterface.hpp"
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
    class ESM4Npc final : public MWWorld::RegisteredClass<ESM4Npc>
    {
    public:
        ESM4Npc()
            : MWWorld::RegisteredClass<ESM4Npc>(ESM4::Npc::sRecordId)
        {
        }

        MWWorld::Ptr copyToCellImpl(const MWWorld::ConstPtr& ptr, MWWorld::CellStore& cell) const override
        {
            const MWWorld::LiveCellRef<ESM4::Npc>* ref = ptr.get<ESM4::Npc>();
            return MWWorld::Ptr(cell.insert(ref), &cell);
        }

        void insertObjectRendering(const MWWorld::Ptr& ptr, const std::string& model,
            MWRender::RenderingInterface& renderingInterface) const override
        {
            renderingInterface.getObjects().insertNPC(ptr);
        }

        void insertObject(const MWWorld::Ptr& ptr, const std::string& model, const osg::Quat& rotation,
            MWPhysics::PhysicsSystem& physics) const override
        {
            insertObjectPhysics(ptr, model, rotation, physics);
        }

        void insertObjectPhysics(const MWWorld::Ptr& ptr, const std::string& model, const osg::Quat& rotation,
            MWPhysics::PhysicsSystem& physics) const override;

        bool hasToolTip(const MWWorld::ConstPtr& ptr) const override { return true; }
        MWGui::ToolTipInfo getToolTipInfo(const MWWorld::ConstPtr& ptr, int count) const override
        {
            return ESM4Impl::getToolTipInfo(getName(ptr), count);
        }

        VFS::Path::NormalizedView getModel(const MWWorld::ConstPtr& ptr) const override;
        std::string_view getName(const MWWorld::ConstPtr& ptr) const override;

        bool useAnim() const override { return true; }

        // Routes MechanicsManager::add to the actor path: a CharacterController
        // in actor mode (movement state machine, root-motion accumulation) and
        // per-frame AI/stats updates. isNpc() deliberately stays false — it
        // gates three ESM3-only paths (the mPtr.get<ESM::NPC>() cast in the
        // character controller, drowning via getNpcStats, crime pursuit) that
        // would misread ESM4 records.
        bool isActor() const override { return true; }

        // isMobile() (= canSwim || canWalk || canFly) gates AiWander outright,
        // and canWalk() also feeds the navigator's walk flag for pathfinding.
        bool canWalk(const MWWorld::ConstPtr& ptr) const override { return true; }

        // Only bipedal actors play turn-in-place animations (turnleft/turnright,
        // loaded from mtturnleft/mtturnright.kf); it also selects the humanoid
        // weapon-priority and combat-AI paths.
        bool isBipedal(const MWWorld::ConstPtr& ptr) const override { return true; }

        MWMechanics::CreatureStats& getCreatureStats(const MWWorld::Ptr& ptr) const override;
        MWMechanics::Movement& getMovementSettings(const MWWorld::Ptr& ptr) const override;
        osg::Vec3f getRotationVector(const MWWorld::Ptr& ptr) const override;
        void adjustPosition(const MWWorld::Ptr& ptr, bool force) const override;
        // getWalkSpeed feeds the navigator's Flag_walk gate (canWalk() alone
        // is not enough) and the pathfinding area costs.
        float getWalkSpeed(const MWWorld::Ptr& ptr) const override;
        float getRunSpeed(const MWWorld::Ptr& ptr) const override;
        float getMaxSpeed(const MWWorld::Ptr& ptr) const override;
        float getCurrentSpeed(const MWWorld::Ptr& ptr) const override;

        // Reached once the actor moves or has a physics body (movement and
        // fall/landing blocks in the character controller); the base class
        // implementations throw.
        float getSkill(const MWWorld::Ptr& ptr, ESM::RefId id) const override { return 0.f; }
        float getCapacity(const MWWorld::Ptr& ptr) const override { return 1000.f; }
        float getEncumbrance(const MWWorld::Ptr& ptr) const override { return 0.f; }

        // Empty for now (rendered equipment comes from the custom data lists,
        // not from here). hasInventoryStore() stays false so nothing casts it
        // to an InventoryStore.
        MWWorld::ContainerStore& getContainerStore(const MWWorld::Ptr& ptr) const override;

        static const ESM4::Npc* getTraitsRecord(const MWWorld::Ptr& ptr);
        static const ESM4::Npc* getBaseDataRecord(const MWWorld::Ptr& ptr);
        /// The record (the NPC's own or a template's) whose factions apply.
        static const ESM4::Npc* getFactionsRecord(const MWWorld::Ptr& ptr);
        static const ESM4::Npc* getInventoryRecord(const MWWorld::Ptr& ptr);
        static const ESM4::Race* getRace(const MWWorld::Ptr& ptr);
        static bool isFemale(const MWWorld::Ptr& ptr);
        static const std::vector<const ESM4::Armor*>& getEquippedArmor(const MWWorld::Ptr& ptr);
        static const std::vector<const ESM4::Clothing*>& getEquippedClothing(const MWWorld::Ptr& ptr);
        /// The FNV actor values (MWMechanics::FalloutActorValues).
        static FalloutAV::Sheet& getActorValues(const MWWorld::Ptr& ptr);

    private:
        static ESM4NpcCustomData& getCustomData(const MWWorld::ConstPtr& ptr);
    };
}

#endif // GAME_MWCLASS_ESM4ACTOR_H
