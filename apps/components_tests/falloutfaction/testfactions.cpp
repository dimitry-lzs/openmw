#include <components/falloutfaction/factions.hpp>
#include <components/falloutfaction/reputation.hpp>

#include <gtest/gtest.h>

#include <map>
#include <vector>

namespace
{
    using namespace FalloutFaction;

    ESM::FormId id(std::uint32_t value)
    {
        return ESM::FormId::fromUint32(value);
    }

    const ESM::FormId ncr = id(0x10);
    const ESM::FormId legion = id(0x11);
    const ESM::FormId player = id(0x12);
    const ESM::FormId town = id(0x13);

    TEST(FalloutFactionReactionsTest, set_modifier_adds_updates_and_removes)
    {
        Reactions reactions;
        reactions.setModifier(ncr, 0);
        EXPECT_TRUE(reactions.getRelations().empty());
        reactions.setModifier(ncr, 20);
        EXPECT_EQ(reactions.getModifier(ncr), 20);
        reactions.setModifier(ncr, 0);
        EXPECT_TRUE(reactions.getRelations().empty());

        // A zero modifier keeps an entry that carries a combat reaction.
        reactions.setCombat(legion, Combat::Enemy);
        reactions.setModifier(legion, 0);
        EXPECT_EQ(reactions.getCombat(legion), Combat::Enemy);
    }

    TEST(FalloutFactionReactionsTest, modify_modifier_keeps_a_combat_reaction)
    {
        Reactions reactions;
        reactions.modifyModifier(ncr, 5);
        EXPECT_EQ(reactions.getModifier(ncr), 5);
        reactions.modifyModifier(ncr, -5);
        EXPECT_TRUE(reactions.getRelations().empty());

        reactions.setCombat(legion, Combat::Ally);
        reactions.modifyModifier(legion, 3);
        reactions.modifyModifier(legion, -3);
        EXPECT_EQ(reactions.getCombat(legion), Combat::Ally);
        EXPECT_EQ(reactions.getModifier(legion), 0);
    }

    TEST(FalloutFactionReactionsTest, set_combat_adds_only_what_is_not_neutral)
    {
        Reactions reactions;
        reactions.setCombat(ncr, Combat::Neutral);
        EXPECT_TRUE(reactions.getRelations().empty());
        reactions.setCombat(ncr, Combat::Enemy);
        reactions.setCombat(ncr, Combat::Neutral);
        ASSERT_EQ(reactions.getRelations().size(), 1u);
        EXPECT_EQ(reactions.getCombat(ncr), Combat::Neutral);
    }

    TEST(FalloutFactionReactionsTest, first_entry_answers)
    {
        Reactions reactions;
        reactions.add({ ncr, 1, Combat::Enemy });
        reactions.add({ ncr, 2, Combat::Ally });
        EXPECT_EQ(reactions.getCombat(ncr), Combat::Enemy);
        EXPECT_EQ(reactions.getModifier(ncr), 1);
    }

    TEST(FalloutFactionReactionsTest, friendships_are_made_mutual)
    {
        std::map<ESM::FormId, Reactions> all;
        all[ncr].add({ legion, 0, Combat::Friend });
        all[ncr].add({ town, 0, Combat::Ally });
        all[legion].add({ ncr, 0, Combat::Enemy });
        all[town].add({ ncr, 0, Combat::Ally });
        all[ncr].add({ id(0x99), 0, Combat::Ally }); // a race, not a faction
        const std::vector<ESM::FormId> ids{ ncr, legion, town };
        const auto changed = makeFriendshipsMutual(ids, [&](const ESM::FormId& f) -> Reactions* {
            const auto it = all.find(f);
            return it == all.end() ? nullptr : &it->second;
        });
        ASSERT_EQ(changed.size(), 1u);
        EXPECT_EQ(changed[0].first, ncr);
        EXPECT_EQ(changed[0].second, legion);
        EXPECT_EQ(all[legion].getCombat(ncr), Combat::Friend);
        EXPECT_EQ(all[town].getCombat(ncr), Combat::Ally);
    }

    TEST(FalloutFactionCombineTest, priority_order)
    {
        EXPECT_EQ(combine(Combat::Neutral, Combat::Enemy), Combat::Enemy);
        EXPECT_EQ(combine(Combat::Neutral, Combat::Neutral), Combat::Neutral);
        EXPECT_EQ(combine(Combat::Enemy, Combat::Neutral), Combat::Enemy);
        EXPECT_EQ(combine(Combat::Enemy, Combat::Friend), Combat::Friend);
        EXPECT_EQ(combine(Combat::Friend, Combat::Enemy), Combat::Friend);
        EXPECT_EQ(combine(Combat::Friend, Combat::Ally), Combat::Ally);
        EXPECT_EQ(combine(Combat::Ally, Combat::Enemy), Combat::Ally);
    }

    TEST(FalloutFactionMembershipTest, record_only)
    {
        const std::vector<Member> record{ { ncr, 0 }, { town, 2 } };
        EXPECT_TRUE(isInFaction(record, nullptr, ncr));
        EXPECT_FALSE(isInFaction(record, nullptr, legion));
        EXPECT_EQ(gameFactionRank(record, nullptr, town), 1);
        EXPECT_EQ(gameFactionRank(record, nullptr, legion), -1);
        EXPECT_EQ(keptRank(record, nullptr, town), 2);
        EXPECT_EQ(currentFactions(record, nullptr), (std::vector<ESM::FormId>{ ncr, town }));
    }

    TEST(FalloutFactionMembershipTest, add_remove_and_remove_all)
    {
        const std::vector<Member> record{ { ncr, 0 }, { town, 2 } };
        MembershipChanges changes;
        changes.setRank(legion, 3);
        EXPECT_TRUE(isInFaction(record, &changes, legion));
        EXPECT_EQ(keptRank(record, &changes, legion), 3);
        changes.expel(ncr);
        EXPECT_FALSE(isInFaction(record, &changes, ncr));
        EXPECT_EQ(currentFactions(record, &changes), (std::vector<ESM::FormId>{ town, legion }));

        changes.expelAll(record);
        EXPECT_TRUE(currentFactions(record, &changes).empty());
        EXPECT_FALSE(isInFaction(record, &changes, town));
        EXPECT_FALSE(isInFaction(record, &changes, legion));

        // Rejoining after being expelled from everything.
        changes.setRank(town, 0);
        EXPECT_TRUE(isInFaction(record, &changes, town));
    }

    TEST(FalloutFactionMembershipTest, a_negative_record_rank_is_not_a_current_faction)
    {
        // GetInFaction counts any record entry; the faction walks do not.
        const std::vector<Member> record{ { ncr, -1 } };
        EXPECT_TRUE(isInFaction(record, nullptr, ncr));
        EXPECT_TRUE(currentFactions(record, nullptr).empty());
        EXPECT_EQ(gameFactionRank(record, nullptr, ncr), -1);
    }

    TEST(FalloutFactionMembershipTest, rank_stored_as_a_signed_byte)
    {
        MembershipChanges changes;
        changes.setRank(ncr, 255);
        EXPECT_TRUE(changes.isExpelled(ncr));
        changes.setRank(ncr, 300);
        EXPECT_EQ(changes.find(ncr)->mRank, 44);
    }

    TEST(FalloutFactionMembershipTest, set_and_mod_faction_rank)
    {
        const std::vector<Member> record{ { ncr, 0 } };
        MembershipChanges changes;
        setFactionRank(record, changes, ncr, 4);
        EXPECT_EQ(keptRank(record, &changes, ncr), 4);
        setFactionRank(record, changes, ncr, -1);
        EXPECT_FALSE(isInFaction(record, &changes, ncr));

        // Not a member: the rank is stored as given, -1 included.
        MembershipChanges other;
        setFactionRank(record, other, legion, -1);
        EXPECT_FALSE(isInFaction(record, &other, legion));
        setFactionRank(record, other, legion, 2);
        EXPECT_TRUE(isInFaction(record, &other, legion));

        // ModFactionRank starts from what GetFactionRank answers (1).
        MembershipChanges modded;
        modifyFactionRank(record, modded, ncr, 2);
        EXPECT_EQ(keptRank(record, &modded, ncr), 3);
        modifyFactionRank(record, modded, ncr, -10);
        EXPECT_EQ(keptRank(record, &modded, ncr), 0);
        modifyFactionRank(record, modded, legion, 1);
        EXPECT_FALSE(isInFaction(record, &modded, legion));
    }

    TEST(FalloutFactionMembershipTest, record_rank_for_the_player_skips_an_expelling_faction)
    {
        const std::vector<Member> record{ { ncr, 2 } };
        const auto flags = [](const ESM::FormId& f) { return f == ncr ? Flag::PCExpelled : 0u; };
        EXPECT_EQ(recordRank(record, ncr, false, flags), 2);
        EXPECT_EQ(recordRank(record, ncr, true, flags), -1);
        EXPECT_EQ(recordRank(record, legion, false, flags), -1);
    }

    struct World
    {
        std::map<ESM::FormId, Reactions> mReactions;
        std::map<ESM::FormId, std::uint32_t> mFlags;

        ActorRelation relation(
            const std::vector<ESM::FormId>& mine, const std::vector<ESM::FormId>& theirs, bool theyArePlayer)
        {
            return relationBetween(
                mine, theirs, theyArePlayer,
                [&](const ESM::FormId& f) -> const Reactions* {
                    const auto it = mReactions.find(f);
                    return it == mReactions.end() ? nullptr : &it->second;
                },
                [&](const ESM::FormId& f) {
                    const auto it = mFlags.find(f);
                    return it == mFlags.end() ? 0u : it->second;
                });
        }
    };

    TEST(FalloutFactionRelationTest, pairs_combine_and_ally_ends_the_search)
    {
        World world;
        world.mReactions[ncr].add({ legion, 0, Combat::Enemy });
        world.mReactions[ncr].add({ town, 0, Combat::Friend });
        world.mReactions[town].add({ legion, 0, Combat::Ally });
        EXPECT_EQ(world.relation({ ncr }, { legion }, false).mCombat, Combat::Enemy);
        EXPECT_EQ(world.relation({ ncr }, { legion, town }, false).mCombat, Combat::Friend);
        EXPECT_EQ(world.relation({ ncr, town }, { legion }, false).mCombat, Combat::Ally);
        EXPECT_EQ(world.relation({}, { legion }, false).mCombat, Combat::Neutral);
        EXPECT_EQ(world.relation({ legion }, { ncr }, false).mCombat, Combat::Neutral);
    }

    TEST(FalloutFactionRelationTest, a_faction_with_the_player_as_enemy)
    {
        World world;
        world.mReactions[ncr].add({ player, 0, Combat::Friend });
        world.mFlags[town] = Flag::PCEnemy;
        const ActorRelation before = world.relation({ ncr, town }, { player }, true);
        EXPECT_EQ(before.mCombat, Combat::Enemy);
        EXPECT_TRUE(before.mFromCrime);
        // The flag only matters towards the player.
        EXPECT_EQ(world.relation({ ncr, town }, { player }, false).mCombat, Combat::Friend);
        // A later faction's answer still combines on top.
        world.mReactions[legion].add({ player, 0, Combat::Friend });
        EXPECT_EQ(world.relation({ town, legion }, { player }, true).mCombat, Combat::Friend);
    }

    TEST(FalloutReputationTest, levels_and_fraction)
    {
        const ReputationSettings settings;
        Reputation reputation(20.f);
        EXPECT_EQ(reputation.getLevel(Side::Fame, settings), 0);
        reputation.set(Side::Fame, 3.f, settings);
        EXPECT_FLOAT_EQ(reputation.getFraction(Side::Fame), 0.15f);
        EXPECT_EQ(reputation.getLevel(Side::Fame, settings), 1);
        reputation.set(Side::Fame, 10.f, settings);
        EXPECT_EQ(reputation.getLevel(Side::Fame, settings), 2);
        reputation.set(Side::Fame, 20.f, settings);
        EXPECT_EQ(reputation.getLevel(Side::Fame, settings), 3);
        EXPECT_EQ(reputation.getLevel(Side::Infamy, settings), 0);

        Reputation empty(0.f);
        empty.set(Side::Fame, 5.f, settings);
        EXPECT_EQ(empty.getFraction(Side::Fame), 0.f);
        EXPECT_EQ(empty.getLevel(Side::Fame, settings), 0);
    }

    TEST(FalloutReputationTest, bumps_clamp_and_ignore_bad_sizes)
    {
        const ReputationSettings settings;
        Reputation reputation(15.f);
        ReputationChange change = reputation.addBump(Side::Fame, 3, settings);
        EXPECT_TRUE(change.mApplied);
        EXPECT_EQ(change.mAfter, 4.f);
        EXPECT_EQ(change.mLevelBefore, 0);
        EXPECT_EQ(change.mLevelAfter, 1);
        reputation.addBump(Side::Fame, 5, settings);
        EXPECT_EQ(reputation.getValue(Side::Fame), 15.f);
        EXPECT_FALSE(reputation.addBump(Side::Fame, 0, settings).mApplied);
        EXPECT_FALSE(reputation.addBump(Side::Fame, 6, settings).mApplied);
        reputation.removeBump(Side::Fame, 5, settings);
        EXPECT_EQ(reputation.getValue(Side::Fame), 3.f);
        reputation.removeBump(Side::Fame, 4, settings);
        EXPECT_EQ(reputation.getValue(Side::Fame), 0.f);
        reputation.addBump(Side::Infamy, 1, settings);
        EXPECT_EQ(reputation.getValue(Side::Infamy), 1.f);
        EXPECT_EQ(reputation.getValue(Side::Fame), 0.f);
    }

    TEST(FalloutReputationTest, exact_changes_clamp_one_way_and_set_does_not)
    {
        const ReputationSettings settings;
        Reputation reputation(10.f);
        reputation.addExact(Side::Infamy, 999.9f, settings);
        EXPECT_EQ(reputation.getValue(Side::Infamy), 10.f);
        reputation.addExact(Side::Infamy, -25.f, settings);
        EXPECT_EQ(reputation.getValue(Side::Infamy), -15.f);
        reputation.removeExact(Side::Infamy, 1.f, settings);
        EXPECT_EQ(reputation.getValue(Side::Infamy), 0.f);
        reputation.removeExact(Side::Infamy, -40.f, settings);
        EXPECT_EQ(reputation.getValue(Side::Infamy), 40.f);
        reputation.set(Side::Infamy, -3.f, settings);
        EXPECT_EQ(reputation.getValue(Side::Infamy), -3.f);
    }

    TEST(FalloutReputationTest, threshold_codes)
    {
        // Both levels 0: 1, whatever the mode (3 included).
        for (int mode = 0; mode < 4; ++mode)
            EXPECT_EQ(thresholdCode(mode, 0, 0), 1);
        EXPECT_EQ(thresholdCode(0, 1, 1), 3);
        EXPECT_EQ(thresholdCode(0, 2, 2), 4);
        EXPECT_EQ(thresholdCode(0, 3, 3), 5);
        EXPECT_EQ(thresholdCode(0, 3, 2), 2);
        EXPECT_EQ(thresholdCode(0, 2, 3), 2);
        EXPECT_EQ(thresholdCode(0, 1, 0), 0);
        EXPECT_EQ(thresholdCode(0, 3, 1), 0);
        EXPECT_EQ(thresholdCode(1, 1, 0), 4);
        EXPECT_EQ(thresholdCode(1, 2, 0), 5);
        EXPECT_EQ(thresholdCode(1, 3, 0), 6);
        EXPECT_EQ(thresholdCode(1, 2, 1), 2);
        EXPECT_EQ(thresholdCode(1, 3, 1), 3);
        EXPECT_EQ(thresholdCode(1, 1, 1), 0);
        EXPECT_EQ(thresholdCode(1, 0, 2), 0);
        EXPECT_EQ(thresholdCode(2, 0, 1), 4);
        EXPECT_EQ(thresholdCode(2, 0, 2), 5);
        EXPECT_EQ(thresholdCode(2, 0, 3), 6);
        EXPECT_EQ(thresholdCode(2, 1, 2), 2);
        EXPECT_EQ(thresholdCode(2, 1, 3), 3);
        EXPECT_EQ(thresholdCode(2, 2, 0), 0);
        EXPECT_EQ(thresholdCode(3, 2, 0), 0);

        const ReputationSettings settings;
        Reputation goodsprings(15.f);
        goodsprings.addBump(Side::Fame, 3, settings); // 4 of 15: level 1
        EXPECT_EQ(goodsprings.getThreshold(1, settings), 4);
        EXPECT_EQ(goodsprings.getThreshold(0, settings), 0);
    }

    TEST(FalloutReputationTest, side_from_argument)
    {
        EXPECT_EQ(toSide(1), Side::Fame);
        EXPECT_EQ(toSide(0), Side::Infamy);
        EXPECT_EQ(toSide(2), Side::Infamy);
    }
}
