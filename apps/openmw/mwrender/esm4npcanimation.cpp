#include "esm4npcanimation.hpp"

#include <algorithm>

#include <osg/Material>

#include <components/esm4/loadarma.hpp>
#include <components/esm4/loadarmo.hpp>
#include <components/esm4/loadclot.hpp>
#include <components/esm4/loadhair.hpp>
#include <components/esm4/loadhdpt.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadrace.hpp>

#include <components/misc/resourcehelpers.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/resource/scenemanager.hpp>
#include <components/sceneutil/attach.hpp>
#include <components/sceneutil/visitor.hpp>

#include "../mwbase/environment.hpp"
#include "../mwclass/esm4npc.hpp"
#include "../mwworld/esmstore.hpp"

namespace MWRender
{
    ESM4NpcAnimation::ESM4NpcAnimation(
        const MWWorld::Ptr& ptr, osg::ref_ptr<osg::Group> parentNode, Resource::ResourceSystem* resourceSystem)
        : Animation(ptr, std::move(parentNode), resourceSystem)
    {
        setObjectRoot(mPtr.getClass().getCorrectedModel(mPtr), true, true, false);
        updateParts();
    }

    void ESM4NpcAnimation::updateParts()
    {
        if (mObjectRoot == nullptr)
            return;
        const ESM4::Npc* traits = MWClass::ESM4Npc::getTraitsRecord(mPtr);
        if (traits == nullptr)
            return;
        if (traits->mIsTES4)
            updatePartsTES4(*traits);
        else if (traits->mIsFONV)
            updatePartsFONV(*traits);
        else
        {
            // There is no easy way to distinguish TES5 and FO3.
            // In case of FO3 the function shouldn't crash the game and will
            // only lead to the NPC not being rendered.
            updatePartsTES5(*traits);
        }
    }

    osg::ref_ptr<osg::Node> ESM4NpcAnimation::insertPart(std::string_view model, osg::Group* rigidParent)
    {
        if (model.empty())
            return nullptr;
        const VFS::Path::Normalized path = Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(model));
        Resource::SceneManager* sceneManager = mResourceSystem->getSceneManager();
        if (rigidParent == nullptr)
            return sceneManager->getInstance(path, mObjectRoot->asGroup());
        // Skinned meshes bind to the skeleton like body parts do, while rigid meshes
        // (FO3/FNV mouths, teeth, eyes, hair) hang off the given bone.
        return SceneUtil::attach(sceneManager->getTemplate(path), mObjectRoot.get(), {}, rigidParent, sceneManager);
    }

    template <class Record>
    static std::string_view chooseTes4EquipmentModel(const Record* rec, bool isFemale)
    {
        if (isFemale && !rec->mModelFemale.empty())
            return rec->mModelFemale.getOriginal();
        else if (!isFemale && !rec->mModelMale.empty())
            return rec->mModelMale.getOriginal();
        else
            return rec->mModel.getOriginal();
    }

    void ESM4NpcAnimation::updatePartsTES4(const ESM4::Npc& traits)
    {
        const ESM4::Race* race = MWClass::ESM4Npc::getRace(mPtr);
        bool isFemale = MWClass::ESM4Npc::isFemale(mPtr);

        // TODO: Body and head parts are placed incorrectly, need to attach to bones

        for (const ESM4::Race::BodyPart& bodyPart : (isFemale ? race->mBodyPartsFemale : race->mBodyPartsMale))
            insertPart(bodyPart.mesh);
        for (const ESM4::Race::BodyPart& bodyPart : race->mHeadParts)
            insertPart(bodyPart.mesh);
        if (!traits.mHair.isZeroOrUnset())
        {
            const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();
            if (const ESM4::Hair* hair = store->get<ESM4::Hair>().search(traits.mHair))
                insertPart(hair->mModel.getOriginal());
            else
                Log(Debug::Error) << "Hair not found: " << ESM::RefId(traits.mHair);
        }

        for (const ESM4::Armor* armor : MWClass::ESM4Npc::getEquippedArmor(mPtr))
            insertPart(chooseTes4EquipmentModel(armor, isFemale));
        for (const ESM4::Clothing* clothing : MWClass::ESM4Npc::getEquippedClothing(mPtr))
            insertPart(chooseTes4EquipmentModel(clothing, isFemale));
    }

    void ESM4NpcAnimation::updatePartsFONV(const ESM4::Npc& traits)
    {
        const ESM4::Race* race = MWClass::ESM4Npc::getRace(mPtr);
        bool isFemale = MWClass::ESM4Npc::isFemale(mPtr);

        // TODO: Body and head parts are placed incorrectly, need to attach to bones

        std::uint32_t coveredFlags = 0;
        for (const ESM4::Armor* armor : MWClass::ESM4Npc::getEquippedArmor(mPtr))
        {
            coveredFlags |= armor->mArmorFlags;
            insertPart(chooseTes4EquipmentModel(armor, isFemale));
        }

        // FO3/FNV body part slots: 0 = upper body, 1 = left hand, 2 = right hand,
        // 3 = upper body texture (a FaceGen .egt file in the model field, not a mesh)
        const std::vector<ESM4::Race::BodyPart>& bodyParts = isFemale ? race->mBodyPartsFemale : race->mBodyPartsMale;
        for (std::size_t i = 0; i < bodyParts.size() && i < 3; ++i)
        {
            if (i == 0 && (coveredFlags & ESM4::Armor::FO3_UpperBody) != 0)
                continue;
            if (i == 1 && (coveredFlags & ESM4::Armor::FO3_LeftHand) != 0)
                continue;
            if (i == 2 && (coveredFlags & ESM4::Armor::FO3_RightHand) != 0)
                continue;
            insertPart(bodyParts[i].mesh);
        }

        // Rigid head part and hair meshes are modeled in head-local space and expect to
        // be attached to the head bone; skinned ones bind to the skeleton via insertPart.
        // The meshes are authored with world-aligned axes, so cancel out the bind
        // rotation of the bone (Bip01 bones point their X axis along the bone).
        osg::Group* headNode = mObjectRoot->asGroup();
        auto found = getNodeMap().find("Bip01 Head");
        if (found != getNodeMap().end())
        {
            osg::Matrix boneToRoot = osg::Matrix::identity();
            for (osg::Node* node = found->second.get(); node != nullptr && node != mObjectRoot.get();
                node = node->getNumParents() > 0 ? node->getParent(0) : nullptr)
                if (osg::Transform* transform = node->asTransform())
                    if (osg::MatrixTransform* matrixTransform = transform->asMatrixTransform())
                        boneToRoot = boneToRoot * matrixTransform->getMatrix();
            osg::ref_ptr<osg::MatrixTransform> rigidAttach
                = new osg::MatrixTransform(osg::Matrix::rotate(boneToRoot.getRotate().inverse()));
            found->second->addChild(rigidAttach);
            headNode = rigidAttach;
        }
        else
            Log(Debug::Warning) << "Bip01 Head not found in skeleton of " << mPtr.getCellRef().getRefId();

        // FO3/FNV head part slots: 0 = head, then ears/mouth/teeth/tongue/eyes.
        // Some races author meshes only for one sex; fall back to the male list.
        const std::vector<ESM4::Race::BodyPart>* headParts = isFemale ? &race->mHeadPartsFemale : &race->mHeadParts;
        if (std::none_of(headParts->begin(), headParts->end(),
                [](const ESM4::Race::BodyPart& part) { return !part.mesh.empty(); }))
            headParts = &race->mHeadParts;
        for (std::size_t i = 0; i < headParts->size(); ++i)
        {
            if (i == 0 && (coveredFlags & ESM4::Armor::FO3_Head) != 0)
                continue;
            insertPart((*headParts)[i].mesh, headNode);
        }

        // Hats occupy the hair slot in FO3/FNV, which is why equipping one removes hair.
        if (!traits.mHair.isZeroOrUnset()
            && (coveredFlags & (ESM4::Armor::FO3_Hair | ESM4::Armor::FO3_Hat)) == 0)
        {
            const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();
            if (const ESM4::Hair* hair = store->get<ESM4::Hair>().search(traits.mHair))
            {
                // Hair meshes carry both a "NoHat" and a "Hat" variant; without headgear
                // only the former should be visible.
                if (osg::ref_ptr<osg::Node> hairNode = insertPart(hair->mModel.getOriginal(), headNode))
                {
                    SceneUtil::FindByNameVisitor findHat("Hat");
                    hairNode->accept(findHat);
                    if (findHat.mFoundNode != nullptr)
                        findHat.mFoundNode->setNodeMask(0);

                    // Hair meshes are grayscale and meant to be tinted with the NPC's hair colour.
                    const osg::Vec4f colour(traits.mHairColour.red / 255.f, traits.mHairColour.green / 255.f,
                        traits.mHairColour.blue / 255.f, 1.f);
                    osg::ref_ptr<osg::Material> material = new osg::Material;
                    material->setDiffuse(osg::Material::FRONT_AND_BACK, colour);
                    material->setAmbient(osg::Material::FRONT_AND_BACK, colour);
                    hairNode->getOrCreateStateSet()->setAttributeAndModes(
                        material, osg::StateAttribute::ON | osg::StateAttribute::OVERRIDE);
                }
            }
            else
                Log(Debug::Error) << "Hair not found: " << ESM::RefId(traits.mHair);
        }
    }

    void ESM4NpcAnimation::insertHeadParts(
        const std::vector<ESM::FormId>& partIds, std::set<uint32_t>& usedHeadPartTypes)
    {
        const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();
        for (ESM::FormId partId : partIds)
        {
            if (partId.isZeroOrUnset())
                continue;
            const ESM4::HeadPart* part = store->get<ESM4::HeadPart>().search(partId);
            if (!part)
            {
                Log(Debug::Error) << "Head part not found: " << ESM::RefId(partId);
                continue;
            }
            if (usedHeadPartTypes.emplace(part->mType).second)
                insertPart(part->mModel.getOriginal());
        }
    }

    void ESM4NpcAnimation::updatePartsTES5(const ESM4::Npc& traits)
    {
        const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();

        const ESM4::Race* race = MWClass::ESM4Npc::getRace(mPtr);
        bool isFemale = MWClass::ESM4Npc::isFemale(mPtr);

        std::vector<const ESM4::ArmorAddon*> armorAddons;

        auto findArmorAddons = [&](const ESM4::Armor* armor) {
            for (ESM::FormId armaId : armor->mAddOns)
            {
                if (armaId.isZeroOrUnset())
                    continue;
                const ESM4::ArmorAddon* arma = store->get<ESM4::ArmorAddon>().search(armaId);
                if (!arma)
                {
                    Log(Debug::Error) << "ArmorAddon not found: " << ESM::RefId(armaId);
                    continue;
                }
                bool compatibleRace = arma->mRacePrimary == traits.mRace;
                for (auto r : arma->mRaces)
                    if (r == traits.mRace)
                        compatibleRace = true;
                if (compatibleRace)
                    armorAddons.push_back(arma);
            }
        };

        for (const ESM4::Armor* armor : MWClass::ESM4Npc::getEquippedArmor(mPtr))
            findArmorAddons(armor);
        if (!traits.mWornArmor.isZeroOrUnset())
        {
            if (const ESM4::Armor* armor = store->get<ESM4::Armor>().search(traits.mWornArmor))
                findArmorAddons(armor);
            else
                Log(Debug::Error) << "Worn armor not found: " << ESM::RefId(traits.mWornArmor);
        }
        if (!race->mSkin.isZeroOrUnset())
        {
            if (const ESM4::Armor* armor = store->get<ESM4::Armor>().search(race->mSkin))
                findArmorAddons(armor);
            else
                Log(Debug::Error) << "Skin not found: " << ESM::RefId(race->mSkin);
        }

        if (isFemale)
            std::sort(armorAddons.begin(), armorAddons.end(),
                [](auto x, auto y) { return x->mFemalePriority > y->mFemalePriority; });
        else
            std::sort(armorAddons.begin(), armorAddons.end(),
                [](auto x, auto y) { return x->mMalePriority > y->mMalePriority; });

        uint32_t usedParts = 0;
        for (const ESM4::ArmorAddon* arma : armorAddons)
        {
            const uint32_t covers = arma->mBodyTemplate.bodyPart;
            // if body is already covered, skip to avoid clipping
            if (covers & usedParts & ESM4::Armor::TES5_Body)
                continue;
            // if covers at least something that wasn't covered before - add model
            if (covers & ~usedParts)
            {
                usedParts |= covers;
                insertPart(isFemale ? arma->mModelFemale.getOriginal() : arma->mModelMale.getOriginal());
            }
        }

        std::set<uint32_t> usedHeadPartTypes;
        if (usedParts & ESM4::Armor::TES5_Hair)
            usedHeadPartTypes.insert(ESM4::HeadPart::Type_Hair);
        insertHeadParts(traits.mHeadParts, usedHeadPartTypes);
        insertHeadParts(isFemale ? race->mHeadPartIdsFemale : race->mHeadPartIdsMale, usedHeadPartTypes);
    }
}
