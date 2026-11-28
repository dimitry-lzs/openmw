#include <components/falloutinv/equipment.hpp>
#include <components/falloutinv/inventory.hpp>
#include <components/falloutinv/levelledlist.hpp>

#include <gtest/gtest.h>

#include <map>
#include <set>

namespace FalloutInv
{
    namespace
    {
        ESM::FormId id(std::uint32_t value)
        {
            return ESM::FormId::fromUint32(value);
        }

        struct Source : LevelledSource
        {
            std::map<ESM::FormId, LevelledList> mLists;
            std::map<ESM::FormId, float> mGlobals;
            int mDifference = 0;

            const LevelledList* findList(ESM::FormId formId) const override
            {
                const auto found = mLists.find(formId);
                return found == mLists.end() ? nullptr : &found->second;
            }
            std::optional<float> getGlobal(ESM::FormId formId) const override
            {
                const auto found = mGlobals.find(formId);
                return found == mGlobals.end() ? std::nullopt : std::optional<float>(found->second);
            }
            bool isItem(ESM::FormId formId) const override { return !formId.isZeroOrUnset() && !findList(formId); }
            int getLevelDifference() const override { return mDifference; }

            LevelledList& list(std::uint32_t formId)
            {
                LevelledList& list = mLists[id(formId)];
                list.mId = id(formId);
                return list;
            }
        };

        LevelledEntry entry(int level, std::uint32_t item, int count = 1)
        {
            LevelledEntry e;
            e.mLevel = level;
            e.mItem = id(item);
            e.mCount = count;
            return e;
        }

        /// Every entry index a pick can come up with over many seeds.
        std::set<std::size_t> reachable(const Source& source, const LevelledList& list, int level)
        {
            std::set<std::size_t> seen;
            for (std::uint32_t seed = 0; seed < 400; ++seed)
            {
                Random random(seed);
                if (const auto pick = pickLevelledEntry(source, list, level, random))
                    seen.insert(*pick);
            }
            return seen;
        }

        TEST(FalloutInvRandomTest, sameSeedShouldGiveSameNumbers)
        {
            Random a(42), b(42), c(43);
            const std::uint32_t first = a.next();
            EXPECT_EQ(first, b.next());
            EXPECT_NE(first, c.next());
            EXPECT_EQ(a.below(0), 0u);
            EXPECT_NE(mixSeed(1, 0), mixSeed(2, 0));
        }

        TEST(FalloutInvLevelledTest, withoutAllBelowOnlyTheHighestLevelAtOrBelowShouldBeEligible)
        {
            Source source;
            LevelledList& list = source.list(0x10);
            list.mEntries = { entry(1, 0x100), entry(1, 0x101), entry(5, 0x102), entry(5, 0x103), entry(10, 0x104) };
            EXPECT_EQ(reachable(source, list, 7), (std::set<std::size_t>{ 2, 3 }));
            EXPECT_EQ(reachable(source, list, 5), (std::set<std::size_t>{ 2, 3 }));
            EXPECT_EQ(reachable(source, list, 1), (std::set<std::size_t>{ 0, 1 }));
            EXPECT_EQ(reachable(source, list, 30), (std::set<std::size_t>{ 4 }));
        }

        TEST(FalloutInvLevelledTest, withAllBelowEveryEntryAtOrBelowShouldBeEligible)
        {
            Source source;
            LevelledList& list = source.list(0x10);
            list.mAllBelow = true;
            list.mEntries = { entry(1, 0x100), entry(5, 0x101), entry(10, 0x102) };
            EXPECT_EQ(reachable(source, list, 7), (std::set<std::size_t>{ 0, 1 }));
            EXPECT_EQ(reachable(source, list, 10), (std::set<std::size_t>{ 0, 1, 2 }));
        }

        TEST(FalloutInvLevelledTest, levelDifferenceShouldCutOffTheLowEntries)
        {
            Source source;
            source.mDifference = 4;
            LevelledList& list = source.list(0x10);
            list.mAllBelow = true;
            list.mEntries = { entry(1, 0x100), entry(5, 0x101), entry(8, 0x102), entry(20, 0x103) };
            // at 9 the lowest is 5: the run starts at the first level at or above it
            EXPECT_EQ(reachable(source, list, 9), (std::set<std::size_t>{ 1, 2 }));
        }

        TEST(FalloutInvLevelledTest, belowTheLowestEntryNothingShouldBePicked)
        {
            Source source;
            LevelledList& list = source.list(0x10);
            list.mEntries = { entry(5, 0x100) };
            EXPECT_TRUE(reachable(source, list, 4).empty());
            LevelledList empty;
            EXPECT_TRUE(reachable(source, empty, 4).empty());
        }

        TEST(FalloutInvLevelledTest, levelZeroEntriesShouldNeverBePicked)
        {
            Source source;
            LevelledList& list = source.list(0x10);
            list.mAllBelow = true;
            list.mEntries = { entry(0, 0x100), entry(0, 0x101) };
            EXPECT_TRUE(reachable(source, list, 5).empty());
            list.mEntries.push_back(entry(1, 0x102));
            EXPECT_EQ(reachable(source, list, 5), (std::set<std::size_t>{ 2 }));
        }

        TEST(FalloutInvLevelledTest, chanceNoneShouldComeFromTheGlobalWhenItExists)
        {
            Source source;
            LevelledList& list = source.list(0x10);
            list.mEntries = { entry(1, 0x100) };
            list.mChanceNone = 0;
            list.mChanceNoneGlobal = id(0x300);
            EXPECT_EQ(getChanceNone(source, list), 0); // the global is missing: the byte
            source.mGlobals[id(0x300)] = 100.f;
            EXPECT_EQ(getChanceNone(source, list), 100);
            EXPECT_TRUE(reachable(source, list, 5).empty());
            source.mGlobals[id(0x300)] = 250.f;
            EXPECT_EQ(getChanceNone(source, list), 100);
        }

        TEST(FalloutInvLevelledTest, chanceNoneShouldEmptyAboutThatShareOfPicks)
        {
            Source source;
            LevelledList& list = source.list(0x10);
            list.mEntries = { entry(1, 0x100) };
            list.mChanceNone = 25;
            int none = 0;
            for (std::uint32_t seed = 0; seed < 4000; ++seed)
            {
                Random random(seed);
                none += !pickLevelledEntry(source, list, 1, random).has_value();
            }
            EXPECT_NEAR(none / 4000.0, 0.25, 0.03);
        }

        TEST(FalloutInvLevelledTest, countShouldMultiplyOnePick)
        {
            Source source;
            LevelledList& list = source.list(0x10);
            list.mEntries = { entry(1, 0x100, 3), entry(1, 0x101, 3) };
            Random random(7);
            std::vector<ResolvedItem> out;
            resolveLevelledList(source, list, 1, 4, random, out);
            ASSERT_EQ(out.size(), 1u);
            EXPECT_EQ(out[0].mCount, 12);
            EXPECT_EQ(out[0].mList, id(0x10));
        }

        TEST(FalloutInvLevelledTest, eachInCountShouldPickSeparately)
        {
            Source source;
            LevelledList& list = source.list(0x10);
            list.mEachInCount = true;
            list.mEntries = { entry(1, 0x100), entry(1, 0x101), entry(1, 0x102) };
            int total = 0;
            bool mixed = false;
            for (std::uint32_t seed = 0; seed < 20; ++seed)
            {
                Random random(seed);
                std::vector<ResolvedItem> out;
                resolveLevelledList(source, list, 1, 6, random, out);
                int sum = 0;
                for (const ResolvedItem& item : out)
                    sum += item.mCount;
                total += sum;
                mixed |= out.size() > 1;
                EXPECT_EQ(sum, 6);
            }
            EXPECT_TRUE(mixed);
            EXPECT_EQ(total, 120);
        }

        TEST(FalloutInvLevelledTest, useAllShouldGiveEveryEntryIncludingThoseAboveTheLevel)
        {
            Source source;
            LevelledList& list = source.list(0x10);
            list.mUseAll = true;
            list.mEntries = { entry(1, 0x100, 2), entry(50, 0x101, 1) };
            Random random(1);
            std::vector<ResolvedItem> out;
            resolveLevelledList(source, list, 1, 2, random, out);
            ASSERT_EQ(out.size(), 2u);
            EXPECT_EQ(out[0].mCount, 4);
            EXPECT_EQ(out[1].mCount, 2);
        }

        TEST(FalloutInvLevelledTest, nestedListsShouldResolveWithTheirCountAndKeepTheirData)
        {
            Source source;
            LevelledList& inner = source.list(0x20);
            LevelledEntry worn = entry(1, 0x100, 2);
            worn.mData.mCondition = 0.5f;
            inner.mEntries = { worn };
            LevelledList& outer = source.list(0x10);
            outer.mEntries = { entry(1, 0x20, 3) };
            Random random(3);
            std::vector<ResolvedItem> out;
            resolveLevelledList(source, outer, 1, 1, random, out);
            ASSERT_EQ(out.size(), 1u);
            EXPECT_EQ(out[0].mItem, id(0x100));
            EXPECT_EQ(out[0].mCount, 6);
            EXPECT_FLOAT_EQ(out[0].mData.mCondition, 0.5f);
            EXPECT_EQ(out[0].mList, id(0x20));
        }

        TEST(FalloutInvLevelledTest, aCycleShouldEndInsteadOfRecursingForever)
        {
            Source source;
            source.list(0x10).mEntries = { entry(1, 0x20) };
            source.list(0x20).mEntries = { entry(1, 0x10) };
            Random random(3);
            std::vector<ResolvedItem> out;
            resolveLevelledList(source, *source.findList(id(0x10)), 1, 1, random, out);
            EXPECT_TRUE(out.empty());
        }

        TEST(FalloutInvLevelledTest, zeroCountShouldGiveNothing)
        {
            Source source;
            source.list(0x10).mEntries = { entry(1, 0x100) };
            Random random(3);
            std::vector<ResolvedItem> out;
            resolveLevelledList(source, *source.findList(id(0x10)), 1, 0, random, out);
            EXPECT_TRUE(out.empty());
        }

        TEST(FalloutInvLevelledTest, setConditionShouldClamp)
        {
            std::vector<ResolvedItem> items{ ResolvedItem{ id(1), 1, {}, {} } };
            setCondition(items, 1.5f);
            EXPECT_FLOAT_EQ(items[0].mData.mCondition, 1.f);
            setCondition(items, -1.f);
            EXPECT_FLOAT_EQ(items[0].mData.mCondition, 0.f);
        }

        Stack stack(std::uint32_t item, int count, float condition = 1.f, Origin origin = Origin::Record)
        {
            Stack s;
            s.mItem = id(item);
            s.mCount = count;
            s.mCondition = condition;
            s.mOrigin = origin;
            return s;
        }

        TEST(FalloutInvInventoryTest, alikeStacksShouldMergeAndOthersNot)
        {
            Inventory inventory;
            inventory.add(stack(1, 2));
            inventory.add(stack(1, 3));
            inventory.add(stack(1, 1, 0.5f));
            inventory.add(stack(1, 1, 1.f, Origin::Script));
            inventory.add(stack(2, 0));
            EXPECT_EQ(inventory.getStacks().size(), 3u);
            EXPECT_EQ(inventory.count(id(1)), 7);
            EXPECT_EQ(inventory.count(id(2)), 0);
        }

        TEST(FalloutInvInventoryTest, removeShouldTakeTheEquippedOneFirstAndNoMoreThanThereIs)
        {
            Inventory inventory;
            inventory.add(stack(1, 3));
            ASSERT_NE(inventory.equip(id(1)), nullptr);
            EXPECT_TRUE(inventory.isEquipped(id(1)));
            EXPECT_EQ(inventory.remove(id(1), 1), 1);
            EXPECT_FALSE(inventory.isEquipped(id(1)));
            EXPECT_EQ(inventory.count(id(1)), 2);
            EXPECT_EQ(inventory.remove(id(1), 10), 2);
            EXPECT_TRUE(inventory.empty());
            EXPECT_EQ(inventory.remove(id(1), 1), 0);
        }

        TEST(FalloutInvInventoryTest, equipShouldSplitOneOffTheBestAndUnequipMergeItBack)
        {
            Inventory inventory;
            inventory.add(stack(1, 2, 0.4f));
            inventory.add(stack(1, 2, 0.9f));
            const Stack* equipped = inventory.equip(id(1));
            ASSERT_NE(equipped, nullptr);
            EXPECT_FLOAT_EQ(equipped->mCondition, 0.9f);
            EXPECT_EQ(equipped->mCount, 1);
            EXPECT_EQ(inventory.getStacks().size(), 3u);
            EXPECT_TRUE(inventory.unequip(id(1)));
            EXPECT_EQ(inventory.getStacks().size(), 2u);
            EXPECT_EQ(inventory.count(id(1)), 4);
            EXPECT_FALSE(inventory.unequip(id(1)));
            EXPECT_EQ(inventory.equip(id(9)), nullptr);
        }

        TEST(FalloutInvInventoryTest, takeAllShouldKeepWhatItIsTold)
        {
            Inventory inventory;
            inventory.add(stack(1, 2));
            inventory.add(stack(2, 1));
            const std::vector<Stack> taken = inventory.takeAll([](const Stack& s) { return s.mItem == id(2); });
            ASSERT_EQ(taken.size(), 1u);
            EXPECT_EQ(taken[0].mItem, id(1));
            EXPECT_EQ(inventory.count(id(2)), 1);
            EXPECT_EQ(inventory.count(id(1)), 0);
        }

        ArmorCandidate armor(std::uint32_t item, std::uint32_t slots, float threshold, float condition = 1.f)
        {
            ArmorCandidate c;
            c.mItem = id(item);
            c.mSlots = slots;
            c.mDamageThreshold = threshold;
            c.mCondition = condition;
            return c;
        }

        constexpr std::uint32_t head = 1 << 0, hair = 1 << 1, body = 1 << 2, hat = 1 << 10, eyes = 1 << 11;

        TEST(FalloutInvEquipmentTest, shouldWearTheBestPieceForEachSlot)
        {
            const std::vector<ArmorCandidate> candidates
                = { armor(1, body, 2), armor(2, body, 6), armor(3, hat | hair, 1), armor(4, eyes, 0) };
            const std::vector<ESM::FormId> worn = chooseStartingArmor(candidates);
            EXPECT_EQ(worn, (std::vector<ESM::FormId>{ id(3), id(2), id(4) }));
        }

        TEST(FalloutInvEquipmentTest, aTieShouldGoToTheFirst)
        {
            const std::vector<ArmorCandidate> candidates = { armor(1, body, 0), armor(2, body, 0) };
            EXPECT_EQ(chooseStartingArmor(candidates), (std::vector<ESM::FormId>{ id(1) }));
        }

        TEST(FalloutInvEquipmentTest, aFullBodyPieceShouldOnlyBeWornForTheUpperBody)
        {
            // a suit filling head and body: chosen for the head slot it is not worn; chosen for the
            // body it is, and the head slot is then left to it
            const std::vector<ArmorCandidate> candidates = { armor(1, head | body, 5), armor(2, head, 1) };
            EXPECT_EQ(chooseStartingArmor(candidates), (std::vector<ESM::FormId>{ id(1) }));
        }

        TEST(FalloutInvEquipmentTest, brokenOrLockedPiecesShouldNotBeWorn)
        {
            ArmorCandidate locked = armor(2, body, 9);
            locked.mNoEquip = true;
            const std::vector<ArmorCandidate> candidates = { armor(1, body, 9, 0.f), locked };
            EXPECT_TRUE(chooseStartingArmor(candidates).empty());
            EXPECT_TRUE(chooseStartingArmor({}).empty());
        }

        TEST(FalloutInvEquipmentTest, puttingOnShouldTakeOffWhatOverlaps)
        {
            // the hair slot's best is a hat that shares the hair slot with the helmet chosen first
            const std::vector<ArmorCandidate> candidates = { armor(1, head | hair, 1), armor(2, hair | hat, 3) };
            EXPECT_EQ(chooseStartingArmor(candidates), (std::vector<ESM::FormId>{ id(2) }));
        }

        TEST(FalloutInvEquipmentTest, conditionFactorsShouldFollowTheGame)
        {
            EXPECT_FLOAT_EQ(armorConditionFactor(0.8f), 1.f);
            EXPECT_FLOAT_EQ(armorConditionFactor(0.25f), 0.75f);
            EXPECT_FLOAT_EQ(weaponConditionFactor(0.9f), 1.f);
            EXPECT_NEAR(weaponConditionFactor(0.25f), 1.f - 0.5f * 0.67f, 1e-6);
        }

        TEST(FalloutInvEquipmentTest, weaponAnimationGroupsShouldFollowTheGamesTable)
        {
            EXPECT_EQ(weaponAnimationGroup(0), 1);
            EXPECT_EQ(weaponAnimationGroup(4), 4); // an energy pistol animates as a pistol
            EXPECT_EQ(weaponAnimationGroup(7), 5); // an energy rifle as a rifle
            EXPECT_EQ(weaponAnimationGroup(13), 9); // a thrown weapon as a grenade
            EXPECT_EQ(weaponAnimationGroup(14), 1);
        }

        TEST(FalloutInvEquipmentTest, weaponChoiceShouldPreferUsableThenDamage)
        {
            std::vector<WeaponCandidate> candidates(3);
            candidates[0] = { id(1), 30.f, 1.f, false, false };
            candidates[1] = { id(2), 10.f, 1.f, true, false };
            candidates[2] = { id(3), 12.f, 0.2f, true, false }; // 12 * 0.6315 < 10
            EXPECT_EQ(chooseWeapon(candidates), id(2));
            candidates[1].mCondition = 0.f;
            EXPECT_EQ(chooseWeapon(candidates), id(3));
            EXPECT_FALSE(chooseWeapon({}).has_value());
        }
    }
}
