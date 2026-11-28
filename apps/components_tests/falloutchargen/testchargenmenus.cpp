#include <components/falloutchargen/levelup.hpp>
#include <components/falloutchargen/nameentry.hpp>
#include <components/falloutchargen/racesex.hpp>
#include <components/falloutchargen/special.hpp>
#include <components/falloutchargen/tagskills.hpp>
#include <components/falloutchargen/traits.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace FalloutChargen;

    const SpecialNames sNames{ "Strength", "Perception", "Endurance", "Charisma", "Intelligence", "Agility", "Luck" };

    TEST(FalloutChargenMenuTest, formatCountFillsWholeNumbersOnly)
    {
        EXPECT_EQ(formatCount("ATTRIBUTES: %d/%d Points Assigned", 3, 33), "ATTRIBUTES: 3/33 Points Assigned");
        EXPECT_EQ(formatCount("WELCOME TO LEVEL %d", 2), "WELCOME TO LEVEL 2");
        EXPECT_EQ(formatCount("CHOOSE UP TO %d TRAITS (OR NONE)", 2), "CHOOSE UP TO 2 TRAITS (OR NONE)");
        // Anything but %d, or too many of them, is shown as written.
        EXPECT_EQ(formatCount("%s here", 1), "%s here");
        EXPECT_EQ(formatCount("%d of %d", 1), "%d of %d");
        EXPECT_EQ(formatCount("100%% done", 1), "100% done");
        EXPECT_EQ(formatCount("", 1), "");
    }

    TEST(FalloutChargenMenuTest, findRowMatchesLabelsCompactLabelsAndNumbers)
    {
        View view;
        view.mRows.push_back({ .mLabel = "Energy Weapons" });
        view.mRows.push_back({ .mLabel = "Guns" });
        EXPECT_EQ(findRow(view, "energy weapons"), 0u);
        EXPECT_EQ(findRow(view, "EnergyWeapons"), 0u);
        EXPECT_EQ(findRow(view, "1"), 1u);
        EXPECT_EQ(findRow(view, "2"), std::nullopt);
        EXPECT_EQ(findRow(view, "Melee"), std::nullopt);
        EXPECT_EQ(findRow(view, ""), std::nullopt);
    }

    TEST(FalloutChargenMenuTest, playerNameNeedsAPrintableCharacter)
    {
        EXPECT_TRUE(isValidPlayerName("Courier"));
        EXPECT_TRUE(isValidPlayerName(" Six "));
        EXPECT_FALSE(isValidPlayerName(""));
        EXPECT_FALSE(isValidPlayerName("   "));
        EXPECT_FALSE(isValidPlayerName("Back\\slash"));
        EXPECT_FALSE(isValidPlayerName("Til~de"));
        EXPECT_FALSE(isValidPlayerName("Tab\tbed"));
    }

    TEST(FalloutChargenMenuTest, nameEntryKeepsOnlyAValidName)
    {
        NameEntry entry("Courier", Texts{});
        EXPECT_EQ(entry.getMenuId(), 1051);
        EXPECT_EQ(entry.view().mText, "Courier");
        EXPECT_TRUE(entry.setText("   "));
        EXPECT_FALSE(entry.confirm());
        EXPECT_FALSE(entry.view().mButtons[0].mEnabled);
        EXPECT_TRUE(entry.setText("Six"));
        EXPECT_TRUE(entry.confirm());
        EXPECT_EQ(entry.getOutcome(), Outcome::Done);
        EXPECT_EQ(entry.getName(), "Six");
        // Closed: nothing more changes it.
        EXPECT_FALSE(entry.setText("Seven"));
        EXPECT_FALSE(entry.cancel());
    }

    TEST(FalloutChargenMenuTest, nameEntryCanBeCancelled)
    {
        NameEntry entry("Courier", Texts{});
        EXPECT_TRUE(entry.press(ButtonAction::Cancel));
        EXPECT_EQ(entry.getOutcome(), Outcome::Cancelled);
    }

    TEST(FalloutChargenMenuTest, raceSexMenuStartsOnThePlayersRaceAndSex)
    {
        RaceSexMenu menu({ { 0x19, "Caucasian" }, { 0x424a, "African American" } }, 0x424a, Sex::Female, Texts{});
        EXPECT_EQ(menu.getMenuId(), 1036);
        View view = menu.view();
        ASSERT_EQ(view.mRows.size(), 4u);
        EXPECT_TRUE(view.mRows[1].mSelected);
        EXPECT_TRUE(view.mRows[3].mSelected);
        EXPECT_TRUE(menu.select(0));
        EXPECT_TRUE(menu.select(2));
        EXPECT_FALSE(menu.select(4));
        EXPECT_TRUE(menu.confirm());
        EXPECT_EQ(menu.getRace(), 0x19u);
        EXPECT_EQ(menu.getSex(), Sex::Male);
        EXPECT_FALSE(menu.select(1));
    }

    TEST(FalloutChargenMenuTest, raceSexMenuWithoutRaces)
    {
        RaceSexMenu menu({}, 7, Sex::Male, Texts{});
        EXPECT_EQ(menu.view().mRows.size(), 2u);
        EXPECT_TRUE(menu.confirm());
        EXPECT_EQ(menu.getRace(), std::nullopt);
    }

    TEST(FalloutChargenMenuTest, vigorTesterSpendsTheBudgetOverTheValues)
    {
        // The opening: all fives (35) and a budget of 40.
        VigorTester tester({ 5, 5, 5, 5, 5, 5, 5 }, 40, sNames, Texts{});
        EXPECT_EQ(tester.getMenuId(), 1074);
        EXPECT_EQ(tester.getPointsLeft(), 5);
        EXPECT_FALSE(tester.confirm());
        for (int i = 0; i < 5; ++i)
            EXPECT_TRUE(tester.increase(4));
        EXPECT_EQ(tester.getValues()[4], 10);
        // At 10 it stops, and with the budget spent nothing rises.
        EXPECT_FALSE(tester.increase(4));
        EXPECT_FALSE(tester.increase(0));
        EXPECT_FALSE(tester.view().mRows[0].mCanIncrease);
        // Taking points from a value frees them.
        EXPECT_TRUE(tester.decrease(0));
        EXPECT_TRUE(tester.decrease(0));
        EXPECT_EQ(tester.getPointsLeft(), 2);
        EXPECT_FALSE(tester.confirm());
        EXPECT_TRUE(tester.increase(6));
        EXPECT_TRUE(tester.increase(6));
        EXPECT_TRUE(tester.view().mButtons[0].mEnabled);
        EXPECT_TRUE(tester.confirm());
        EXPECT_EQ(tester.getValues(), (SpecialValues{ 3, 5, 5, 5, 10, 5, 7 }));
    }

    TEST(FalloutChargenMenuTest, vigorTesterHoldsValuesBetweenOneAndTen)
    {
        VigorTester tester({ 1, 1, 1, 1, 1, 1, 1 }, 35, sNames, Texts{});
        EXPECT_FALSE(tester.decrease(0));
        EXPECT_FALSE(tester.view().mRows[0].mCanDecrease);
        EXPECT_FALSE(tester.increase(7));
        EXPECT_FALSE(tester.decrease(7));
        // A total already over the budget can only come down.
        VigorTester over({ 10, 10, 10, 10, 1, 1, 1 }, 35, sNames, Texts{});
        EXPECT_EQ(over.getPointsLeft(), -8);
        EXPECT_FALSE(over.increase(4));
        EXPECT_FALSE(over.confirm());
    }

    TEST(FalloutChargenMenuTest, setSpecialPointsRedistributesEverything)
    {
        // VCG04's revision: all fives, then SetSPECIALPoints 40.
        AttributeMenu menu({ 5, 5, 5, 5, 5, 5, 5 }, 40, false, sNames, Texts{});
        EXPECT_EQ(menu.getMenuId(), 1048);
        EXPECT_EQ(menu.getPoints(), 33);
        EXPECT_EQ(menu.getPointsUsed(), 28);
        EXPECT_EQ(menu.view().mTitle, "ATTRIBUTES: 28/33 Points Assigned");
        EXPECT_EQ(menu.view().mCounter, "Distribute 5 Points");
        // A redistribution may take a value under where it started.
        EXPECT_TRUE(menu.decrease(0));
        EXPECT_EQ(menu.getPointsUsed(), 27);
        for (int i = 0; i < 5; ++i)
            EXPECT_TRUE(menu.increase(1));
        EXPECT_FALSE(menu.increase(1));
        EXPECT_EQ(menu.view().mCounter, "Distribute 1 Point");
        EXPECT_FALSE(menu.confirm());
        EXPECT_TRUE(menu.increase(2));
        EXPECT_TRUE(menu.view().mCounter.empty());
        EXPECT_FALSE(menu.increase(3));
        EXPECT_TRUE(menu.confirm());
        EXPECT_EQ(menu.getResult(), (SpecialValues{ 4, 10, 6, 5, 5, 5, 5 }));
    }

    TEST(FalloutChargenMenuTest, addSpecialPointsOnlyAdds)
    {
        AttributeMenu menu({ 5, 5, 5, 5, 5, 5, 10 }, 2, true, sNames, Texts{});
        EXPECT_EQ(menu.getPoints(), 2);
        EXPECT_EQ(menu.getPointsUsed(), 0);
        EXPECT_FALSE(menu.decrease(0));
        EXPECT_FALSE(menu.increase(6));
        EXPECT_TRUE(menu.increase(0));
        EXPECT_TRUE(menu.decrease(0));
        EXPECT_FALSE(menu.decrease(0));
        EXPECT_TRUE(menu.increase(0));
        EXPECT_TRUE(menu.increase(1));
        EXPECT_TRUE(menu.reset());
        EXPECT_EQ(menu.getPointsUsed(), 0);
        EXPECT_EQ(menu.getResult()[0], 5);
    }

    std::vector<SkillEntry> skills()
    {
        return { { 32, "Barter", 15, false }, { 34, "Energy Weapons", 30, true }, { 41, "Guns", 15, false },
            { 45, "Science", 15, false } };
    }

    TEST(FalloutChargenMenuTest, setTagSkillsPicksExactlyTheCount)
    {
        // SetTagSkills 3 1: the tag the player has starts picked and counts.
        TagSkillMenu menu(skills(), 3, false, true, 15, Texts{});
        View view = menu.view();
        EXPECT_EQ(view.mTitle, "SKILLS:  1/3 Selected");
        EXPECT_EQ(view.mCounter, "Tag 2 Skills");
        ASSERT_EQ(view.mRows.size(), 4u);
        EXPECT_EQ(view.mRows[1].mLabel, "Energy Weapons");
        EXPECT_TRUE(view.mRows[1].mSelected);
        EXPECT_EQ(view.mRows[1].mValue, "30");
        EXPECT_FALSE(menu.confirm());
        EXPECT_TRUE(menu.select(0));
        EXPECT_EQ(menu.view().mRows[0].mValue, "30");
        EXPECT_TRUE(menu.select(3));
        EXPECT_FALSE(menu.select(2));
        // A picked one can be given back, even the old tag.
        EXPECT_TRUE(menu.select(1));
        EXPECT_EQ(menu.view().mRows[1].mValue, "15");
        EXPECT_TRUE(menu.select(2));
        EXPECT_TRUE(menu.confirm());
        EXPECT_EQ(menu.getTags(), (std::vector<int>{ 32, 41, 45 }));
    }

    TEST(FalloutChargenMenuTest, setTagSkillsWithoutShowingTheOldTags)
    {
        TagSkillMenu menu(skills(), 1, false, false, 15, Texts{});
        EXPECT_EQ(menu.getPicked(), 0);
        EXPECT_FALSE(menu.view().mRows[1].mSelected);
        EXPECT_EQ(menu.view().mRows[1].mValue, "15");
        EXPECT_TRUE(menu.select(2));
        EXPECT_TRUE(menu.reset());
        EXPECT_EQ(menu.getPicked(), 0);
    }

    TEST(FalloutChargenMenuTest, addTagSkillsKeepsTheOldTags)
    {
        TagSkillMenu menu(skills(), 1, true, true, 15, Texts{});
        EXPECT_EQ(menu.getPicked(), 0);
        EXPECT_FALSE(menu.select(1));
        EXPECT_TRUE(menu.select(0));
        EXPECT_TRUE(menu.reset());
        EXPECT_TRUE(menu.view().mRows[1].mSelected);
        EXPECT_FALSE(menu.view().mRows[0].mSelected);
        EXPECT_TRUE(menu.select(3));
        EXPECT_TRUE(menu.confirm());
        EXPECT_EQ(menu.getTags(), (std::vector<int>{ 34, 45 }));
    }

    TEST(FalloutChargenMenuTest, traitMenuTakesUpToTheMaximumOrNone)
    {
        std::vector<PerkEntry> traits{ { 0, "Wild Wasteland", true, 1 }, { 1, "Fast Shot", true, 1 },
            { 2, "Small Frame", false, 1 }, { 3, "Built to Destroy", true, 1 } };
        TraitMenu menu(traits, 2, Texts{});
        View view = menu.view();
        EXPECT_EQ(view.mTitle, "CHOOSE UP TO 2 TRAITS");
        // Available first, then by name.
        EXPECT_EQ(view.mRows[0].mLabel, "Built to Destroy");
        EXPECT_EQ(view.mRows[3].mLabel, "Small Frame");
        EXPECT_TRUE(view.mRows[3].mUnavailable);
        EXPECT_FALSE(menu.select(3));
        EXPECT_TRUE(menu.select(2));
        EXPECT_TRUE(menu.select(1));
        EXPECT_FALSE(menu.select(0));
        EXPECT_TRUE(menu.select(1));
        EXPECT_TRUE(menu.select(0));
        EXPECT_TRUE(menu.confirm());
        EXPECT_EQ(menu.getChosen(), (std::vector<std::size_t>{ 3, 0 }));
    }

    TEST(FalloutChargenMenuTest, traitMenuCanBeLeftEmpty)
    {
        TraitMenu menu({}, 1, Texts{});
        EXPECT_EQ(menu.view().mTitle, "CHOOSE 1 TRAIT");
        EXPECT_TRUE(menu.confirm());
        EXPECT_TRUE(menu.getChosen().empty());
    }

    TEST(FalloutChargenMenuTest, levelUpSpendsSkillPointsThenTakesOnePerk)
    {
        std::vector<PerkEntry> perks{ { 7, "Black Widow", true, 2 }, { 8, "Hunter", false, 2 },
            { 9, "Intense Training", true, 2, 1, 10 } };
        LevelUpMenu menu(2, skills(), 3, 2, perks, Texts{});
        EXPECT_EQ(menu.getMenuId(), 1027);
        View view = menu.view();
        EXPECT_EQ(view.mTitle, "WELCOME TO LEVEL 2");
        EXPECT_EQ(view.mCounter, "ASSIGN 3 SKILL POINTS");
        EXPECT_FALSE(menu.decrease(0));
        EXPECT_FALSE(menu.confirm());
        // A tag skill rises by the multiplier per point.
        EXPECT_TRUE(menu.increase(1));
        EXPECT_EQ(menu.view().mRows[1].mValue, "32");
        EXPECT_TRUE(menu.increase(0));
        EXPECT_EQ(menu.view().mCounter, "ASSIGN 1 SKILL POINT");
        EXPECT_TRUE(menu.increase(0));
        EXPECT_FALSE(menu.increase(2));
        EXPECT_TRUE(menu.view().mCounter.empty());
        EXPECT_FALSE(menu.select(0));
        EXPECT_TRUE(menu.confirm());
        EXPECT_EQ(menu.getPage(), 1);
        view = menu.view();
        EXPECT_EQ(view.mCounter, "CHOOSE 1 PERK");
        EXPECT_EQ(view.mRows[1].mLabel, "Intense Training (2)");
        EXPECT_FALSE(menu.confirm());
        EXPECT_FALSE(menu.select(2));
        EXPECT_TRUE(menu.select(0));
        EXPECT_TRUE(menu.select(1));
        EXPECT_TRUE(menu.back());
        EXPECT_EQ(menu.getPage(), 0);
        EXPECT_TRUE(menu.confirm());
        EXPECT_TRUE(menu.confirm());
        EXPECT_EQ(menu.getOutcome(), Outcome::Done);
        EXPECT_EQ(menu.getPerk(), 9u);
        EXPECT_EQ(menu.getSkillResults(), (std::vector<std::pair<int, int>>{ { 32, 17 }, { 34, 32 } }));
    }

    TEST(FalloutChargenMenuTest, levelUpWithoutAPerkEndsOnTheSkillPage)
    {
        LevelUpMenu menu(3, skills(), 0, 1, {}, Texts{});
        EXPECT_EQ(menu.getLastPage(), 0);
        EXPECT_TRUE(menu.view().mButtons.back().mEnabled);
        EXPECT_TRUE(menu.confirm());
        EXPECT_EQ(menu.getOutcome(), Outcome::Done);
        EXPECT_TRUE(menu.getSkillResults().empty());
    }

    TEST(FalloutChargenMenuTest, levelUpPointsAreHeldToTheRoomLeft)
    {
        std::vector<SkillEntry> high{ { 32, "Barter", 99, false }, { 34, "Guns", 100, false } };
        LevelUpMenu menu(2, high, 11, 1, {}, Texts{});
        EXPECT_EQ(menu.getSkillPoints(), 1);
        EXPECT_FALSE(menu.increase(1));
        EXPECT_TRUE(menu.increase(0));
        EXPECT_FALSE(menu.increase(0));
        // A skill can never leave the menu above 100.
        std::vector<SkillEntry> tagged{ { 32, "Barter", 99, true } };
        LevelUpMenu tag(2, tagged, 5, 2, {}, Texts{});
        EXPECT_EQ(tag.getSkillPoints(), 1);
        EXPECT_TRUE(tag.increase(0));
        EXPECT_EQ(tag.view().mRows[0].mValue, "100");
        EXPECT_TRUE(tag.confirm());
        EXPECT_EQ(tag.getSkillResults(), (std::vector<std::pair<int, int>>{ { 32, 100 } }));
        // No skills at all: nothing to spend.
        LevelUpMenu none(2, {}, 11, 1, {}, Texts{});
        EXPECT_EQ(none.getSkillPoints(), 0);
    }
}
