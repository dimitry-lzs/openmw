#include <components/testharness/script.hpp>

#include <gtest/gtest.h>

#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace TestHarness
{
    namespace
    {
        Script parse(const std::string& text)
        {
            std::istringstream stream(text);
            return Script::parse(stream);
        }

        std::string describe(const Action& action)
        {
            struct Visitor
            {
                std::string operator()(const TakeShot& v) const { return "shot " + v.mPath.generic_string(); }
                std::string operator()(const PressKey& v) const
                {
                    return (v.mPressed ? "press " : "release ") + v.mKey;
                }
                std::string operator()(const MoveMouse& v) const
                {
                    return "move " + std::to_string(v.mX) + " " + std::to_string(v.mY);
                }
                std::string operator()(const PressMouseButton& v) const
                {
                    return (v.mPressed ? "button down " : "button up ") + std::to_string(v.mButton);
                }
                std::string operator()(const EnterText& v) const { return "text " + v.mText; }
                std::string operator()(const RunConsoleCommand& v) const { return "console " + v.mCommand; }
                std::string operator()(const Quit&) const { return "quit"; }
            };
            return std::visit(Visitor{}, action);
        }

        std::vector<std::string> describe(const Script& script, std::uint64_t frame)
        {
            std::vector<std::string> result;
            for (const Action& action : script.getActions(frame))
                result.push_back(describe(action));
            return result;
        }

        using Strings = std::vector<std::string>;

        TEST(TestHarnessScriptTest, anEmptyScriptHasNothingToDo)
        {
            const Script script = parse("");
            EXPECT_TRUE(script.empty());
            EXPECT_EQ(script.getLastFrame(), 0u);
            EXPECT_TRUE(script.getActions(1).empty());
            EXPECT_FALSE(script.getStep().has_value());
        }

        TEST(TestHarnessScriptTest, skipsBlankLinesAndComments)
        {
            const Script script = parse("\n   \n# shot 1 a.png\n  # another\nquit 3\n");
            EXPECT_TRUE(script.getActions(1).empty());
            EXPECT_EQ(describe(script, 3), Strings{ "quit" });
        }

        TEST(TestHarnessScriptTest, readsWindowsLineEndings)
        {
            const Script script = parse("shot 2 out/a.png\r\nquit 3\r\n");
            EXPECT_EQ(describe(script, 2), Strings{ "shot out/a.png" });
            EXPECT_EQ(describe(script, 3), Strings{ "quit" });
        }

        TEST(TestHarnessScriptTest, takesAShotOnItsFrameOnly)
        {
            const Script script = parse("shot 40 shots/victor.png\n");
            EXPECT_TRUE(script.getActions(39).empty());
            EXPECT_EQ(describe(script, 40), Strings{ "shot shots/victor.png" });
            EXPECT_TRUE(script.getActions(41).empty());
            EXPECT_EQ(script.getLastFrame(), 40u);
        }

        TEST(TestHarnessScriptTest, keepsSpacesInAShotPath)
        {
            const Script script = parse("shot 1 my shots/the screen.png  \n");
            EXPECT_EQ(describe(script, 1), Strings{ "shot my shots/the screen.png" });
        }

        TEST(TestHarnessScriptTest, aFilmIsAShotEverySoManyFrames)
        {
            const Script script = parse("film 10 20 5 films/a\n");
            EXPECT_EQ(describe(script, 10), Strings{ "shot films/a/frame-000010.jpg" });
            EXPECT_TRUE(script.getActions(11).empty());
            EXPECT_EQ(describe(script, 15), Strings{ "shot films/a/frame-000015.jpg" });
            EXPECT_EQ(describe(script, 20), Strings{ "shot films/a/frame-000020.jpg" });
            EXPECT_TRUE(script.getActions(25).empty());
        }

        TEST(TestHarnessScriptTest, aFilmStopsAtItsLastFrameWhenTheStepDoesNotLandOnIt)
        {
            const Script script = parse("film 1 6 4 f\n");
            EXPECT_EQ(describe(script, 1), Strings{ "shot f/frame-000001.jpg" });
            EXPECT_EQ(describe(script, 5), Strings{ "shot f/frame-000005.jpg" });
            EXPECT_EQ(script.getLastFrame(), 5u);
        }

        TEST(TestHarnessScriptTest, holdsAKeyForTheFramesGivenAndReleasesItOnTheNext)
        {
            const Script script = parse("key 100 3 W\n");
            EXPECT_EQ(describe(script, 100), Strings{ "press W" });
            EXPECT_TRUE(script.getActions(101).empty());
            EXPECT_TRUE(script.getActions(102).empty());
            EXPECT_EQ(describe(script, 103), Strings{ "release W" });
        }

        TEST(TestHarnessScriptTest, aKeyHeldForNoFramesIsStillPressedForOne)
        {
            const Script script = parse("key 7 0 Escape\n");
            EXPECT_EQ(describe(script, 7), Strings{ "press Escape" });
            EXPECT_EQ(describe(script, 8), Strings{ "release Escape" });
        }

        TEST(TestHarnessScriptTest, keepsSpacesInAKeyName)
        {
            const Script script = parse("key 1 1 Left Shift\n");
            EXPECT_EQ(describe(script, 1), Strings{ "press Left Shift" });
        }

        TEST(TestHarnessScriptTest, movesTheMouseOnEveryFrameOfItsRange)
        {
            const Script script = parse("mouse 5 2 30 -4\n");
            EXPECT_EQ(describe(script, 5), Strings{ "move 30 -4" });
            EXPECT_EQ(describe(script, 6), Strings{ "move 30 -4" });
            EXPECT_TRUE(script.getActions(7).empty());
        }

        TEST(TestHarnessScriptTest, holdsTheMouseButtonsOfTheMaskOverTheRange)
        {
            const Script script = parse("mouse 5 2 0 0 5\n");
            EXPECT_EQ(describe(script, 5), (Strings{ "button down 0", "button down 2" }));
            EXPECT_TRUE(script.getActions(6).empty());
            EXPECT_EQ(describe(script, 7), (Strings{ "button up 0", "button up 2" }));
        }

        TEST(TestHarnessScriptTest, typedTextIsFollowedByReturn)
        {
            const Script script = parse("type 12 coc Goodsprings\n");
            EXPECT_EQ(describe(script, 12), Strings{ "text coc Goodsprings" });
            EXPECT_EQ(describe(script, 13), Strings{ "press Return" });
            EXPECT_EQ(describe(script, 14), Strings{ "release Return" });
        }

        TEST(TestHarnessScriptTest, aConsoleCommandIsTheRestOfTheLine)
        {
            const Script script = parse("console 3 player->SetPos X -71811\n");
            EXPECT_EQ(describe(script, 3), Strings{ "console player->SetPos X -71811" });
        }

        TEST(TestHarnessScriptTest, keepsTheOrderOfTheScriptWithinAFrame)
        {
            const Script script = parse("console 9 tcl\nshot 9 a.png\nquit 9\n");
            EXPECT_EQ(describe(script, 9), (Strings{ "console tcl", "shot a.png", "quit" }));
        }

        TEST(TestHarnessScriptTest, readsTheStepOfGameTimeAFrame)
        {
            const Script script = parse("step 0.01\nquit 5\n");
            ASSERT_TRUE(script.getStep().has_value());
            EXPECT_DOUBLE_EQ(*script.getStep(), 0.01);
        }

        void expectError(const std::string& text, const std::string& part)
        {
            try
            {
                parse(text);
                FAIL() << "no error for: " << text;
            }
            catch (const std::runtime_error& e)
            {
                EXPECT_NE(std::string(e.what()).find(part), std::string::npos) << e.what();
            }
        }

        TEST(TestHarnessScriptTest, refusesFramesBeyondWhatARunCanReach)
        {
            EXPECT_EQ(parse("quit 100000000\n").getLastFrame(), 100000000u);
            expectError("quit 100000001\n", "line 1");
            expectError("shot 18446744073709551615 a.png\n", "line 1");
            expectError("shot 18446744073709551616 a.png\n", "line 1");
            // What a command reaches after its own frame counts too.
            expectError("key 100000000 1 W\n", "line 1");
            expectError("key 5 18446744073709551615 W\n", "line 1");
            expectError("type 99999999 tm\n", "line 1");
            expectError("film 1 100000001 1 d\n", "line 1");
        }

        TEST(TestHarnessScriptTest, refusesAFilmOrAMotionOfMoreFramesThanItCouldHold)
        {
            EXPECT_EQ(parse("film 1 100000 1 d\n").getLastFrame(), 100000u);
            expectError("film 1 100001 1 d\n", "shots");
            // Far apart is fine as long as the shots are few.
            EXPECT_EQ(parse("film 1 90000001 1000 d\n").getLastFrame(), 90000001u);
            expectError("mouse 1 100001 1 0\n", "line 1");
            // A step that is longer than the film leaves its first frame, however long the step.
            const Script single = parse("film 5 5 18446744073709551615 d\n");
            EXPECT_EQ(describe(single, 5), Strings{ "shot d/frame-000005.jpg" });
            EXPECT_EQ(single.getLastFrame(), 5u);
            EXPECT_TRUE(single.getActions(4).empty());
            EXPECT_EQ(parse("film 100000000 100000000 18446744073709551615 d\n").getLastFrame(), 100000000u);
            EXPECT_EQ(parse("mouse 1 100000 1 0\n").getLastFrame(), 100000u);
        }

        TEST(TestHarnessScriptTest, namesTheLineItCannotRead)
        {
            expectError("quit 3\nfly 4\n", "line 2");
            expectError("quit 3\nfly 4\n", "fly");
        }

        TEST(TestHarnessScriptTest, refusesWhatItCannotDoRatherThanSkipIt)
        {
            expectError("shot 5\n", "line 1");
            expectError("shot five a.png\n", "line 1");
            expectError("shot 0 a.png\n", "frame");
            expectError("film 10 5 1 dir\n", "line 1");
            expectError("film 1 5 0 dir\n", "line 1");
            expectError("key 1 2\n", "line 1");
            expectError("mouse 1 2 3\n", "line 1");
            expectError("type 4\n", "line 1");
            expectError("console 4   \n", "line 1");
            expectError("quit\n", "line 1");
            expectError("step 0\n", "line 1");
            expectError("step -1\n", "line 1");
            expectError("step 0.1\nstep 0.2\n", "line 2");
        }
    }
}
