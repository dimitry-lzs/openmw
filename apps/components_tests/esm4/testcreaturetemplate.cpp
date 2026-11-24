#include <components/esm4/creaturetemplate.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loadlvlc.hpp>
#include <components/esm4/loadnpc.hpp>

#include <gtest/gtest.h>

#include <map>
#include <set>

namespace ESM4
{
    namespace
    {
        constexpr int sLevel = 5;

        // A small world of records, addressed by number.
        struct Records
        {
            std::map<std::uint32_t, Creature> mCreatures;
            std::map<std::uint32_t, LevelledCreature> mLists;

            Creature& creature(std::uint32_t id, std::uint32_t templateId = 0, std::uint16_t templateFlags = 0)
            {
                Creature& result = mCreatures[id];
                result = Creature{};
                result.mId = ESM::FormId::fromUint32(id);
                if (templateId != 0)
                    result.mBaseTemplate = ESM::FormId::fromUint32(templateId);
                result.mBaseConfig.fo3.templateFlags = templateFlags;
                return result;
            }

            LevelledCreature& list(std::uint32_t id, std::initializer_list<std::uint32_t> items, int chanceNone = 0)
            {
                LevelledCreature& result = mLists[id];
                result = LevelledCreature{};
                result.mId = ESM::FormId::fromUint32(id);
                result.mHasLvlCreaFlags = true;
                result.mLvlCreaFlags = 0x01;
                result.mChanceNone = static_cast<std::int8_t>(chanceNone);
                for (std::uint32_t item : items)
                {
                    LVLO entry{};
                    entry.level = 1;
                    entry.item = item;
                    entry.count = 1;
                    result.mLvlObject.push_back(entry);
                }
                return result;
            }

            CreatureLookup lookup() const
            {
                CreatureLookup result;
                result.mCreature = [this](ESM::FormId id) -> const Creature* {
                    const auto found = mCreatures.find(id.toUint32());
                    return found == mCreatures.end() ? nullptr : &found->second;
                };
                result.mList = [this](ESM::FormId id) -> const LevelledCreature* {
                    const auto found = mLists.find(id.toUint32());
                    return found == mLists.end() ? nullptr : &found->second;
                };
                return result;
            }
        };

        TEST(Esm4CreatureTemplateTest, aCreatureWithoutATemplateIsItsOwnChain)
        {
            Records records;
            const Creature& dog = records.creature(1);

            const CreatureChain chain = resolveCreatureChain(dog, sLevel, 7, records.lookup());

            EXPECT_EQ(chain.mRecords, (std::vector<const Creature*>{ &dog }));
            EXPECT_FALSE(chain.mEmpty);
        }

        TEST(Esm4CreatureTemplateTest, theChainFollowsTemplates)
        {
            Records records;
            const Creature& model = records.creature(3);
            const Creature& stats = records.creature(2, 3, Npc::Template_UseModel);
            const Creature& placed = records.creature(1, 2, Npc::Template_UseModel | Npc::Template_UseStats);

            const CreatureChain chain = resolveCreatureChain(placed, sLevel, 7, records.lookup());

            EXPECT_EQ(chain.mRecords, (std::vector<const Creature*>{ &placed, &stats, &model }));
            EXPECT_FALSE(chain.mEmpty);
        }

        TEST(Esm4CreatureTemplateTest, aTemplateLoopEnds)
        {
            Records records;
            const Creature& second = records.creature(2, 1, Npc::Template_UseModel);
            const Creature& first = records.creature(1, 2, Npc::Template_UseModel);

            const CreatureChain chain = resolveCreatureChain(first, sLevel, 7, records.lookup());

            EXPECT_EQ(chain.mRecords, (std::vector<const Creature*>{ &first, &second }));
        }

        TEST(Esm4CreatureTemplateTest, aCreatureThatIsItsOwnTemplateEnds)
        {
            Records records;
            const Creature& self = records.creature(1, 1, Npc::Template_UseModel);

            const CreatureChain chain = resolveCreatureChain(self, sLevel, 7, records.lookup());

            EXPECT_EQ(chain.mRecords, (std::vector<const Creature*>{ &self }));
            EXPECT_FALSE(chain.mEmpty);
        }

        TEST(Esm4CreatureTemplateTest, aMissingTemplateEndsTheChainWithoutEmptyingIt)
        {
            Records records;
            const Creature& placed = records.creature(1, 99, Npc::Template_UseModel);

            const CreatureChain chain = resolveCreatureChain(placed, sLevel, 7, records.lookup());

            EXPECT_EQ(chain.mRecords, (std::vector<const Creature*>{ &placed }));
            EXPECT_FALSE(chain.mEmpty);
        }

        TEST(Esm4CreatureTemplateTest, aLevelledTemplatePicksAmongItsEntriesBySeed)
        {
            Records records;
            const Creature& small = records.creature(10);
            const Creature& large = records.creature(11);
            records.list(20, { 10, 11 });
            const Creature& placed = records.creature(1, 20, Npc::Template_UseModel);

            std::set<const Creature*> seen;
            for (std::uint32_t seed = 100; seed < 164; ++seed)
            {
                const CreatureChain chain = resolveCreatureChain(placed, sLevel, seed, records.lookup());
                ASSERT_EQ(chain.mRecords.size(), 2u);
                EXPECT_FALSE(chain.mEmpty);
                seen.insert(chain.mRecords[1]);
                // and the same seed gives the same creature again
                EXPECT_EQ(resolveCreatureChain(placed, sLevel, seed, records.lookup()).mRecords, chain.mRecords);
            }
            EXPECT_EQ(seen, (std::set<const Creature*>{ &small, &large }));
        }

        TEST(Esm4CreatureTemplateTest, aLevelledTemplateThatComesUpWithNothingEmptiesTheCreature)
        {
            Records records;
            records.creature(10);
            records.list(20, { 10 }, 100);
            const Creature& placed = records.creature(1, 20, Npc::Template_UseModel);

            const CreatureChain chain = resolveCreatureChain(placed, sLevel, 7, records.lookup());

            EXPECT_TRUE(chain.mEmpty);
            EXPECT_EQ(chain.mRecords, (std::vector<const Creature*>{ &placed }));
        }

        TEST(Esm4CreatureTemplateTest, anEmptyListEmptiesTheCreature)
        {
            Records records;
            records.list(20, {});
            const Creature& placed = records.creature(1, 20, Npc::Template_UseModel);

            EXPECT_TRUE(resolveCreatureChain(placed, sLevel, 7, records.lookup()).mEmpty);
        }

        TEST(Esm4CreatureTemplateTest, nothingFromATemplateTheCreatureDoesNotUseLeavesItStanding)
        {
            Records records;
            records.list(20, {}, 100);
            const Creature& placed = records.creature(1, 20, 0);

            const CreatureChain chain = resolveCreatureChain(placed, sLevel, 7, records.lookup());

            EXPECT_FALSE(chain.mEmpty);
            EXPECT_EQ(chain.mRecords, (std::vector<const Creature*>{ &placed }));
        }

        TEST(Esm4CreatureTemplateTest, listsWithinListsResolve)
        {
            Records records;
            const Creature& gecko = records.creature(10);
            records.list(21, { 10 });
            records.list(20, { 21 });
            const Creature& placed = records.creature(1, 20, Npc::Template_UseModel);

            const CreatureChain chain = resolveCreatureChain(placed, sLevel, 7, records.lookup());

            EXPECT_EQ(chain.mRecords, (std::vector<const Creature*>{ &placed, &gecko }));
            EXPECT_FALSE(chain.mEmpty);
        }

        TEST(Esm4CreatureTemplateTest, nothingFromANestedListEmptiesTheCreature)
        {
            Records records;
            records.creature(10);
            records.list(21, { 10 }, 100);
            records.list(20, { 21 });
            const Creature& placed = records.creature(1, 20, Npc::Template_UseModel);

            EXPECT_TRUE(resolveCreatureChain(placed, sLevel, 7, records.lookup()).mEmpty);
        }

        TEST(Esm4CreatureTemplateTest, aListThatContainsItselfEnds)
        {
            Records records;
            records.list(20, { 20 });
            const Creature& placed = records.creature(1, 20, Npc::Template_UseModel);

            const CreatureChain chain = resolveCreatureChain(placed, sLevel, 7, records.lookup());

            EXPECT_EQ(chain.mRecords, (std::vector<const Creature*>{ &placed }));
        }

        TEST(Esm4CreatureTemplateTest, anEntryAboveTheLevelIsNotPicked)
        {
            Records records;
            records.creature(10);
            records.list(20, { 10 }).mLvlObject[0].level = sLevel + 1;
            const Creature& placed = records.creature(1, 20, Npc::Template_UseModel);

            EXPECT_TRUE(resolveCreatureChain(placed, sLevel, 7, records.lookup()).mEmpty);
        }

        TEST(Esm4CreatureTemplateTest, anAspectComesFromTheFirstRecordThatDoesNotDeferIt)
        {
            Records records;
            const Creature& model = records.creature(3);
            const Creature& stats = records.creature(2, 3, Npc::Template_UseModel);
            const Creature& placed = records.creature(1, 2, Npc::Template_UseModel | Npc::Template_UseStats);
            const CreatureChain chain = resolveCreatureChain(placed, sLevel, 7, records.lookup());

            EXPECT_EQ(chooseCreatureTemplate(chain, Npc::Template_UseModel), &model);
            EXPECT_EQ(chooseCreatureTemplate(chain, Npc::Template_UseStats), &stats);
            EXPECT_EQ(chooseCreatureTemplate(chain, Npc::Template_UseBaseData), &placed);
        }

        TEST(Esm4CreatureTemplateTest, theLastRecordSuppliesWhatEveryRecordDefers)
        {
            Records records;
            // The template is missing, so the deferring record has to do.
            const Creature& placed = records.creature(1, 99, Npc::Template_UseModel);
            const CreatureChain chain = resolveCreatureChain(placed, sLevel, 7, records.lookup());

            EXPECT_EQ(chooseCreatureTemplate(chain, Npc::Template_UseModel), &placed);
        }

        TEST(Esm4CreatureTemplateTest, aRecordWithoutATemplateSuppliesEverythingWhateverItsFlagsSay)
        {
            Records records;
            const Creature& model = records.creature(2, 0, Npc::Template_UseModel);
            const Creature& placed = records.creature(1, 2, Npc::Template_UseModel);
            const CreatureChain chain = resolveCreatureChain(placed, sLevel, 7, records.lookup());

            EXPECT_EQ(chooseCreatureTemplate(chain, Npc::Template_UseModel), &model);
        }

        TEST(Esm4CreatureTemplateTest, anEmptyChainSuppliesNothing)
        {
            EXPECT_EQ(chooseCreatureTemplate(CreatureChain{}, Npc::Template_UseModel), nullptr);
        }
    }
}
