#include "esm4npc.hpp"

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadarmo.hpp>
#include <components/esm4/loadclas.hpp>
#include <components/esm4/loadclot.hpp>
#include <components/esm4/loadlvli.hpp>
#include <components/esm4/loadlvln.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadotft.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/esm4/loadrace.hpp>
#include <components/esm4/wanderpackage.hpp>

#include <components/misc/resourcehelpers.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/aiwander.hpp"
#include "../mwmechanics/creaturestats.hpp"
#include "../mwmechanics/falloutactorvalues.hpp"
#include "../mwmechanics/movement.hpp"

#include "../mwphysics/physicssystem.hpp"

#include "../mwworld/containerstore.hpp"
#include "../mwworld/customdata.hpp"
#include "../mwworld/esmstore.hpp"

#include "esm4base.hpp"

namespace MWClass
{
    template <class LevelledRecord, class TargetRecord>
    static std::vector<const TargetRecord*> withBaseTemplates(
        const TargetRecord* rec, int level = MWClass::ESM4Impl::sDefaultLevel)
    {
        std::vector<const TargetRecord*> res{ rec };
        while (true)
        {
            const TargetRecord* newRec
                = MWClass::ESM4Impl::resolveLevelled<ESM4::LevelledNpc, ESM4::Npc>(rec->mBaseTemplate, level);
            if (!newRec || newRec == rec)
                return res;
            res.push_back(rec = newRec);
        }
    }

    static const ESM4::Npc* chooseTemplate(const std::vector<const ESM4::Npc*>& recs, uint16_t flag)
    {
        for (const auto* rec : recs)
        {
            if (rec->mIsTES4)
                return rec;
            else if (rec->mIsFONV)
            {
                // TODO: FO3 should use this branch as well. But it is not clear how to distinguish FO3 from
                // TES5. Currently FO3 uses wrong template flags that can lead to "ESM4 NPC traits not found"
                // exception the NPC will not be added to the scene. But in any way it shouldn't cause a crash.
                if (!(rec->mBaseConfig.fo3.templateFlags & flag))
                    return rec;
            }
            else if (rec->mIsFO4)
            {
                if (!(rec->mBaseConfig.fo4.templateFlags & flag))
                    return rec;
            }
            else if (!(rec->mBaseConfig.tes5.templateFlags & flag))
                return rec;
        }
        return nullptr;
    }

    class ESM4NpcCustomData : public MWWorld::TypedCustomData<ESM4NpcCustomData>
    {
    public:
        const ESM4::Npc* mTraits;
        const ESM4::Npc* mBaseData;
        const ESM4::Npc* mFactions; // the record whose faction list applies
        const ESM4::Npc* mInventoryRecord; // the record whose CNTO list applies
        const ESM4::Race* mRace;
        bool mIsFemale;

        // TODO: Use InventoryStore instead (currently doesn't support ESM4 objects)
        std::vector<const ESM4::Armor*> mEquippedArmor;
        std::vector<const ESM4::Clothing*> mEquippedClothing;

        MWMechanics::CreatureStats mCreatureStats;
        FalloutAV::Sheet mActorValues;
        MWMechanics::Movement mMovement;
        MWWorld::ContainerStore mInventory;
        std::vector<const ESM4::AIPackage*> mAiPackages;
        bool mAiInitialized = false;

        ESM4NpcCustomData& asESM4NpcCustomData() override { return *this; }
        const ESM4NpcCustomData& asESM4NpcCustomData() const override { return *this; }
    };

    ESM4NpcCustomData& ESM4Npc::getCustomData(const MWWorld::ConstPtr& ptr)
    {
        // Note: the argument is ConstPtr because this function is used in `getModel` and `getName`
        // which are virtual and work with ConstPtr. `getModel` and `getName` use custom data
        // because they require a lot of work including levelled records resolving and it would be
        // stupid to not to cache the results. Maybe we should stop using ConstPtr at all
        // to avoid such workarounds.
        MWWorld::RefData& refData = const_cast<MWWorld::RefData&>(ptr.getRefData());

        if (auto* data = refData.getCustomData())
            return data->asESM4NpcCustomData();

        auto data = std::make_unique<ESM4NpcCustomData>();

        const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();
        const ESM4::Npc* const base = ptr.get<ESM4::Npc>()->mBase;
        auto npcRecs = withBaseTemplates<ESM4::LevelledNpc, ESM4::Npc>(base);

        data->mTraits = chooseTemplate(npcRecs, ESM4::Npc::Template_UseTraits);

        if (data->mTraits == nullptr)
            Log(Debug::Warning) << "Traits are not found for ESM4 NPC base record: \"" << base->mEditorId << "\" ("
                                << ESM::RefId(base->mId) << ")";

        data->mBaseData = chooseTemplate(npcRecs, ESM4::Npc::Template_UseBaseData);
        data->mFactions = chooseTemplate(npcRecs, ESM4::Npc::Template_UseFactions);
        data->mInventoryRecord = chooseTemplate(npcRecs, ESM4::Npc::Template_UseInventory);

        if (data->mBaseData == nullptr)
            Log(Debug::Warning) << "Base data is not found for ESM4 NPC base record: \"" << base->mEditorId << "\" ("
                                << ESM::RefId(base->mId) << ")";

        if (data->mTraits != nullptr)
        {
            data->mRace = store->get<ESM4::Race>().find(data->mTraits->mRace);
            if (data->mTraits->mIsTES4)
                data->mIsFemale = data->mTraits->mBaseConfig.tes4.flags & ESM4::Npc::TES4_Female;
            else if (data->mTraits->mIsFONV)
                data->mIsFemale = data->mTraits->mBaseConfig.fo3.flags & ESM4::Npc::FO3_Female;
            else if (data->mTraits->mIsFO4)
                data->mIsFemale
                    = data->mTraits->mBaseConfig.fo4.flags & ESM4::Npc::TES5_Female; // FO4 flags are the same as TES5
            else
                data->mIsFemale = data->mTraits->mBaseConfig.tes5.flags & ESM4::Npc::TES5_Female;
        }

        if (auto inv = chooseTemplate(npcRecs, ESM4::Npc::Template_UseInventory))
        {
            for (const ESM4::InventoryItem& item : inv->mInventory)
            {
                if (auto* armor
                    = ESM4Impl::resolveLevelled<ESM4::LevelledItem, ESM4::Armor>(ESM::FormId::fromUint32(item.item)))
                    data->mEquippedArmor.push_back(armor);
                else if (data->mTraits != nullptr && data->mTraits->mIsTES4)
                {
                    const auto* clothing = ESM4Impl::resolveLevelled<ESM4::LevelledItem, ESM4::Clothing>(
                        ESM::FormId::fromUint32(item.item));
                    if (clothing)
                        data->mEquippedClothing.push_back(clothing);
                }
            }
            if (!inv->mDefaultOutfit.isZeroOrUnset())
            {
                if (const ESM4::Outfit* outfit = store->get<ESM4::Outfit>().search(inv->mDefaultOutfit))
                {
                    for (ESM::FormId itemId : outfit->mInventory)
                        if (auto* armor = ESM4Impl::resolveLevelled<ESM4::LevelledItem, ESM4::Armor>(itemId))
                            data->mEquippedArmor.push_back(armor);
                }
                else
                    Log(Debug::Error) << "Outfit not found: " << ESM::RefId(inv->mDefaultOutfit);
            }
        }

        if (auto packageSource = chooseTemplate(npcRecs, ESM4::Npc::Template_UseAIPackage))
        {
            const auto& packages = store->get<ESM4::AIPackage>();
            for (ESM::FormId packageId : packageSource->mAIPackages)
                data->mAiPackages.push_back(packages.search(packageId));
        }

        if (base->mIsFONV)
        {
            FalloutAV::NpcRecords records;
            records.mStats = chooseTemplate(npcRecs, ESM4::Npc::Template_UseStats);
            records.mAIData = chooseTemplate(npcRecs, ESM4::Npc::Template_UseAIData);
            records.mBaseData = data->mBaseData;
            if (data->mTraits != nullptr)
                records.mClass = store->get<ESM4::Class>().search(data->mTraits->mClass);
            data->mActorValues = MWMechanics::FalloutActorValues::makeNpcSheet(records);
        }

        // Placeholder vitals: enough to keep the mechanics-actor path alive
        // (mDead stays false — never seed health below 1) until real FNV
        // stats are mapped.
        MWMechanics::DynamicStat<float> vital;
        vital.setBase(50.f);
        vital.setCurrent(50.f);
        data->mCreatureStats.setHealth(vital);
        data->mCreatureStats.setFatigue(vital);

        ESM4NpcCustomData& res = *data;
        refData.setCustomData(std::move(data));
        return res;
    }

    const std::vector<const ESM4::Armor*>& ESM4Npc::getEquippedArmor(const MWWorld::Ptr& ptr)
    {
        return getCustomData(ptr).mEquippedArmor;
    }

    const std::vector<const ESM4::Clothing*>& ESM4Npc::getEquippedClothing(const MWWorld::Ptr& ptr)
    {
        return getCustomData(ptr).mEquippedClothing;
    }

    FalloutAV::Sheet& ESM4Npc::getActorValues(const MWWorld::Ptr& ptr)
    {
        return getCustomData(ptr).mActorValues;
    }

    const ESM4::Npc* ESM4Npc::getTraitsRecord(const MWWorld::Ptr& ptr)
    {
        return getCustomData(ptr).mTraits;
    }

    const ESM4::Npc* ESM4Npc::getBaseDataRecord(const MWWorld::Ptr& ptr)
    {
        return getCustomData(ptr).mBaseData;
    }

    const ESM4::Npc* ESM4Npc::getFactionsRecord(const MWWorld::Ptr& ptr)
    {
        return getCustomData(ptr).mFactions;
    }

    const ESM4::Npc* ESM4Npc::getInventoryRecord(const MWWorld::Ptr& ptr)
    {
        return getCustomData(ptr).mInventoryRecord;
    }

    const ESM4::Race* ESM4Npc::getRace(const MWWorld::Ptr& ptr)
    {
        return getCustomData(ptr).mRace;
    }

    bool ESM4Npc::isFemale(const MWWorld::Ptr& ptr)
    {
        return getCustomData(ptr).mIsFemale;
    }

    VFS::Path::NormalizedView ESM4Npc::getModel(const MWWorld::ConstPtr& ptr) const
    {
        const ESM4NpcCustomData& data = getCustomData(ptr);
        if (data.mTraits == nullptr)
            return {};
        // FNV keeps the skeleton model on the NPC record; race models are empty.
        if (data.mTraits->mIsTES4 || data.mTraits->mIsFONV)
            return data.mTraits->mModel.getNormalized();
        return data.mIsFemale ? data.mRace->mModelFemale.getNormalized() : data.mRace->mModelMale.getNormalized();
    }

    std::string_view ESM4Npc::getName(const MWWorld::ConstPtr& ptr) const
    {
        const ESM4::Npc* const baseData = getCustomData(ptr).mBaseData;
        if (baseData == nullptr)
            return {};
        return baseData->mFullName;
    }

    void ESM4Npc::insertObjectPhysics(const MWWorld::Ptr& ptr, const std::string& model, const osg::Quat& rotation,
        MWPhysics::PhysicsSystem& physics) const
    {
        physics.addActor(ptr, VFS::Path::toNormalized(model));
    }

    MWMechanics::CreatureStats& ESM4Npc::getCreatureStats(const MWWorld::Ptr& ptr) const
    {
        ESM4NpcCustomData& data = getCustomData(ptr);
        if (!data.mAiInitialized)
        {
            data.mAiInitialized = true;
            // Milestone approximation: package schedules and conditions are
            // ignored; the first wander-like package makes the NPC stroll
            // around its spawn point all day. Sandbox packages additionally
            // let the NPC use furniture within the radius.
            if (const auto wander = ESM4::selectWanderPackage(data.mAiPackages))
            {
                MWMechanics::AiWander aiWander(
                    wander->mRadius, /*duration*/ 0, /*timeOfDay*/ 0, /*idle*/ {}, /*repeat*/ true);
                if (wander->mIsSandbox)
                    aiWander.setFonvSandbox(wander->mSandboxFlags);
                Log(Debug::Verbose) << "ESM4 AI: " << ptr.getCellRef().getRefId() << " wanders r=" << wander->mRadius
                                    << " sandbox=" << wander->mIsSandbox << " flags=" << wander->mSandboxFlags;
                data.mCreatureStats.getAiSequence().stack(aiWander, ptr, /*cancelOther*/ false);
            }
            else
                Log(Debug::Verbose) << "ESM4 AI: " << ptr.getCellRef().getRefId() << " has no wander-like package (of "
                                    << data.mAiPackages.size() << ")";
        }
        return data.mCreatureStats;
    }

    MWMechanics::Movement& ESM4Npc::getMovementSettings(const MWWorld::Ptr& ptr) const
    {
        return getCustomData(ptr).mMovement;
    }

    MWWorld::ContainerStore& ESM4Npc::getContainerStore(const MWWorld::Ptr& ptr) const
    {
        return getCustomData(ptr).mInventory;
    }

    osg::Vec3f ESM4Npc::getRotationVector(const MWWorld::Ptr& ptr) const
    {
        MWMechanics::Movement& movement = getMovementSettings(ptr);
        osg::Vec3f vec(movement.mRotation[0], movement.mRotation[1], movement.mRotation[2]);
        movement.mRotation[0] = 0.0f;
        movement.mRotation[1] = 0.0f;
        movement.mRotation[2] = 0.0f;
        return vec;
    }

    void ESM4Npc::adjustPosition(const MWWorld::Ptr& ptr, bool force) const
    {
        MWBase::Environment::get().getWorld()->adjustPosition(ptr, force);
    }

    float ESM4Npc::getWalkSpeed(const MWWorld::Ptr& ptr) const
    {
        // Measured Bip01 root motion of the vanilla gait files: male/mtforward
        // advances 85.3 units/s. Using the animation velocity keeps the
        // playback rate multiplier at ~1.
        return 85.3f;
    }

    float ESM4Npc::getRunSpeed(const MWWorld::Ptr& ptr) const
    {
        // male/mtfastforward: 342.8 units/s.
        return 342.8f;
    }

    float ESM4Npc::getMaxSpeed(const MWWorld::Ptr& ptr) const
    {
        const MWMechanics::CreatureStats& stats = getCreatureStats(ptr);
        return stats.getStance(MWMechanics::CreatureStats::Stance_Run) ? getRunSpeed(ptr) : getWalkSpeed(ptr);
    }

    float ESM4Npc::getCurrentSpeed(const MWWorld::Ptr& ptr) const
    {
        const MWMechanics::Movement& movementSettings = getMovementSettings(ptr);
        float moveSpeed = getMaxSpeed(ptr) * movementSettings.mSpeedFactor;
        if (movementSettings.mIsStrafing)
            moveSpeed *= 0.75f;
        return moveSpeed;
    }
}
