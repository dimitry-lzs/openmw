#include "esm4creature.hpp"

#include <components/debug/debuglog.hpp>
#include <components/esm4/creaturemodel.hpp>
#include <components/esm4/creaturetemplate.hpp>
#include <components/esm4/loadlvlc.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/esm4/wanderpackage.hpp>
#include <components/misc/resourcehelpers.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/vfs/manager.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/aiwander.hpp"
#include "../mwmechanics/creaturestats.hpp"
#include "../mwmechanics/falloutactorvalues.hpp"
#include "../mwmechanics/movement.hpp"

#include "../mwphysics/physicssystem.hpp"

#include "../mwrender/animation.hpp"
#include "../mwrender/objects.hpp"
#include "../mwrender/renderinginterface.hpp"

#include "../mwworld/containerstore.hpp"
#include "../mwworld/customdata.hpp"
#include "../mwworld/esmstore.hpp"

namespace MWClass
{
    namespace
    {
        // ACBS flag: a turret, bolted down.
        constexpr std::uint32_t sFlagImmobile = 0x800000;

        // Used until the creature is in the scene and its own gait can be measured: the navigator
        // wants a speed for an actor it is told can walk.
        constexpr float sFallbackSpeed = 80.f;
    }

    class ESM4CreatureCustomData : public MWWorld::TypedCustomData<ESM4CreatureCustomData>
    {
    public:
        // Null for a creature that is not there (see ESM4Creature).
        const ESM4::Creature* mModelRecord = nullptr;
        const ESM4::Creature* mBaseData = nullptr;
        VFS::Path::Normalized mModel;
        std::vector<VFS::Path::Normalized> mParts;
        float mScale = 1.f;
        float mSpeedMultiplier = 1.f;
        // Not rooted to the spot by its traits. Whether it has a gait to walk with is another matter (canWalk).
        bool mMobile = false;
        // Ground covered per second by the walking and running gaits as authored, once measured.
        float mWalkVelocity = -1.f;
        float mRunVelocity = -1.f;

        MWMechanics::CreatureStats mCreatureStats;
        FalloutAV::Sheet mActorValues;
        MWMechanics::Movement mMovement;
        MWWorld::ContainerStore mInventory;
        std::vector<const ESM4::AIPackage*> mAiPackages;
        bool mAiInitialized = false;

        ESM4CreatureCustomData& asESM4CreatureCustomData() override { return *this; }
        const ESM4CreatureCustomData& asESM4CreatureCustomData() const override { return *this; }
    };

    ESM4CreatureCustomData& ESM4Creature::getCustomData(const MWWorld::ConstPtr& ptr)
    {
        // A ConstPtr for the same reason as in ESM4Npc: getModel and getName need the resolved chain.
        MWWorld::RefData& refData = const_cast<MWWorld::RefData&>(ptr.getRefData());
        if (auto* data = refData.getCustomData())
            return data->asESM4CreatureCustomData();

        auto data = std::make_unique<ESM4CreatureCustomData>();

        const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();
        const ESM4::Creature* const base = ptr.get<ESM4::Creature>()->mBase;

        ESM4::CreatureLookup lookup;
        lookup.mCreature = [store](ESM::FormId id) { return store->get<ESM4::Creature>().search(id); };
        lookup.mList = [store](ESM::FormId id) { return store->get<ESM4::LevelledCreature>().search(id); };
        // Seeded by the reference, so a spawn point keeps its creature from one visit to the next
        // and two spawn points of the same list differ.
        const ESM::RefNum refNum = ptr.getCellRef().getRefNum();
        const std::uint32_t seed = refNum.mIndex ^ (static_cast<std::uint32_t>(refNum.mContentFile) << 24);
        const ESM4::CreatureChain chain = ESM4::resolveCreatureChain(*base, ESM4Impl::sDefaultLevel, seed, lookup);

        const ESM4::Creature* const modelRecord
            = chain.mEmpty ? nullptr : ESM4::chooseCreatureTemplate(chain, ESM4::Npc::Template_UseModel);
        if (modelRecord != nullptr)
        {
            const VFS::Path::Normalized skeleton = modelRecord->mModel.getNormalized().empty()
                ? VFS::Path::Normalized()
                : Misc::ResourceHelpers::correctMeshPath(modelRecord->mModel.getNormalized());
            if (!ESM4::isVoidCreatureModel(skeleton, modelRecord->mNif))
            {
                data->mModelRecord = modelRecord;
                data->mModel = modelRecord->mModel.getNormalized();
                const VFS::Manager* vfs = MWBase::Environment::get().getResourceSystem()->getVFS();
                // The game's own data names parts that it does not ship (those of Fallout 3's add-ons).
                for (VFS::Path::Normalized& part : ESM4::creaturePartPaths(skeleton, modelRecord->mNif))
                {
                    if (vfs->exists(part))
                        data->mParts.push_back(std::move(part));
                    else
                        Log(Debug::Verbose)
                            << "ESM4 creature: " << modelRecord->mEditorId << " names a missing part, " << part;
                }
                const ESM4::Creature* const traits = ESM4::chooseCreatureTemplate(chain, ESM4::Npc::Template_UseTraits);
                data->mMobile = (traits->mBaseConfig.fo3.flags & sFlagImmobile) == 0;
            }
        }
        data->mBaseData = ESM4::chooseCreatureTemplate(chain, ESM4::Npc::Template_UseBaseData);

        // The base scale and the speed multiplier go with the stats: every size variant in the
        // game's data ("...Small", "...Large") that sets its own scale keeps its own stats, and the
        // spawn records that are handed one of them by a levelled list defer theirs.
        if (const ESM4::Creature* const stats = ESM4::chooseCreatureTemplate(chain, ESM4::Npc::Template_UseStats))
        {
            if (stats->mBaseScale > 0.f)
                data->mScale = stats->mBaseScale;
            if (stats->mBaseConfig.fo3.speedMultiplier > 0)
                data->mSpeedMultiplier = stats->mBaseConfig.fo3.speedMultiplier / 100.f;
        }

        if (const ESM4::Creature* const packageSource
            = ESM4::chooseCreatureTemplate(chain, ESM4::Npc::Template_UseAIPackage))
        {
            const auto& packages = store->get<ESM4::AIPackage>();
            for (ESM::FormId packageId : packageSource->mAIPackages)
                data->mAiPackages.push_back(packages.search(packageId));
        }

        Log(Debug::Verbose) << "ESM4 creature: " << ptr.getCellRef().getRefId() << " (" << base->mEditorId << ") is "
                            << (data->mModelRecord == nullptr
                                       ? std::string("nothing")
                                       : data->mModelRecord->mEditorId + ", " + std::string(data->mModel.value()))
                            << ", " << data->mParts.size() << " parts, scale " << data->mScale << ", speed x"
                            << data->mSpeedMultiplier << (data->mMobile ? ", mobile" : ", immobile") << ", chain of "
                            << chain.mRecords.size();

        if (!chain.mEmpty)
            data->mActorValues = MWMechanics::FalloutActorValues::makeCreatureSheet(
                { ESM4::chooseCreatureTemplate(chain, ESM4::Npc::Template_UseStats),
                    ESM4::chooseCreatureTemplate(chain, ESM4::Npc::Template_UseAIData), data->mBaseData });

        // Placeholder vitals, as for ESM4Npc: alive, until the game's stats are mapped.
        MWMechanics::DynamicStat<float> vital;
        vital.setBase(50.f);
        vital.setCurrent(50.f);
        data->mCreatureStats.setHealth(vital);
        data->mCreatureStats.setFatigue(vital);

        ESM4CreatureCustomData& res = *data;
        refData.setCustomData(std::move(data));
        return res;
    }

    void ESM4Creature::insertObjectRendering(
        const MWWorld::Ptr& ptr, const std::string& model, MWRender::RenderingInterface& renderingInterface) const
    {
        if (!model.empty())
            renderingInterface.getObjects().insertEsm4Creature(ptr);
    }

    void ESM4Creature::insertObjectPhysics(const MWWorld::Ptr& ptr, const std::string& model, const osg::Quat& rotation,
        MWPhysics::PhysicsSystem& physics) const
    {
        if (!model.empty())
            physics.addActor(ptr, VFS::Path::toNormalized(model));
    }

    VFS::Path::NormalizedView ESM4Creature::getModel(const MWWorld::ConstPtr& ptr) const
    {
        return getCustomData(ptr).mModel;
    }

    const std::vector<VFS::Path::Normalized>& ESM4Creature::getPartModels(const MWWorld::ConstPtr& ptr)
    {
        return getCustomData(ptr).mParts;
    }

    std::string_view ESM4Creature::getName(const MWWorld::ConstPtr& ptr) const
    {
        const ESM4::Creature* const baseData = getCustomData(ptr).mBaseData;
        if (baseData == nullptr)
            return {};
        return baseData->mFullName;
    }

    bool ESM4Creature::canWalk(const MWWorld::ConstPtr& ptr) const
    {
        const ESM4CreatureCustomData& data = getCustomData(ptr);
        // What its gait is worth is known once the creature is in the scene (getWalkSpeed); until then a mobile
        // creature is taken to have one. A raven has none and stays where it is.
        return data.mMobile && data.mWalkVelocity != 0.f;
    }

    MWMechanics::CreatureStats& ESM4Creature::getCreatureStats(const MWWorld::Ptr& ptr) const
    {
        ESM4CreatureCustomData& data = getCustomData(ptr);
        if (!data.mAiInitialized)
        {
            data.mAiInitialized = true;
            // As for ESM4Npc: schedules and conditions are ignored, the first wander-like package
            // makes the creature stroll round where it stands. Creatures do not use furniture.
            if (const auto wander = ESM4::selectWanderPackage(data.mAiPackages); wander && data.mMobile)
            {
                MWMechanics::AiWander aiWander(
                    wander->mRadius, /*duration*/ 0, /*timeOfDay*/ 0, /*idle*/ {}, /*repeat*/ true);
                Log(Debug::Verbose) << "ESM4 AI: creature " << ptr.getCellRef().getRefId()
                                    << " wanders r=" << wander->mRadius;
                data.mCreatureStats.getAiSequence().stack(aiWander, ptr, /*cancelOther*/ false);
            }
            else
                Log(Debug::Verbose) << "ESM4 AI: creature " << ptr.getCellRef().getRefId()
                                    << (data.mMobile ? " has no wander-like package (of " : " is immobile (packages: ")
                                    << data.mAiPackages.size() << ")";
        }
        return data.mCreatureStats;
    }

    MWMechanics::Movement& ESM4Creature::getMovementSettings(const MWWorld::Ptr& ptr) const
    {
        return getCustomData(ptr).mMovement;
    }

    MWWorld::ContainerStore& ESM4Creature::getContainerStore(const MWWorld::Ptr& ptr) const
    {
        return getCustomData(ptr).mInventory;
    }

    osg::Vec3f ESM4Creature::getRotationVector(const MWWorld::Ptr& ptr) const
    {
        MWMechanics::Movement& movement = getMovementSettings(ptr);
        osg::Vec3f vec(movement.mRotation[0], movement.mRotation[1], movement.mRotation[2]);
        movement.mRotation[0] = 0.0f;
        movement.mRotation[1] = 0.0f;
        movement.mRotation[2] = 0.0f;
        return vec;
    }

    void ESM4Creature::adjustPosition(const MWWorld::Ptr& ptr, bool force) const
    {
        MWBase::Environment::get().getWorld()->adjustPosition(ptr, force);
    }

    void ESM4Creature::adjustScale(const MWWorld::ConstPtr& ptr, osg::Vec3f& scale, bool /*rendering*/) const
    {
        scale *= getCustomData(ptr).mScale;
    }

    float ESM4Creature::getGaitScale(const MWWorld::ConstPtr& ptr) const
    {
        return getCustomData(ptr).mScale;
    }

    float ESM4Creature::getWalkSpeed(const MWWorld::Ptr& ptr) const
    {
        ESM4CreatureCustomData& data = getCustomData(ptr);
        if (data.mWalkVelocity < 0.f)
        {
            // Measured off the gait's own root track, which takes the creature's animation: once
            // it is in the scene.
            const MWRender::Animation* const animation = MWBase::Environment::get().getWorld()->getAnimation(ptr);
            if (animation == nullptr)
                return sFallbackSpeed;
            data.mWalkVelocity = animation->getVelocity("walkforward");
            data.mRunVelocity = animation->getVelocity("runforward");
            Log(Debug::Verbose) << "ESM4 creature: " << ptr.getCellRef().getRefId() << " walks " << data.mWalkVelocity
                                << " and runs " << data.mRunVelocity << " units/s as animated, x" << data.mScale
                                << " scale x" << data.mSpeedMultiplier << " speed"
                                << (data.mWalkVelocity > 0.f ? "" : " (no walking gait: it stays where it is)");
        }
        return data.mWalkVelocity * data.mScale * data.mSpeedMultiplier;
    }

    float ESM4Creature::getRunSpeed(const MWWorld::Ptr& ptr) const
    {
        const float walk = getWalkSpeed(ptr);
        const ESM4CreatureCustomData& data = getCustomData(ptr);
        // A creature without a running gait runs at a walk.
        if (data.mRunVelocity <= 0.f)
            return walk;
        return data.mRunVelocity * data.mScale * data.mSpeedMultiplier;
    }

    float ESM4Creature::getMaxSpeed(const MWWorld::Ptr& ptr) const
    {
        const MWMechanics::CreatureStats& stats = getCreatureStats(ptr);
        return stats.getStance(MWMechanics::CreatureStats::Stance_Run) ? getRunSpeed(ptr) : getWalkSpeed(ptr);
    }

    float ESM4Creature::getCurrentSpeed(const MWWorld::Ptr& ptr) const
    {
        const MWMechanics::Movement& movementSettings = getMovementSettings(ptr);
        float moveSpeed = getMaxSpeed(ptr) * movementSettings.mSpeedFactor;
        if (movementSettings.mIsStrafing)
            moveSpeed *= 0.75f;
        return moveSpeed;
    }

    FalloutAV::Sheet& ESM4Creature::getActorValues(const MWWorld::Ptr& ptr)
    {
        return getCustomData(ptr).mActorValues;
    }
}
