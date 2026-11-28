#include "falloutinventory.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <sstream>
#include <unordered_map>
#include <vector>

#include <components/debug/debuglog.hpp>
#include <components/esm/refid.hpp>
#include <components/esm4/creaturetemplate.hpp>
#include <components/esm4/loadalch.hpp>
#include <components/esm4/loadammo.hpp>
#include <components/esm4/loadarmo.hpp>
#include <components/esm4/loadbook.hpp>
#include <components/esm4/loadclot.hpp>
#include <components/esm4/loadcont.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loadflst.hpp>
#include <components/esm4/loadimod.hpp>
#include <components/esm4/loadingr.hpp>
#include <components/esm4/loadkeym.hpp>
#include <components/esm4/loadligh.hpp>
#include <components/esm4/loadlvlc.hpp>
#include <components/esm4/loadlvli.hpp>
#include <components/esm4/loadmisc.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadweap.hpp>
#include <components/falloutinv/equipment.hpp>
#include <components/falloutinv/levelledlist.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwclass/esm4base.hpp"
#include "../mwclass/esm4npc.hpp"

#include "../mwscript/falloutscripts.hpp"

#include "../mwworld/cellref.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/ptr.hpp"

#include "falloutactorvalues.hpp"

namespace MWMechanics::FalloutInventory
{
    namespace
    {
        // FO3/FNV record header flag: a quest item, which the player cannot lose to a script that
        // empties their pockets.
        constexpr std::uint32_t sQuestItemFlag = 0x00000400;
        // The player is no cell reference: their inventory is kept under a key no reference has.
        constexpr std::uint32_t sPlayerKey = 0;
        // A weapon a script hands over that is not thrown or placed comes at 99.9% health
        // (Script::AddItemFunction, DAT_010231e0), so it does not stack with full-health ones.
        constexpr float sScriptWeaponCondition = 0.999f;
        constexpr std::uint32_t sFirstThrownAnimation = 10;

        struct Entry
        {
            FalloutInv::Inventory mInventory;
            /// Script calls that resolved a levelled list here: each gets its own seed.
            std::uint32_t mScriptPicks = 0;
            std::string mOwnerName;
        };

        std::unordered_map<std::uint32_t, Entry> sInventories;
        Stats sStats;

        const MWWorld::ESMStore& store()
        {
            return *MWBase::Environment::get().getESMStore();
        }

        bool isPlayer(const MWWorld::Ptr& ptr)
        {
            MWBase::World* world = MWBase::Environment::get().getWorld();
            return world != nullptr && ptr == world->getPlayerPtr();
        }

        bool isActor(const MWWorld::Ptr& ptr)
        {
            return isPlayer(ptr) || ptr.getType() == ESM4::Npc::sRecordId || ptr.getType() == ESM4::Creature::sRecordId;
        }

        std::uint32_t keyOf(const MWWorld::Ptr& ptr)
        {
            if (isPlayer(ptr))
                return sPlayerKey;
            return ptr.getCellRef().getRefNum().toUint32();
        }

        /// What the inventory needs to know about an item record.
        struct ItemInfo
        {
            ESM::RecNameInts mType = static_cast<ESM::RecNameInts>(0);
            std::string mName;
            std::uint32_t mRecordFlags = 0;
            // ARMO
            std::uint32_t mSlots = 0;
            float mDamageThreshold = 0.f;
            float mArmorRating = 0.f;
            bool mPlayable = true;
            // WEAP
            float mDamage = 0.f;
            std::uint32_t mAnimation = 0;
            ESM::FormId mAmmo;
        };

        ItemInfo lookUp(ESM::FormId id)
        {
            ItemInfo info;
            const MWWorld::ESMStore& esm = store();
            const ESM::RefId refId(id);
            info.mType = static_cast<ESM::RecNameInts>(esm.find(refId));
            const auto named = [&](const auto* record) {
                if (record == nullptr)
                    return;
                info.mName = record->mFullName.empty() ? record->mEditorId : record->mFullName;
                info.mRecordFlags = record->mFlags;
            };
            switch (info.mType)
            {
                case ESM::REC_ARMO4:
                {
                    const ESM4::Armor* armor = esm.get<ESM4::Armor>().search(refId);
                    named(armor);
                    if (armor != nullptr)
                    {
                        info.mSlots = armor->mArmorFlags & 0x000fffff;
                        info.mDamageThreshold = armor->mDamageThreshold;
                        info.mArmorRating = armor->mArmorRating;
                        info.mPlayable = (armor->mGeneralFlags & ESM4::Armor::FO3_NonPlayable) == 0;
                    }
                    break;
                }
                case ESM::REC_WEAP4:
                {
                    const ESM4::Weapon* weapon = esm.get<ESM4::Weapon>().search(refId);
                    named(weapon);
                    if (weapon != nullptr)
                    {
                        info.mDamage = weapon->mData.damage;
                        info.mAnimation = weapon->mAnimationType;
                        info.mAmmo = weapon->mAmmo;
                    }
                    break;
                }
                case ESM::REC_AMMO4:
                    named(esm.get<ESM4::Ammunition>().search(refId));
                    break;
                case ESM::REC_MISC4:
                    named(esm.get<ESM4::MiscItem>().search(refId));
                    break;
                case ESM::REC_ALCH4:
                    named(esm.get<ESM4::Potion>().search(refId));
                    break;
                case ESM::REC_BOOK4:
                    named(esm.get<ESM4::Book>().search(refId));
                    break;
                case ESM::REC_INGR4:
                    named(esm.get<ESM4::Ingredient>().search(refId));
                    break;
                case ESM::REC_IMOD4:
                    named(esm.get<ESM4::ItemMod>().search(refId));
                    break;
                case ESM::REC_LIGH4:
                    named(esm.get<ESM4::Light>().search(refId));
                    break;
                case ESM::REC_KEYM4:
                    named(esm.get<ESM4::Key>().search(refId));
                    break;
                case ESM::REC_CLOT4:
                    named(esm.get<ESM4::Clothing>().search(refId));
                    break;
                default:
                    break;
            }
            if (info.mName.empty())
                info.mName = ESM::RefId(id).toDebugString();
            return info;
        }

        class StoreSource final : public FalloutInv::LevelledSource
        {
        public:
            const FalloutInv::LevelledList* findList(ESM::FormId id) const override
            {
                if (const auto found = mLists.find(id); found != mLists.end())
                    return &found->second;
                const ESM4::LevelledItem* record = store().get<ESM4::LevelledItem>().search(ESM::RefId(id));
                if (record == nullptr)
                    return nullptr;
                return &mLists.emplace(id, FalloutInv::makeLevelledList(*record)).first->second;
            }

            std::optional<float> getGlobal(ESM::FormId id) const override
            {
                return MWBase::Environment::get().getScriptManager()->getFalloutScripts().getGlobal(ESM::RefId(id));
            }

            bool isItem(ESM::FormId id) const override
            {
                return !id.isZeroOrUnset() && findList(id) == nullptr
                    && store().get<ESM4::FormIdList>().search(ESM::RefId(id)) == nullptr;
            }

            void clear() { mLists.clear(); }

        private:
            mutable std::unordered_map<ESM::FormId, FalloutInv::LevelledList> mLists;
        };

        StoreSource sSource;

        /// The CNTO list an inventory starts from, and its COEDs.
        struct BaseList
        {
            const std::vector<ESM4::InventoryItem>* mItems = nullptr;
            const std::vector<ESM4::ItemStackData>* mData = nullptr;
        };

        template <class Record>
        BaseList listOf(const Record* record)
        {
            if (record == nullptr)
                return {};
            return { &record->mInventory, &record->mInventoryData };
        }

        BaseList baseListOf(const MWWorld::Ptr& ptr)
        {
            const MWWorld::ESMStore& esm = store();
            if (isPlayer(ptr))
            {
                // The game's player record (NPC_ "Player", 00000007 in FalloutNV.esm) lists what the
                // player starts with; its FormId here carries the file's load order slot.
                const ESM::RefId player
                    = MWBase::Environment::get().getScriptManager()->getFalloutScripts().resolveName("player");
                return listOf(esm.get<ESM4::Npc>().search(player));
            }
            if (ptr.getType() == ESM4::Npc::sRecordId)
                return listOf(MWClass::ESM4Npc::getInventoryRecord(ptr));
            if (ptr.getType() == ESM4::Container::sRecordId)
                return listOf(ptr.get<ESM4::Container>()->mBase);
            if (ptr.getType() == ESM4::Creature::sRecordId)
            {
                // The same chain the creature's class resolves, with the same seed, so the record
                // that supplies the inventory is the one that supplied the rest.
                ESM4::CreatureLookup lookup;
                lookup.mCreature = [&esm](ESM::FormId id) { return esm.get<ESM4::Creature>().search(id); };
                lookup.mList = [&esm](ESM::FormId id) { return esm.get<ESM4::LevelledCreature>().search(id); };
                const ESM::RefNum refNum = ptr.getCellRef().getRefNum();
                const std::uint32_t seed = refNum.mIndex ^ (static_cast<std::uint32_t>(refNum.mContentFile) << 24);
                const ESM4::CreatureChain chain = ESM4::resolveCreatureChain(
                    *ptr.get<ESM4::Creature>()->mBase, MWClass::ESM4Impl::sDefaultLevel, seed, lookup);
                if (chain.mEmpty)
                    return {};
                return listOf(ESM4::chooseCreatureTemplate(chain, ESM4::Npc::Template_UseInventory));
            }
            return {};
        }

        int levelOf(const MWWorld::Ptr& ptr)
        {
            // An actor resolves its own lists at its level (InventoryChanges::InitLeveledItems); a
            // container at its encounter zone's, which this engine does not have: the player's, as
            // the game uses outside a zone.
            if (isActor(ptr) && !isPlayer(ptr))
                return std::max(1, FalloutActorValues::getLevel(ptr));
            return std::max(1, FalloutActorValues::getPlayerLevel());
        }

        FalloutInv::Stack toStack(const FalloutInv::ResolvedItem& item, FalloutInv::Origin origin)
        {
            FalloutInv::Stack stack;
            stack.mItem = item.mItem;
            stack.mCount = item.mCount;
            stack.mCondition = item.mData.mCondition;
            stack.mOwner = item.mData.mOwner;
            stack.mGlobalOrRank = item.mData.mGlobalOrRank;
            stack.mOrigin = origin;
            stack.mList = item.mList;
            return stack;
        }

        bool firesWithWhatItHas(const FalloutInv::Inventory& inventory, ESM::FormId ammo)
        {
            if (ammo.isZeroOrUnset())
                return true;
            if (const ESM4::FormIdList* list = store().get<ESM4::FormIdList>().search(ESM::RefId(ammo)))
            {
                for (const ESM::FormId& entry : list->mObjects)
                    if (inventory.count(entry) > 0)
                        return true;
                return false;
            }
            return inventory.count(ammo) > 0;
        }

        /// What an actor puts on when its inventory is first set up (TESNPC::InitDefaultWorn): the
        /// best armour for each slot, then the best weapon.
        void putOnOutfit(FalloutInv::Inventory& inventory)
        {
            std::vector<FalloutInv::ArmorCandidate> armor;
            std::vector<FalloutInv::WeaponCandidate> weapons;
            for (const FalloutInv::Stack& stack : inventory.getStacks())
            {
                if (stack.mCount <= 0)
                    continue;
                const ItemInfo info = lookUp(stack.mItem);
                if (info.mType == ESM::REC_ARMO4)
                    armor.push_back({ stack.mItem, info.mSlots, info.mDamageThreshold, info.mArmorRating,
                        stack.mCondition, stack.mNoEquip });
                else if (info.mType == ESM::REC_WEAP4)
                    weapons.push_back({ stack.mItem, info.mDamage, stack.mCondition,
                        firesWithWhatItHas(inventory, info.mAmmo), stack.mNoEquip });
            }
            for (const ESM::FormId& item : FalloutInv::chooseStartingArmor(armor))
                inventory.equip(item);
            if (const std::optional<ESM::FormId> weapon = FalloutInv::chooseWeapon(weapons))
                inventory.equip(*weapon);
        }

        /// The renderer still draws every armour piece the record's list resolves to (its own
        /// levelled rule, esm4npc.cpp); say where that differs from what the model has the NPC wear.
        void compareWithRendering(const MWWorld::Ptr& ptr, const Entry& entry)
        {
            std::vector<ESM::FormId> drawn;
            for (const ESM4::Armor* armor : MWClass::ESM4Npc::getEquippedArmor(ptr))
                drawn.push_back(armor->mId);
            std::vector<ESM::FormId> worn;
            for (const FalloutInv::Stack& stack : entry.mInventory.getStacks())
                if (stack.mEquipped && lookUp(stack.mItem).mType == ESM::REC_ARMO4)
                    worn.push_back(stack.mItem);
            std::sort(drawn.begin(), drawn.end());
            std::sort(worn.begin(), worn.end());
            if (drawn == worn)
                return;
            ++sStats.mRenderingDiffers;
            std::ostringstream text;
            text << "Fallout inventory: " << entry.mOwnerName << " is drawn in";
            for (const ESM::FormId& id : drawn)
                text << " " << lookUp(id).mName;
            text << " but wears";
            for (const ESM::FormId& id : worn)
                text << " " << lookUp(id).mName;
            Log(Debug::Info) << text.str();
        }

        Entry* entryOf(const MWWorld::Ptr& ptr)
        {
            if (!hasInventory(ptr))
                return nullptr;
            const std::uint32_t key = keyOf(ptr);
            if (const auto found = sInventories.find(key); found != sInventories.end())
                return &found->second;

            const auto start = std::chrono::steady_clock::now();
            Entry& entry = sInventories[key];
            entry.mOwnerName = isPlayer(ptr) ? std::string("player") : ptr.getCellRef().getRefId().toDebugString();
            const BaseList base = baseListOf(ptr);
            const int level = levelOf(ptr);
            if (base.mItems != nullptr)
            {
                for (std::size_t i = 0; i < base.mItems->size(); ++i)
                {
                    const ESM4::InventoryItem& item = (*base.mItems)[i];
                    const ESM4::ItemStackData data = i < base.mData->size() ? (*base.mData)[i] : ESM4::ItemStackData();
                    const ESM::FormId itemId = ESM::FormId::fromUint32(item.item);
                    const int count = static_cast<int>(item.count);
                    if (const FalloutInv::LevelledList* list = sSource.findList(itemId))
                    {
                        FalloutInv::Random random(FalloutInv::mixSeed(key, static_cast<std::uint32_t>(i) + 1));
                        std::vector<FalloutInv::ResolvedItem> picked;
                        FalloutInv::resolveLevelledList(sSource, *list, level, count, random, picked);
                        // The entry's own condition overrides what the list gave
                        // (InventoryChanges::InitLeveledItems).
                        if (data.mCondition != 1.f)
                            FalloutInv::setCondition(picked, data.mCondition);
                        for (const FalloutInv::ResolvedItem& resolved : picked)
                            entry.mInventory.add(toStack(resolved, FalloutInv::Origin::Levelled));
                        ++sStats.mLevelledResolved;
                    }
                    else if (sSource.isItem(itemId))
                        entry.mInventory.add(toStack({ itemId, count, data, {} }, FalloutInv::Origin::Record));
                }
            }
            // The player is an NPC_ to the game as well, and puts on what its record lists.
            if (isActor(ptr))
                putOnOutfit(entry.mInventory);
            if (ptr.getType() == ESM4::Npc::sRecordId)
                compareWithRendering(ptr, entry);
            ++sStats.mBuilt;
            sStats.mMicroseconds
                += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
            Log(Debug::Verbose) << "Fallout inventory: built " << entry.mOwnerName << " at level " << level << ", "
                                << entry.mInventory.getStacks().size() << " stacks";
            return &entry;
        }

        /// The items a form stands for: itself, or each item of a form list.
        std::vector<ESM::FormId> itemsOf(ESM::FormId form)
        {
            if (const ESM4::FormIdList* list = store().get<ESM4::FormIdList>().search(ESM::RefId(form)))
            {
                std::vector<ESM::FormId> items;
                for (const ESM::FormId& entry : list->mObjects)
                    if (!entry.isZeroOrUnset())
                        items.push_back(entry);
                return items;
            }
            return { form };
        }

        /// The kinds of item the game announces when one reaches or leaves the player: everything
        /// carried but notes, which the Pip-Boy announces itself.
        bool isAnnounced(const ItemInfo& info)
        {
            switch (info.mType)
            {
                case ESM::REC_ARMO4:
                case ESM::REC_BOOK4:
                case ESM::REC_LIGH4:
                case ESM::REC_MISC4:
                case ESM::REC_WEAP4:
                case ESM::REC_AMMO4:
                case ESM::REC_KEYM4:
                case ESM::REC_ALCH4:
                case ESM::REC_IMOD4:
                case ESM::REC_CCRD4:
                case ESM::REC_CMNY4:
                    return true;
                default:
                    return false;
            }
        }

        void announce(const std::string& line)
        {
            Log(Debug::Info) << "Fallout inventory: \"" << line << "\"";
            if (MWBase::WindowManager* windows = MWBase::Environment::get().getWindowManager())
                windows->messageBox(line);
        }

        /// "Stimpak added", "2 Stimpak(s) added": sAddItemtoInventory and sPlural, whose values
        /// FalloutNV.esm leaves at the executable's defaults.
        void announceCount(ESM::FormId item, int count, std::string_view verb)
        {
            const ItemInfo info = lookUp(item);
            if (!isAnnounced(info))
                return;
            if (count > 1)
                announce(std::to_string(count) + " " + info.mName + "(s) " + std::string(verb));
            else
                announce(info.mName + " " + std::string(verb));
        }

        void takeOffOverlapping(FalloutInv::Inventory& inventory, const ItemInfo& wanted)
        {
            std::vector<ESM::FormId> off;
            for (const FalloutInv::Stack& stack : inventory.getStacks())
            {
                if (!stack.mEquipped)
                    continue;
                const ItemInfo worn = lookUp(stack.mItem);
                if (wanted.mType == ESM::REC_ARMO4 && worn.mType == ESM::REC_ARMO4
                    && FalloutInv::overlaps(worn.mSlots, wanted.mSlots))
                    off.push_back(stack.mItem);
                else if (wanted.mType != ESM::REC_ARMO4 && worn.mType == wanted.mType)
                    off.push_back(stack.mItem);
            }
            for (const ESM::FormId& item : off)
                inventory.unequip(item);
        }
    }

    bool hasInventory(const MWWorld::Ptr& ptr)
    {
        if (ptr.isEmpty())
            return false;
        return isPlayer(ptr) || ptr.getType() == ESM4::Npc::sRecordId || ptr.getType() == ESM4::Creature::sRecordId
            || ptr.getType() == ESM4::Container::sRecordId;
    }

    FalloutInv::Inventory* get(const MWWorld::Ptr& ptr)
    {
        Entry* entry = entryOf(ptr);
        return entry == nullptr ? nullptr : &entry->mInventory;
    }

    int getItemCount(const MWWorld::Ptr& ptr, ESM::FormId item)
    {
        const FalloutInv::Inventory* inventory = get(ptr);
        if (inventory == nullptr)
            return 0;
        int count = 0;
        for (const ESM::FormId& each : itemsOf(item))
            count += inventory->count(each);
        return count;
    }

    bool isEquipped(const MWWorld::Ptr& ptr, ESM::FormId item)
    {
        if (!isActor(ptr))
            return false;
        const FalloutInv::Inventory* inventory = get(ptr);
        if (inventory == nullptr)
            return false;
        for (const ESM::FormId& each : itemsOf(item))
            if (inventory->isEquipped(each))
                return true;
        return false;
    }

    std::optional<ESM::FormId> getEquippedWeapon(const MWWorld::Ptr& ptr)
    {
        const FalloutInv::Inventory* inventory = isActor(ptr) ? get(ptr) : nullptr;
        if (inventory == nullptr)
            return std::nullopt;
        for (const FalloutInv::Stack& stack : inventory->getStacks())
            if (stack.mEquipped && lookUp(stack.mItem).mType == ESM::REC_WEAP4)
                return stack.mItem;
        return std::nullopt;
    }

    std::optional<float> getEquippedWeaponHealth(const MWWorld::Ptr& ptr)
    {
        const std::optional<ESM::FormId> weapon = getEquippedWeapon(ptr);
        if (!weapon)
            return std::nullopt;
        return get(ptr)->findEquipped(*weapon)->mCondition;
    }

    int getWeaponAnimationGroup(const MWWorld::Ptr& ptr)
    {
        if (!isActor(ptr))
            return 0;
        const std::optional<ESM::FormId> weapon = getEquippedWeapon(ptr);
        if (!weapon)
            return 1;
        return FalloutInv::weaponAnimationGroup(lookUp(*weapon).mAnimation);
    }

    int addItem(const MWWorld::Ptr& ptr, ESM::FormId form, int count, bool silent, std::optional<float> condition)
    {
        Entry* entry = entryOf(ptr);
        if (entry == nullptr || form.isZeroOrUnset())
            return 0;

        std::vector<FalloutInv::ResolvedItem> items;
        if (const FalloutInv::LevelledList* list = sSource.findList(form))
        {
            // A script's levelled list is resolved for the reference's calculated level
            // (TESObjectREFR::GetCalcLevel): the player's, with no encounter zones.
            FalloutInv::Random random(FalloutInv::mixSeed(keyOf(ptr), 0x10000u + ++entry->mScriptPicks));
            FalloutInv::resolveLevelledList(
                sSource, *list, std::max(1, FalloutActorValues::getPlayerLevel()), count, random, items);
        }
        else if (count > 0)
        {
            for (const ESM::FormId& item : itemsOf(form))
                if (sSource.isItem(item))
                    FalloutInv::addResolved(items, { item, count, {}, {} });
            const ItemInfo info = lookUp(form);
            if (info.mType == ESM::REC_WEAP4 && info.mAnimation < sFirstThrownAnimation)
                FalloutInv::setCondition(items, sScriptWeaponCondition);
        }
        if (condition)
            FalloutInv::setCondition(items, *condition);

        int added = 0;
        for (const FalloutInv::ResolvedItem& item : items)
        {
            entry->mInventory.add(toStack(item, FalloutInv::Origin::Script));
            added += item.mCount;
        }
        Log(Debug::Info) << "Fallout inventory: AddItem " << count << " x " << ESM::RefId(form) << " to "
                         << entry->mOwnerName << ": " << added << " added in " << items.size() << " stacks";
        if (items.empty())
            Log(Debug::Warning) << "Fallout inventory: AddItem of " << ESM::RefId(form) << " generated no item";
        // The game announces one line, for the first stack (TESContainer::AddContainerToReference).
        if (isPlayer(ptr) && !silent && !items.empty())
            announceCount(items.front().mItem, items.front().mCount, "added");
        return added;
    }

    int removeItem(const MWWorld::Ptr& ptr, ESM::FormId form, int count, bool silent)
    {
        Entry* entry = entryOf(ptr);
        if (entry == nullptr || form.isZeroOrUnset() || count <= 0)
            return 0;
        std::vector<ESM::FormId> items;
        if (sSource.findList(form) != nullptr)
        {
            // a levelled list stands for what it gave this inventory
            for (const FalloutInv::Stack& stack : entry->mInventory.getStacks())
                if (stack.mList == form)
                {
                    items.push_back(stack.mItem);
                    break;
                }
        }
        else
            items = itemsOf(form);

        int total = 0;
        for (const ESM::FormId& item : items)
        {
            const int removed = entry->mInventory.remove(item, count);
            total += removed;
            if (removed > 0 && isPlayer(ptr) && !silent)
                announceCount(item, removed, "removed");
        }
        Log(Debug::Info) << "Fallout inventory: RemoveItem " << count << " x " << ESM::RefId(form) << " from "
                         << entry->mOwnerName << ": " << total << " removed";
        return total;
    }

    void removeAllItems(const MWWorld::Ptr& ptr, const MWWorld::Ptr& target, bool retainOwnership, bool silent)
    {
        Entry* entry = entryOf(ptr);
        if (entry == nullptr)
            return;
        const bool fromPlayer = isPlayer(ptr);
        for (FalloutInv::Stack& stack : entry->mInventory.getStacks())
            if (fromPlayer && (lookUp(stack.mItem).mRecordFlags & sQuestItemFlag))
                stack.mEquipped = false; // a quest item stays, taken off
        std::vector<FalloutInv::Stack> taken = entry->mInventory.takeAll([&](const FalloutInv::Stack& stack) {
            const ItemInfo info = lookUp(stack.mItem);
            if (fromPlayer && (info.mRecordFlags & sQuestItemFlag))
                return true;
            return !info.mPlayable;
        });
        const ESM::FormId owner = fromPlayer || !ptr.getCellRef().getRefId().is<ESM::FormId>()
            ? ESM::FormId()
            : *ptr.getCellRef().getRefId().getIf<ESM::FormId>();

        Entry* destination = target.isEmpty() || target == ptr ? nullptr : entryOf(target);
        int moved = 0;
        for (FalloutInv::Stack& stack : taken)
        {
            moved += stack.mCount;
            if (destination == nullptr)
                continue;
            stack.mEquipped = false;
            stack.mOrigin = FalloutInv::Origin::Moved;
            if (retainOwnership && stack.mOwner.isZeroOrUnset())
                stack.mOwner = owner;
            destination->mInventory.add(stack);
            if (isPlayer(target) && !silent)
                announceCount(stack.mItem, stack.mCount, "added");
        }
        Log(Debug::Info) << "Fallout inventory: RemoveAllItems from " << entry->mOwnerName << ": " << moved
                         << " items in " << taken.size() << " stacks"
                         << (destination == nullptr ? std::string(" removed") : " moved to " + destination->mOwnerName);
    }

    bool equipItem(const MWWorld::Ptr& ptr, ESM::FormId item, bool noUnequip, bool silent)
    {
        if (!isActor(ptr))
            return false;
        Entry* entry = entryOf(ptr);
        if (entry == nullptr || item.isZeroOrUnset())
            return false;
        FalloutInv::Inventory& inventory = entry->mInventory;
        if (FalloutInv::Stack* worn = inventory.findEquipped(item))
        {
            worn->mNoUnequip = noUnequip;
            return true;
        }
        if (inventory.count(item) <= 0)
        {
            Log(Debug::Info) << "Fallout inventory: EquipItem " << ESM::RefId(item) << " on " << entry->mOwnerName
                             << ": not carried";
            return false;
        }
        const ItemInfo info = lookUp(item);
        if (info.mType != ESM::REC_ARMO4 && info.mType != ESM::REC_WEAP4 && info.mType != ESM::REC_AMMO4)
        {
            // Equipping food, chems and books uses them: item use is a later target.
            Log(Debug::Info) << "Fallout inventory: EquipItem " << ESM::RefId(item) << " on " << entry->mOwnerName
                             << ": using an item is not implemented";
            return false;
        }
        takeOffOverlapping(inventory, info);
        FalloutInv::Stack* worn = inventory.equip(item);
        if (worn == nullptr)
            return false;
        worn->mNoUnequip = noUnequip;
        Log(Debug::Info) << "Fallout inventory: " << entry->mOwnerName << " equips " << info.mName;
        if (isPlayer(ptr) && !silent)
            announce(info.mName + " was equipped.");
        return true;
    }

    bool unequipItem(const MWWorld::Ptr& ptr, ESM::FormId item, bool noEquip, bool silent)
    {
        if (!isActor(ptr))
            return false;
        Entry* entry = entryOf(ptr);
        if (entry == nullptr || !entry->mInventory.unequip(item))
            return false;
        for (FalloutInv::Stack& stack : entry->mInventory.getStacks())
            if (stack.mItem == item)
                stack.mNoEquip = noEquip;
        const ItemInfo info = lookUp(item);
        Log(Debug::Info) << "Fallout inventory: " << entry->mOwnerName << " unequips " << info.mName;
        if (isPlayer(ptr) && !silent)
            announce(info.mName + " was unequipped.");
        return true;
    }

    std::string getItemName(ESM::FormId item)
    {
        return lookUp(item).mName;
    }

    std::string describe(const MWWorld::Ptr& ptr)
    {
        const Entry* entry = entryOf(ptr);
        if (entry == nullptr)
            return "no FNV inventory";
        std::ostringstream out;
        out << entry->mOwnerName << ": " << entry->mInventory.getStacks().size() << " stacks";
        for (const FalloutInv::Stack& stack : entry->mInventory.getStacks())
        {
            char condition[16];
            std::snprintf(condition, sizeof(condition), "%.3f", stack.mCondition);
            out << "\n  " << stack.mCount << " x " << lookUp(stack.mItem).mName << " " << ESM::RefId(stack.mItem)
                << " condition " << condition << (stack.mEquipped ? " EQUIPPED" : "")
                << (stack.mNoUnequip ? " no-unequip" : "") << (stack.mNoEquip ? " no-equip" : "") << " ("
                << FalloutInv::toString(stack.mOrigin);
            if (!stack.mList.isZeroOrUnset())
                out << " from " << ESM::RefId(stack.mList);
            if (!stack.mOwner.isZeroOrUnset())
                out << ", owner " << ESM::RefId(stack.mOwner);
            out << ")";
        }
        return out.str();
    }

    void reset()
    {
        sInventories.clear();
        sSource.clear();
        sStats = {};
    }

    const Stats& getStats()
    {
        return sStats;
    }
}
