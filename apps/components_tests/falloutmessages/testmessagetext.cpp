#include <components/falloutmessages/messagequeues.hpp>
#include <components/falloutmessages/messagetext.hpp>

#include <gtest/gtest.h>

#include <array>
#include <string>
#include <vector>

namespace FalloutMessages
{
    namespace
    {
        TEST(FalloutMessageTextTest, variablesAreCountedAsTheCompilerCountsThem)
        {
            EXPECT_EQ(countVariables(""), 0u);
            EXPECT_EQ(countVariables("no variables"), 0u);
            EXPECT_EQ(countVariables("You have gained the Machine Head perk (Rank %.0f)"), 1u);
            EXPECT_EQ(countVariables("(Repair %.0f or higher required) or (Science %.0f or higher required)"), 2u);
            // %% is a percent sign, not a variable.
            EXPECT_EQ(countVariables("100%% efficient, %g kills"), 1u);
            // A lone % the text means as a percent still counts: the
            // compiler asks for a variable for it.
            EXPECT_EQ(countVariables("50% Chance"), 1u);
            EXPECT_EQ(countVariables("ends with %"), 1u);
        }

        TEST(FalloutMessageTextTest, theFormsTheGameUses)
        {
            const std::array<double, 2> rank = { 3.0, 0.0 };
            EXPECT_EQ(formatText("You have gained the Machine Head perk (Rank %.0f)", rank),
                "You have gained the Machine Head perk (Rank 3)");
            const std::array<double, 1> kills = { 12.0 };
            EXPECT_EQ(formatText("Current # of Kills: %g", kills), "Current # of Kills: 12");
            const std::array<double, 1> position = { 0.123456 };
            EXPECT_EQ(formatText("Random Position is %.5f", position), "Random Position is 0.12346");
            EXPECT_EQ(formatText("%.2f", position), "0.12");
            const std::array<double, 2> skills = { 45.0, 60.0 };
            EXPECT_EQ(formatText("(Repair %.0f) or (Science %.0f)", skills), "(Repair 45) or (Science 60)");
        }

        TEST(FalloutMessageTextTest, roundingIsPrintfs)
        {
            const std::array<double, 1> almost = { 2.6 };
            EXPECT_EQ(formatText("%.0f", almost), "3");
        }

        TEST(FalloutMessageTextTest, integerConversionsAndWidths)
        {
            const std::array<double, 3> values = { 7.9, -3.0, 255.0 };
            EXPECT_EQ(formatText("%d|%3i|%x", values), "7| -3|ff");
            EXPECT_EQ(formatText("[%5.1f]", values), "[  7.9]");
            EXPECT_EQ(formatText("[%-4.0f]", values), "[8   ]");
        }

        TEST(FalloutMessageTextTest, missingValuesAreZero)
        {
            EXPECT_EQ(formatText("Rank %.0f of %.0f", {}), "Rank 0 of 0");
        }

        TEST(FalloutMessageTextTest, percentSignsAndUnknownConversionsStayAsWritten)
        {
            const std::array<double, 2> values = { 1.0, 2.0 };
            EXPECT_EQ(formatText("100%% sure", values), "100% sure");
            // HelpApparel writes "% C": printf would read a wide character;
            // the text is kept, and its value still taken so the next one
            // lines up.
            EXPECT_EQ(formatText("50% Chance, %.0f", values), "50% Chance, 2");
            EXPECT_EQ(formatText("a string %s here", values), "a string %s here");
            EXPECT_EQ(formatText("trailing %", values), "trailing %");
            EXPECT_EQ(formatText("trailing %.2", values), "trailing %.2");
        }

        TEST(FalloutMessageTextTest, aliasesAreReplacedByTheResolver)
        {
            const AliasResolver resolve = [](std::string_view name, bool push) -> std::optional<std::string> {
                if (const Control* control = findControl(name))
                    return describeControl(control->mDefaultKey, push);
                if (name == "PCName")
                    return std::string("Courier");
                return std::nullopt;
            };
            EXPECT_EQ(expandAliases("To jump, &sUActnJump;.", resolve), "To jump, push Space.");
            EXPECT_EQ(expandAliases("To toggle between run and walk, &sUActnToggleRun;.", resolve),
                "To toggle between run and walk, push Caps Lock.");
            EXPECT_EQ(
                expandAliases("Use &-sUActnForward;&-sUActnSldleft;&-sUActnBack;&-sUActnSldright; to move.", resolve),
                "Use WASD to move.");
            EXPECT_EQ(expandAliases("Hello, &PCName;!", resolve), "Hello, Courier!");
            // Not an alias the resolver knows, or not closed: kept.
            EXPECT_EQ(expandAliases("&sXBLStick; and & more", resolve), "&sXBLStick; and & more");
            EXPECT_EQ(expandAliases("Tom & Jerry; friends", resolve), "Tom & Jerry; friends");
            EXPECT_EQ(expandAliases("&;", resolve), "&;");
            EXPECT_EQ(expandAliases("", resolve), "");
        }

        TEST(FalloutMessageTextTest, controls)
        {
            EXPECT_EQ(getControls().size(), 28u);
            ASSERT_NE(findControl("SUACTNGRAB"), nullptr);
            EXPECT_EQ(findControl("sUActnGrab")->mDefaultKey, "Z");
            EXPECT_EQ(findControl("sUActnNope"), nullptr);
            EXPECT_EQ(describeControl("", true), "push <NOT BOUND>");
            EXPECT_EQ(describeControl("E", false), "E");
            EXPECT_EQ(describeControl("RT", true, true), "pull RT");
        }

        TEST(FalloutMessageTextTest, hotkeyMarkersAreNotShown)
        {
            EXPECT_EQ(stripHotkey("&Leave"), "Leave");
            EXPECT_EQ(stripHotkey("Lea&ve & go"), "Leave & go");
            EXPECT_EQ(stripHotkey("Plain"), "Plain");
        }

        TEST(FalloutMessageTextTest, hiddenButtonsKeepTheirIndices)
        {
            const std::vector<std::string> labels = { "Leave it alone.", "[Repair 45] Fix it", "Take it" };
            const std::vector<ShownButton> shown = chooseButtons(labels, [](std::size_t index) { return index != 1; });
            ASSERT_EQ(shown.size(), 2u);
            EXPECT_EQ(shown[0].mLabel, "Leave it alone.");
            EXPECT_EQ(shown[0].mIndex, 0u);
            EXPECT_EQ(shown[1].mLabel, "Take it");
            EXPECT_EQ(shown[1].mIndex, 2u);
        }

        TEST(FalloutMessageTextTest, noButtonShownMeansOneOkAnsweringZero)
        {
            const std::vector<ShownButton> none = chooseButtons({}, [](std::size_t) { return true; });
            ASSERT_EQ(none.size(), 1u);
            EXPECT_EQ(none[0].mLabel, "OK");
            EXPECT_EQ(none[0].mIndex, 0u);

            const std::vector<std::string> labels = { "A", "B" };
            const std::vector<ShownButton> allHidden = chooseButtons(labels, [](std::size_t) { return false; });
            ASSERT_EQ(allHidden.size(), 1u);
            EXPECT_EQ(allHidden[0].mLabel, "OK");
            EXPECT_EQ(allHidden[0].mIndex, 0u);
        }

        TEST(FalloutMessageTextTest, atMostTenButtons)
        {
            const std::vector<std::string> labels(12, "x");
            EXPECT_EQ(chooseButtons(labels, [](std::size_t) { return true; }).size(), 10u);
        }

        TEST(FalloutNotificationQueueTest, oneAtATimeForItsSeconds)
        {
            NotificationQueue queue;
            EXPECT_EQ(queue.getCurrent(), nullptr);
            EXPECT_TRUE(queue.push({ "first", "", "", 2.f }));
            EXPECT_TRUE(queue.push({ "second", "", "", 4.f }));
            EXPECT_TRUE(queue.takeChanged());
            ASSERT_NE(queue.getCurrent(), nullptr);
            EXPECT_EQ(queue.getCurrent()->mText, "first");
            queue.update(1.9f);
            EXPECT_FALSE(queue.takeChanged());
            EXPECT_EQ(queue.getCurrent()->mText, "first");
            queue.update(0.2f);
            EXPECT_TRUE(queue.takeChanged());
            EXPECT_EQ(queue.getCurrent()->mText, "second");
            // The second's time starts when it appears.
            queue.update(3.9f);
            EXPECT_EQ(queue.getCurrent()->mText, "second");
            queue.update(0.2f);
            EXPECT_EQ(queue.getCurrent(), nullptr);
            EXPECT_TRUE(queue.takeChanged());
        }

        TEST(FalloutNotificationQueueTest, aRepeatOfTheLastOneQueuedIsDropped)
        {
            NotificationQueue queue;
            EXPECT_TRUE(queue.push({ .mText = "same" }));
            EXPECT_FALSE(queue.push({ .mText = "same" }));
            EXPECT_TRUE(queue.push({ .mText = "other" }));
            EXPECT_TRUE(queue.push({ .mText = "same" }));
            EXPECT_EQ(queue.size(), 3u);
            EXPECT_FALSE(queue.push({ .mText = "" }));
        }

        TEST(FalloutNotificationQueueTest, moveToHeadReplacesTheOneShowing)
        {
            NotificationQueue queue;
            queue.push({ .mText = "old" });
            queue.push({ .mText = "waiting" });
            queue.takeChanged();
            EXPECT_TRUE(queue.push({ .mText = "urgent" }, true));
            EXPECT_TRUE(queue.takeChanged());
            EXPECT_EQ(queue.getCurrent()->mText, "urgent");
            queue.update(2.f);
            EXPECT_EQ(queue.getCurrent()->mText, "waiting");
        }

        TEST(FalloutNotificationQueueTest, aLongFrameEndsOneAndTheNextStartsFresh)
        {
            NotificationQueue queue;
            queue.push({ "a", "", "", 1.f });
            queue.push({ "b", "", "", 1.f });
            queue.push({ "c", "", "", 1.f });
            queue.update(2.5f);
            ASSERT_NE(queue.getCurrent(), nullptr);
            EXPECT_EQ(queue.getCurrent()->mText, "b");
            queue.update(0.9f);
            EXPECT_EQ(queue.getCurrent()->mText, "b");
            queue.clear();
            EXPECT_EQ(queue.getCurrent(), nullptr);
        }

        MessageBoxRequest box(std::string_view requester, std::vector<ShownButton> buttons)
        {
            MessageBoxRequest request;
            request.mRequester = ESM::RefId::stringRefId(requester);
            request.mText = "text";
            request.mButtons = std::move(buttons);
            return request;
        }

        TEST(FalloutMessageBoxQueueTest, theAnswerIsReadOnceByItsOwnScript)
        {
            MessageBoxQueue queue;
            const ESM::RefId script = ESM::RefId::stringRefId("VCG01SCRIPT");
            const ESM::RefId other = ESM::RefId::stringRefId("Other");
            queue.push(box("VCG01SCRIPT", { { "Mister", 0 }, { "Ma'am", 1 } }));
            // Before and while the box is up: -1.
            EXPECT_EQ(queue.takeButtonPressed(script), -1);
            ASSERT_NE(queue.getFront(), nullptr);
            EXPECT_TRUE(queue.answer(1));
            EXPECT_EQ(queue.getFront(), nullptr);
            // Someone else asking gets nothing, and does not take it.
            EXPECT_EQ(queue.takeButtonPressed(other), -1);
            EXPECT_EQ(queue.peekButtonPressed(script), 1);
            EXPECT_EQ(queue.takeButtonPressed(script), 1);
            // Read once.
            EXPECT_EQ(queue.takeButtonPressed(script), -1);
        }

        TEST(FalloutMessageBoxQueueTest, aHiddenButtonCannotBePressed)
        {
            MessageBoxQueue queue;
            queue.push(box("a", { { "Leave", 0 }, { "Take", 2 } }));
            EXPECT_FALSE(queue.answer(1));
            EXPECT_FALSE(queue.answer(7));
            EXPECT_NE(queue.getFront(), nullptr);
            EXPECT_TRUE(queue.answer(2));
            EXPECT_EQ(queue.takeButtonPressed(ESM::RefId::stringRefId("a")), 2);
            EXPECT_FALSE(queue.answer(0)); // nothing open
        }

        TEST(FalloutMessageBoxQueueTest, boxesQueueAndEachAnswerGoesToItsOwnRequester)
        {
            MessageBoxQueue queue;
            queue.push(box("a", { { "OK", 0 } }));
            queue.push(box("b", { { "No", 0 }, { "Yes", 1 } }));
            EXPECT_EQ(queue.size(), 2u);
            EXPECT_TRUE(queue.answer(0));
            ASSERT_NE(queue.getFront(), nullptr);
            EXPECT_EQ(queue.getFront()->mRequester, ESM::RefId::stringRefId("b"));
            EXPECT_TRUE(queue.answer(1));
            EXPECT_EQ(queue.takeButtonPressed(ESM::RefId::stringRefId("b")), 1);
            EXPECT_EQ(queue.takeButtonPressed(ESM::RefId::stringRefId("a")), 0);
        }

        TEST(FalloutMessageBoxQueueTest, aNewBoxForgetsTheRequestersUnreadAnswer)
        {
            MessageBoxQueue queue;
            queue.push(box("a", { { "OK", 0 } }));
            queue.answer(0);
            queue.push(box("a", { { "OK", 0 } }));
            EXPECT_EQ(queue.takeButtonPressed(ESM::RefId::stringRefId("a")), -1);
            queue.clear();
            EXPECT_EQ(queue.getFront(), nullptr);
        }
    }
}
