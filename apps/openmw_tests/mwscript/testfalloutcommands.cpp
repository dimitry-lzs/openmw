#include <gtest/gtest.h>

#include <cmath>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <components/compiler/extensions0.hpp>
#include <components/compiler/falloutextensions.hpp>
#include <components/compiler/falloutfileparser.hpp>
#include <components/compiler/falloutfragment.hpp>
#include <components/compiler/fileparser.hpp>
#include <components/compiler/opcodes.hpp>
#include <components/esm/formid.hpp>

#include "apps/openmw/mwscript/falloutcommands.hpp"

#include "testutils.hpp"

namespace
{
    // The compiler gaps of the world-commands target: what the game's compiler
    // reads that ours did not, each from a script or INFO result the corpus
    // test could not read.
    class CommandsTestContext : public Compiler::Context
    {
    public:
        bool canDeclareLocals() const override { return true; }

        Compiler::Dialect getDialect() const override { return Compiler::Dialect::Fallout; }

        char getGlobalType(const std::string& name) const override { return ' '; }

        std::pair<char, bool> getMemberType(const std::string& name, const ESM::RefId& id) const override
        {
            if (id == ESM::RefId::stringRefId("repconhqfreeform")
                && (name == "1stflooralarm" || name == "2ndfloordetect"))
                return { 's', false };
            if (id == ESM::RefId::stringRefId("vfreeformsshq") && name == "temptotal")
                return { 'f', false };
            return { ' ', false };
        }

        bool isId(const ESM::RefId& name) const override
        {
            return name == ESM::RefId::stringRefId("repconhqfreeform")
                || name == ESM::RefId::stringRefId("vfreeformsshq") || name == ESM::RefId::stringRefId("player");
        }
    };

    /// Records that the script reached the stop the compiler put in.
    class ExpressionErrorOpcode : public Interpreter::Opcode0
    {
        int& mStops;

    public:
        explicit ExpressionErrorOpcode(int& stops)
            : mStops(stops)
        {
        }

        void execute(Interpreter::Runtime& runtime) override
        {
            ++mStops;
            runtime.setPC(-1);
        }
    };

    class ConstantOpcode : public Interpreter::Opcode0
    {
        int mValue;

    public:
        explicit ConstantOpcode(int value)
            : mValue(value)
        {
        }

        void execute(Interpreter::Runtime& runtime) override
        {
            runtime.pop(); // the quest name
            runtime.push(mValue);
        }
    };

    class AbsOpcode : public Interpreter::Opcode0
    {
    public:
        void execute(Interpreter::Runtime& runtime) override
        {
            const float value = runtime[0].mFloat;
            runtime[0].mFloat = std::fabs(value);
        }
    };

    struct FalloutCommandsDialectTest : public ::testing::Test
    {
        FalloutCommandsDialectTest()
            : mParser(mErrorHandler, mContext)
        {
            Compiler::registerFalloutExtensions(mExtensions);
            mContext.setExtensions(&mExtensions);
            Interpreter::installOpcodes(mInterpreter);
        }

        std::optional<Compiler::FalloutScript> compile(const std::string& source)
        {
            mParser.reset();
            mErrorHandler.reset();
            std::istringstream input(source);
            Compiler::Scanner scanner(mErrorHandler, input, mContext.getExtensions());
            try
            {
                scanner.scan(mParser);
            }
            catch (const std::exception&)
            {
                return {};
            }
            if (!mErrorHandler.isGood())
                return {};
            return mParser.getScript();
        }

        const Compiler::FalloutBlock& gameMode(const Compiler::FalloutScript& script) const
        {
            for (const Compiler::FalloutBlock& block : script.mBlocks)
                if (block.mType == Compiler::FalloutBlockType::GameMode)
                    return block;
            throw std::runtime_error("no GameMode block");
        }

        TestErrorHandler mErrorHandler;
        CommandsTestContext mContext;
        Compiler::FalloutFileParser mParser;
        Compiler::Extensions mExtensions;
        Interpreter::Interpreter mInterpreter;
    };

    TEST_F(FalloutCommandsDialectTest, shouldReadAMemberWhoseNameStartsWithADigit)
    {
        // RepconHQFreeformScript, KlaxonLightScriptRepcon, REPCONHQRobotScript
        const auto script = compile(
            "scn KlaxonLightScriptRepcon\n"
            "short Alarm1stFloor\n"
            "begin GameMode\n"
            "\tset Alarm1stFloor to RepconHQFreeform.1stFloorAlarm\n"
            "\tset RepconHQFreeform.2ndFloorDetect to 2\n"
            "end\n");
        ASSERT_TRUE(script.has_value());

        TestInterpreterContext context;
        context.setMemberShort(ESM::RefId::stringRefId("repconhqfreeform"), "1stflooralarm", 3, false);
        mInterpreter.run(gameMode(*script).mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("alarm1stfloor")), 3);
        EXPECT_EQ(context.getMemberShort(ESM::RefId::stringRefId("repconhqfreeform"), "2ndfloordetect", false), 2);
    }

    TEST_F(FalloutCommandsDialectTest, shouldStillReadAFloatThatStartsWithADot)
    {
        const auto script = compile(
            "scn Test\n"
            "float f\n"
            "begin GameMode\n"
            "\tset f to .5 + .25\n"
            "end\n");
        ASSERT_TRUE(script.has_value());
        TestInterpreterContext context;
        mInterpreter.run(gameMode(*script).mProgram, context);
        EXPECT_FLOAT_EQ(context.getLocalFloat(script->mLocals.getIndex("f")), 0.75f);
    }

    TEST_F(FalloutCommandsDialectTest, shouldIgnoreTextAfterADeclaredName)
    {
        // HD00LabScript: the GECK reads one word after the type.
        const auto script = compile(
            "scn HD00LabScript\n"
            "short HDLab0\t\t\t1= The laboratory is now \"brewing\" a drug\n"
            "float HDLabTime0\t\tx.x= Float for how much time has passed\n"
            "begin GameMode\n"
            "\tset HDLab0 to 1\n"
            "end\n");
        ASSERT_TRUE(script.has_value());
        EXPECT_EQ(script->mLocals.getType("hdlab0"), 's');
        EXPECT_EQ(script->mLocals.getType("hdlabtime0"), 'f');
    }

    TEST_F(FalloutCommandsDialectTest, shouldStopTheScriptAtAnExpressionWithAnOperandLeftOver)
    {
        // INFO 0x1588e5: GetStage takes one argument, the 110 is an operand of
        // its own, and the game stops the script on the line.
        const auto script = compile(
            "scn Test\n"
            "short a\n"
            "short b\n"
            "begin GameMode\n"
            "\tset a to 1\n"
            "\tIf (getstage VMQYesMan01a 110 != 1)\n"
            "\t\tset b to 1\n"
            "\tendif\n"
            "\tset b to 2\n"
            "end\n");
        ASSERT_TRUE(script.has_value());

        int stops = 0;
        mInterpreter.installSegment5<ExpressionErrorOpcode>(Compiler::Fallout::opcodeExpressionError, stops);
        mInterpreter.installSegment5<ConstantOpcode>(Compiler::Fallout::opcodeGetStage, 0);
        TestInterpreterContext context;
        mInterpreter.run(gameMode(*script).mProgram, context);
        EXPECT_EQ(stops, 1);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("a")), 1);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("b")), 0);
    }

    TEST_F(FalloutCommandsDialectTest, shouldStillPassANumberAsTheNextArgument)
    {
        // An argument's next number is the next argument, not a stray operand.
        const auto script = compile(
            "scn Test\n"
            "begin GameMode\n"
            "\tSetStage VMQYesMan01a 110\n"
            "end\n");
        ASSERT_TRUE(script.has_value());
        EXPECT_TRUE(mErrorHandler.isGood());
    }

    TEST_F(FalloutCommandsDialectTest, shouldTakeAMemberAsTheArgumentOfAbs)
    {
        // Twenty INFO results of VFreeformSSHQ (Caravan at the Tops).
        const auto script = compile(
            "scn Test\n"
            "float d\n"
            "begin GameMode\n"
            "\tset d to abs VFreeformSSHQ.TempTotal\n"
            "end\n");
        ASSERT_TRUE(script.has_value());
        mInterpreter.installSegment5<AbsOpcode>(Compiler::Fallout::opcodeAbs);
        TestInterpreterContext context;
        context.setMemberFloat(ESM::RefId::stringRefId("vfreeformsshq"), "temptotal", -4.f, false);
        mInterpreter.run(gameMode(*script).mProgram, context);
        EXPECT_FLOAT_EQ(context.getLocalFloat(script->mLocals.getIndex("d")), 4.f);
    }

    TEST_F(FalloutCommandsDialectTest, shouldSkipAMemberArgumentOfAnUnknownCall)
    {
        const auto script = compile(
            "scn Test\n"
            "short a\n"
            "begin GameMode\n"
            "\tif SomeCallNobodyKnows VFreeformSSHQ.TempTotal == 0\n"
            "\t\tset a to 1\n"
            "\tendif\n"
            "end\n");
        ASSERT_TRUE(script.has_value());
        TestInterpreterContext context;
        mInterpreter.run(gameMode(*script).mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("a")), 1);
    }

    TEST_F(FalloutCommandsDialectTest, shouldCompileTheCommandsWithTheirArgumentForms)
    {
        // One line of each form the census finds.
        const auto script = compile(
            "scn Test\n"
            "ref rPlaced\n"
            "short s\n"
            "float f\n"
            "begin GameMode\n"
            "\tDisablePlayerControls 1 1 1 1 0 0 1\n"
            "\tEnablePlayerControls\n"
            "\tset s to GetPlayerControlsDisabled 0 0 0 0 1\n"
            "\tplayer.SetDestroyed 1\n"
            "\tset s to GetDestroyed\n"
            "\tset rPlaced to PlaceAtMe VSpawnScavTier0Raven 1\n"
            "\tPlaceAtMe NellisArtilleryExplosion\n"
            "\tPlaceAtMe Something 2 128 1\n"
            "\tRemoveMe\n"
            "\tMoveToMarkerWithFade SomeMarker\n"
            "\tSetOpenState 1\n"
            "\tset s to GetOpenState\n"
            "\tplaygroup forward 1\n"
            "\tif isanimplaying == 0 && IsAnimPlaying Left == 0\n"
            "\tendif\n"
            "\tplayer.PlayIdle VCG01DocGiveMirror\n"
            "\tPlaySound UIWildWasteland\n"
            "\tPlaySound3D WPNMineTick\n"
            "\tSetPlayerTeammate 1\n"
            "\tset s to GetPlayerTeammate + GetPlayerTeammateCount\n"
            "\tSetUnconscious 1\n"
            "\tset s to GetUnconscious\n"
            "\tSetGhost 1\n"
            "\tset s to GetIsGhost\n"
            "\tset s to GetIsID Player\n"
            "\tset f to GetGS fAIMinGreetingDistance\n"
            "\tShowMap NiptonMapMarker\n"
            "\tEnableFastTravel 0 0 1\n"
            "\tSwapTexture OnScreenSlideRef \"##gs01:0\" \"interface\\endgame\\endscrn_ar01\"\n"
            "end\n");
        ASSERT_TRUE(script.has_value());
    }

    TEST(FalloutCommandsMorrowindTest, shouldStillRejectANumberAfterADeclaredName)
    {
        TestErrorHandler errorHandler;
        TestCompilerContext context;
        Compiler::Extensions extensions;
        Compiler::registerExtensions(extensions);
        context.setExtensions(&extensions);
        Compiler::FileParser parser(errorHandler, context);
        std::istringstream input("Begin t\nshort a 1\nEnd t\n");
        Compiler::Scanner scanner(errorHandler, input, context.getExtensions());
        try
        {
            scanner.scan(parser);
        }
        catch (const std::exception&)
        {
        }
        EXPECT_FALSE(errorHandler.isGood());
    }

    using namespace MWScript::FalloutCommandRules;

    TEST(FalloutCommandRulesTest, disableDefaultsToMovementPipBoyAndFighting)
    {
        EXPECT_EQ(controlMask({}, true), Control_Movement | Control_PipBoy | Control_Fighting);
        EXPECT_EQ(controlMask({}, false), 0x7f);
        EXPECT_EQ(controlMask({ 0, 1 }, true), Control_PipBoy | Control_Fighting);
    }

    TEST(FalloutCommandRulesTest, theOpeningLeavesOnlyLookingThenMovementAndLooking)
    {
        // VCG01 stage 0: EnablePlayerControls 0 0 0 0 1, then
        // DisablePlayerControls 1 1 1 1 0 0 1.
        std::uint8_t disabled = 0;
        disabled = applyControls(disabled, controlMask({ 0, 0, 0, 0, 1 }, false), false);
        disabled = applyControls(disabled, controlMask({ 1, 1, 1, 1, 0, 0, 1 }, true), true);
        EXPECT_EQ(disabled, Control_Movement | Control_PipBoy | Control_Fighting | Control_POV | Control_Sneaking);
        EXPECT_FALSE(anyDisabled(disabled, Control_Looking));
        EXPECT_FALSE(anyDisabled(disabled, Control_RolloverText));

        // Stage 55: DisablePlayerControls 0 1 1 0 0 0 1, EnablePlayerControls 1 0 0 1 1 1 0.
        disabled = applyControls(disabled, controlMask({ 0, 1, 1, 0, 0, 0, 1 }, true), true);
        disabled = applyControls(disabled, controlMask({ 1, 0, 0, 1, 1, 1, 0 }, false), false);
        EXPECT_EQ(disabled, Control_PipBoy | Control_Fighting | Control_Sneaking);
        EXPECT_FALSE(anyDisabled(disabled, Control_Movement | Control_Looking | Control_POV));
    }

    TEST(FalloutCommandRulesTest, keepsSevenBitsUnlessAllAreSet)
    {
        EXPECT_EQ(applyControls(0, 0xff, true), 0xff);
        EXPECT_EQ(applyControls(0, 0x80 | Control_Movement, true), Control_Movement);
        EXPECT_EQ(applyControls(0xff, Control_Movement, false), 0x7e);
    }

    TEST(FalloutCommandRulesTest, setOpenStateActsOnlyAcrossTheState)
    {
        EXPECT_TRUE(setOpenStateActs(OpenState::Closed, true));
        EXPECT_TRUE(setOpenStateActs(OpenState::Closing, true));
        EXPECT_FALSE(setOpenStateActs(OpenState::Open, true));
        EXPECT_FALSE(setOpenStateActs(OpenState::Opening, true));
        EXPECT_TRUE(setOpenStateActs(OpenState::Open, false));
        EXPECT_TRUE(setOpenStateActs(OpenState::Opening, false));
        EXPECT_FALSE(setOpenStateActs(OpenState::Closed, false));
        EXPECT_FALSE(setOpenStateActs(OpenState::Closing, false));
    }

    TEST(FalloutCommandRulesTest, placesAtADistanceAlongTheFourDirections)
    {
        const auto near = [](const osg::Vec3f& a, const osg::Vec3f& b) { return (a - b).length() < 1e-3f; };
        EXPECT_TRUE(near(placeOffset(0.f, 100, 0), { 0, 100, 0 }));
        EXPECT_TRUE(near(placeOffset(0.f, 100, 1), { 0, -100, 0 }));
        EXPECT_TRUE(near(placeOffset(0.f, 100, 2), { -100, 0, 0 }));
        EXPECT_TRUE(near(placeOffset(0.f, 100, 3), { 100, 0, 0 }));
        EXPECT_TRUE(near(placeOffset(static_cast<float>(M_PI / 2), 100, 0), { 100, 0, 0 }));
        EXPECT_TRUE(near(placeOffset(1.f, 0, 3), { 0, 0, 0 }));
    }

    TEST(FalloutCommandRulesTest, placesSeveralOnARingOfNineSpots)
    {
        const osg::Vec3f centre(10, 20, 30);
        EXPECT_EQ(placeSpot(centre, 0, 3), centre);
        for (int i = 1; i < 9; ++i)
        {
            const osg::Vec3f spot = placeSpot(centre, i, 3);
            EXPECT_NEAR((spot - centre).length(), 100.f, 1e-3f);
            EXPECT_FLOAT_EQ(spot.z(), 30.f);
        }
        EXPECT_EQ(placeSpot(centre, 9, 3), centre);
        EXPECT_NEAR(placeSpot(centre, 1, 0).x(), 110.f, 1e-3f);
    }

    TEST(FalloutCommandRulesTest, aCreatedReferenceIdReadsBackAsTheEngineCounter)
    {
        const std::uint32_t id = MWScript::FalloutCommandRuntime::createdReferenceId(ESM::RefNum{ 0x1234, -1 });
        EXPECT_EQ(id, 0xff001234u);
        const ESM::FormId back = ESM::FormId::fromUint32(id);
        EXPECT_EQ(back.mContentFile, 0xff);
        EXPECT_EQ(back.mIndex, 0x1234u);
    }

    TEST(FalloutCommandRulesTest, describesEveryControl)
    {
        EXPECT_EQ(describeControls(Control_Movement | Control_Sneaking),
            "movement=off pipboy=on fighting=on pov=on looking=on rollover=on sneaking=off");
    }
}
