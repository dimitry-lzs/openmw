#include <gtest/gtest.h>

#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include <components/compiler/extensions0.hpp>
#include <components/compiler/falloutextensions.hpp>
#include <components/compiler/falloutfileparser.hpp>
#include <components/compiler/falloutfragment.hpp>
#include <components/compiler/fileparser.hpp>
#include <components/compiler/opcodes.hpp>

#include "testutils.hpp"

namespace
{
    // The compiler context an FNV script sees: editor ids resolve to references,
    // and a quest script's variables are readable through its name.
    class TestFalloutContext : public Compiler::Context
    {
    public:
        bool canDeclareLocals() const override { return true; }

        Compiler::Dialect getDialect() const override { return Compiler::Dialect::Fallout; }

        char getGlobalType(const std::string& name) const override
        {
            return Misc::StringUtils::ciEqual(name, "gameYear") ? 'l' : ' ';
        }

        std::pair<char, bool> getMemberType(const std::string& name, const ESM::RefId& id) const override
        {
            if (id == ESM::RefId::stringRefId("vfreeformgoodsprings")
                && Misc::StringUtils::ciEqual(name, "bAllowEnableTrudy"))
                return { 's', false };
            return { ' ', false };
        }

        bool isId(const ESM::RefId& name) const override
        {
            static const std::vector<std::string> ids
                = { "player", "trudyref", "gsjoecobbref", "sunnyref", "vfreeformgoodsprings" };
            for (const std::string& id : ids)
                if (name == ESM::RefId::stringRefId(id))
                    return true;
            return false;
        }

        void reportMissingFunction(std::string_view name) const override { mMissingFunctions.emplace_back(name); }

        const std::vector<std::string>& getMissingFunctions() const { return mMissingFunctions; }

        void clearMissingFunctions() const { mMissingFunctions.clear(); }

    private:
        mutable std::vector<std::string> mMissingFunctions;
    };

    // Records what the script asked the world to do, so a test can assert on the
    // call and not merely on the compile succeeding.
    struct CallLog
    {
        std::vector<std::string> mEnabled;
        std::vector<std::string> mDisabled;
        int mDeadAnswer = 0;

        /// Stands in for the store's editor-id index: a name in, a stable
        /// integer out, and back again so an assertion can name the target.
        int idOf(const std::string& name)
        {
            for (std::size_t i = 0; i < mNames.size(); ++i)
                if (mNames[i] == name)
                    return static_cast<int>(i) + 1;
            mNames.push_back(name);
            return static_cast<int>(mNames.size());
        }

        std::string nameOf(int id) const
        {
            if (id < 1 || static_cast<std::size_t>(id) > mNames.size())
                return "<unknown>";
            return mNames[id - 1];
        }

    private:
        std::vector<std::string> mNames;
    };

    class EnableOpcode : public Interpreter::Opcode0
    {
        CallLog& mLog;

    public:
        explicit EnableOpcode(CallLog& log)
            : mLog(log)
        {
        }

        void execute(Interpreter::Runtime& runtime) override { mLog.mEnabled.emplace_back("implicit"); }
    };

    // Every explicit call reaches its opcode the same way: the target is an
    // integer id on top of the stack, whether the source named it or held it
    // in a `ref` local. In the engine that integer is a FormId; here it is
    // whatever ReferenceValueOpcode below hands out, so a test can still say
    // which reference the script called.
    class ReferenceValueOpcode : public Interpreter::Opcode0
    {
        CallLog& mLog;

    public:
        explicit ReferenceValueOpcode(CallLog& log)
            : mLog(log)
        {
        }

        void execute(Interpreter::Runtime& runtime) override
        {
            const std::string name(runtime.getStringLiteral(runtime[0].mInteger));
            runtime.pop();
            runtime.push(mLog.idOf(name));
        }
    };

    class EnableExplicitOpcode : public Interpreter::Opcode0
    {
        CallLog& mLog;

    public:
        explicit EnableExplicitOpcode(CallLog& log)
            : mLog(log)
        {
        }

        void execute(Interpreter::Runtime& runtime) override
        {
            const int id = runtime[0].mInteger;
            runtime.pop();
            mLog.mEnabled.emplace_back(mLog.nameOf(id));
        }
    };

    class GetDeadExplicitOpcode : public Interpreter::Opcode0
    {
        CallLog& mLog;

    public:
        explicit GetDeadExplicitOpcode(CallLog& log)
            : mLog(log)
        {
        }

        void execute(Interpreter::Runtime& runtime) override
        {
            runtime.pop(); // the explicit reference
            runtime.push(mLog.mDeadAnswer);
        }
    };

    struct FalloutScriptTest : public ::testing::Test
    {
        FalloutScriptTest()
            : mParser(mErrorHandler, mContext)
        {
            Compiler::registerFalloutExtensions(mExtensions);
            mContext.setExtensions(&mExtensions);
        }

        std::optional<Compiler::FalloutScript> compile(const std::string& source, bool shouldFail = false)
        {
            mParser.reset();
            mErrorHandler.reset();
            mContext.clearMissingFunctions();
            std::istringstream input(source);
            Compiler::Scanner scanner(mErrorHandler, input, mContext.getExtensions());
            try
            {
                scanner.scan(mParser);
            }
            catch (const std::exception& e)
            {
                if (!shouldFail)
                {
                    logErrors();
                    ADD_FAILURE() << "compiling threw: " << e.what();
                }
                return {};
            }
            if (!mErrorHandler.isGood())
            {
                if (!shouldFail)
                    logErrors();
                return {};
            }
            return mParser.getScript();
        }

        void logErrors()
        {
            for (const auto& [error, loc] : mErrorHandler.getErrors())
                std::cout << error << " at line " << loc.mLine << " column " << loc.mColumn << " (" << loc.mLiteral
                          << ")\n";
        }

        const Compiler::FalloutBlock* findBlock(
            const Compiler::FalloutScript& script, Compiler::FalloutBlockType type) const
        {
            for (const Compiler::FalloutBlock& block : script.mBlocks)
                if (block.mType == type)
                    return &block;
            return nullptr;
        }

        template <typename T, typename... TArgs>
        void installOpcode(int code, TArgs&&... args)
        {
            mInterpreter.installSegment5<T>(code, std::forward<TArgs>(args)...);
        }

        void run(const Interpreter::Program& program, TestInterpreterContext& context)
        {
            mInterpreter.run(program, context);
        }

    protected:
        void SetUp() override { Interpreter::installOpcodes(mInterpreter); }

        TestErrorHandler mErrorHandler;
        TestFalloutContext mContext;
        Compiler::FalloutFileParser mParser;
        Compiler::Extensions mExtensions;
        Interpreter::Interpreter mInterpreter;
    };

    TEST_F(FalloutScriptTest, shouldReadTheScnHeaderAndOneBlock)
    {
        const auto script = compile(
            "scn GSSaloonExitTriggerScript\n"
            "\n"
            "begin OnTriggerEnter player\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        EXPECT_EQ(script->mName, "GSSaloonExitTriggerScript");
        ASSERT_EQ(script->mBlocks.size(), 1u);
        EXPECT_EQ(script->mBlocks[0].mType, Compiler::FalloutBlockType::OnTriggerEnter);
        EXPECT_EQ(script->mBlocks[0].mParameter, "player");
    }

    TEST_F(FalloutScriptTest, shouldAcceptScriptNameAsTheHeaderKeyword)
    {
        const auto script = compile(
            "ScriptName VMS30Script\n"
            "begin GameMode\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        EXPECT_EQ(script->mName, "VMS30Script");
    }

    TEST_F(FalloutScriptTest, shouldReadEveryBlockOfAScript)
    {
        const auto script = compile(
            "scn TestScript\n"
            "begin GameMode\n"
            "end\n"
            "begin OnActivate\n"
            "end\n"
            "begin OnDeath\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        ASSERT_EQ(script->mBlocks.size(), 3u);
        EXPECT_EQ(script->mBlocks[0].mType, Compiler::FalloutBlockType::GameMode);
        EXPECT_EQ(script->mBlocks[1].mType, Compiler::FalloutBlockType::OnActivate);
        EXPECT_EQ(script->mBlocks[2].mType, Compiler::FalloutBlockType::OnDeath);
    }

    TEST_F(FalloutScriptTest, shouldReadANumericBlockParameter)
    {
        const auto script = compile(
            "scn TestScript\n"
            "begin MenuMode 1013\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        ASSERT_EQ(script->mBlocks.size(), 1u);
        EXPECT_EQ(script->mBlocks[0].mType, Compiler::FalloutBlockType::MenuMode);
        EXPECT_EQ(script->mBlocks[0].mParameter, "1013");
    }

    TEST_F(FalloutScriptTest, shouldDeclareLocalsOfEveryFalloutType)
    {
        const auto script = compile(
            "scn TestScript\n"
            "short bDoOnce\n"
            "int iCount\n"
            "float fTimer\n"
            "ref rTarget\n"
            "begin GameMode\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        EXPECT_EQ(script->mLocals.getType("bdoonce"), 's');
        // int is Obscript's spelling of a long
        EXPECT_EQ(script->mLocals.getType("icount"), 'l');
        EXPECT_EQ(script->mLocals.getType("ftimer"), 'f');
        // a reference is stored as a long and remembered as a reference
        EXPECT_EQ(script->mLocals.getType("rtarget"), 'l');
        EXPECT_TRUE(script->mLocals.isReference("rtarget"));
        EXPECT_FALSE(script->mLocals.isReference("icount"));
    }

    TEST_F(FalloutScriptTest, shouldDeclareLocalsInsideABlockToo)
    {
        const auto script = compile(
            "scn TestScript\n"
            "begin GameMode\n"
            "short bDoOnce\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        EXPECT_EQ(script->mLocals.getType("bdoonce"), 's');
    }

    TEST_F(FalloutScriptTest, shouldRunAssignmentsAndConditions)
    {
        const auto script = compile(
            "scn TestScript\n"
            "short bDoOnce\n"
            "short iState\n"
            "begin GameMode\n"
            "\tif bDoOnce == 0\n"
            "\t\tset iState to 3\n"
            "\t\tset bDoOnce to 1\n"
            "\telseif bDoOnce == 1\n"
            "\t\tset iState to 9\n"
            "\telse\n"
            "\t\tset iState to 99\n"
            "\tendif\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::GameMode);
        ASSERT_NE(block, nullptr);

        TestInterpreterContext context;
        run(block->mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("istate")), 3);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("bdoonce")), 1);

        run(block->mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("istate")), 9);
    }

    TEST_F(FalloutScriptTest, shouldAcceptConditionsWithAndWithoutParentheses)
    {
        const auto script = compile(
            "scn TestScript\n"
            "short a\n"
            "begin GameMode\n"
            "\tif ( a == 0 ) && ( a != 1 )\n"
            "\t\tset a to 5\n"
            "\tendif\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::GameMode);
        ASSERT_NE(block, nullptr);

        TestInterpreterContext context;
        run(block->mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("a")), 5);
    }

    TEST_F(FalloutScriptTest, shouldCallAFunctionOnAReferenceNamedWithADot)
    {
        const auto script = compile(
            "scn GSSaloonExitTriggerScript\n"
            "begin OnTriggerEnter player\n"
            "\tTrudyRef.Enable\n"
            "\tGSJoeCobbRef.Enable\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::OnTriggerEnter);
        ASSERT_NE(block, nullptr);

        CallLog log;
        installOpcode<ReferenceValueOpcode>(Compiler::Fallout::opcodeReferenceValue, log);
        installOpcode<EnableExplicitOpcode>(Compiler::Fallout::opcodeEnableExplicit, log);
        TestInterpreterContext context;
        run(block->mProgram, context);

        ASSERT_EQ(log.mEnabled.size(), 2u);
        EXPECT_EQ(log.mEnabled[0], "trudyref");
        EXPECT_EQ(log.mEnabled[1], "gsjoecobbref");
    }

    TEST_F(FalloutScriptTest, shouldCallAFunctionOnTheScriptsOwnObject)
    {
        const auto script = compile(
            "scn TestScript\n"
            "begin OnActivate\n"
            "\tEnable\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::OnActivate);
        ASSERT_NE(block, nullptr);

        CallLog log;
        installOpcode<EnableOpcode>(Compiler::Fallout::opcodeEnable, log);
        TestInterpreterContext context;
        run(block->mProgram, context);

        ASSERT_EQ(log.mEnabled.size(), 1u);
        EXPECT_EQ(log.mEnabled[0], "implicit");
    }

    TEST_F(FalloutScriptTest, shouldCallAFunctionInsideACondition)
    {
        const auto script = compile(
            "scn TestScript\n"
            "short a\n"
            "begin GameMode\n"
            "\tif SunnyRef.GetDead == 1\n"
            "\t\tset a to 7\n"
            "\tendif\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::GameMode);
        ASSERT_NE(block, nullptr);

        CallLog log;
        log.mDeadAnswer = 1;
        installOpcode<ReferenceValueOpcode>(Compiler::Fallout::opcodeReferenceValue, log);
        installOpcode<GetDeadExplicitOpcode>(Compiler::Fallout::opcodeGetDeadExplicit, log);
        TestInterpreterContext context;
        run(block->mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("a")), 7);
    }

    TEST_F(FalloutScriptTest, shouldReadAVariableOfAnotherScriptThroughItsName)
    {
        const auto script = compile(
            "scn TestScript\n"
            "short a\n"
            "begin GameMode\n"
            "\tif VFreeformGoodsprings.bAllowEnableTrudy == 1\n"
            "\t\tset a to 4\n"
            "\tendif\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::GameMode);
        ASSERT_NE(block, nullptr);

        TestInterpreterContext context;
        context.setMemberShort(ESM::RefId::stringRefId("vfreeformgoodsprings"), "ballowenabletrudy", 1, false);
        run(block->mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("a")), 4);
    }

    TEST_F(FalloutScriptTest, shouldCallAFunctionThroughAReferenceLocal)
    {
        // 367 of the 2576 base-game scripts call a function this way
        const auto script = compile(
            "scn TestScript\n"
            "ref rTarget\n"
            "begin GameMode\n"
            "\tset rTarget to GetSelf\n"
            "\trTarget.Enable\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::GameMode);
        ASSERT_NE(block, nullptr);
        EXPECT_TRUE(script->mLocals.isReference("rtarget"));
    }

    TEST_F(FalloutScriptTest, shouldKeepGoingPastAFunctionItDoesNotKnow)
    {
        // The corpus needs this: the top 30 functions leave only a fifth of the
        // scripts calling nothing else, so a script must run what it can.
        const auto script = compile(
            "scn TestScript\n"
            "short a\n"
            "begin GameMode\n"
            "\tShowTutorialMenu MyMessage\n"
            "\tset a to 2\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        ASSERT_FALSE(mContext.getMissingFunctions().empty());
        EXPECT_EQ(mContext.getMissingFunctions().front(), "showtutorialmenu");

        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::GameMode);
        ASSERT_NE(block, nullptr);
        TestInterpreterContext context;
        run(block->mProgram, context);
        // the statement it could not compile did not stop the one after it
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("a")), 2);
    }

    TEST_F(FalloutScriptTest, shouldKeepGoingPastAnUnknownCallOnAReference)
    {
        const auto script = compile(
            "scn TestScript\n"
            "short a\n"
            "begin GameMode\n"
            "\tif Player.IsSpellTarget SomeItem >= 1\n"
            "\t\tset a to 3\n"
            "\tendif\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        ASSERT_FALSE(mContext.getMissingFunctions().empty());
        EXPECT_EQ(mContext.getMissingFunctions().front(), "isspelltarget");
    }

    TEST_F(FalloutScriptTest, shouldCallThroughAReferenceLocalInsideBrackets)
    {
        const auto script = compile(
            "scn TestScript\n"
            "ref rTarget\n"
            "short a\n"
            "begin GameMode\n"
            "\tif (rTarget != Player) && (rTarget.GetDead == 1)\n"
            "\t\tset a to 6\n"
            "\tendif\n"
            "end\n");

        EXPECT_TRUE(script.has_value());
    }

    TEST_F(FalloutScriptTest, shouldDeclareAReferenceInsideABlock)
    {
        // Nine base-game scripts declare a Ref inside their begin block, and
        // `ref` is not a word the scanner knows as a keyword
        const auto script = compile(
            "scn TestScript\n"
            "begin OnHit\n"
            "\tRef rTarget\n"
            "\tint iCount\n"
            "\trTarget.Enable\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        EXPECT_TRUE(script->mLocals.isReference("rtarget"));
        EXPECT_EQ(script->mLocals.getType("icount"), 'l');
    }

    TEST_F(FalloutScriptTest, shouldRunLogicalOperatorsOverBothSides)
    {
        const auto script = compile(
            "scn TestScript\n"
            "short a\n"
            "short b\n"
            "short andResult\n"
            "short orResult\n"
            "begin GameMode\n"
            "\tset andResult to a && b\n"
            "\tset orResult to a || b\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::GameMode);
        ASSERT_NE(block, nullptr);

        TestInterpreterContext context;
        // 2 and 0: true and false, and neither is 1
        context.setLocalShort(script->mLocals.getIndex("a"), 2);
        context.setLocalShort(script->mLocals.getIndex("b"), 0);
        run(block->mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("andresult")), 0);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("orresult")), 1);

        context.setLocalShort(script->mLocals.getIndex("b"), -3);
        run(block->mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("andresult")), 1);
    }

    TEST_F(FalloutScriptTest, shouldRunTheModuloOperator)
    {
        const auto script = compile(
            "scn TestScript\n"
            "short a\n"
            "short b\n"
            "begin GameMode\n"
            "\tset b to a % 5\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::GameMode);
        ASSERT_NE(block, nullptr);

        TestInterpreterContext context;
        context.setLocalShort(script->mLocals.getIndex("a"), 13);
        run(block->mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("b")), 3);
    }

    TEST_F(FalloutScriptTest, shouldTakeAReferenceAsAValue)
    {
        // `set rTarget to SomeREF` and `if rUser == Player`: the reference
        // stands for itself, which needs an opcode of its own
        const auto script = compile(
            "scn TestScript\n"
            "ref rTarget\n"
            "short a\n"
            "begin GameMode\n"
            "\tset rTarget to TrudyRef\n"
            "\tif rTarget == TrudyRef\n"
            "\t\tset a to 8\n"
            "\tendif\n"
            "end\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::GameMode);
        ASSERT_NE(block, nullptr);

        class ReferenceValue : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                // the id is the string literal the compiler pushed
                const auto id = runtime.getStringLiteral(runtime[0].mInteger);
                runtime[0].mInteger = static_cast<int>(std::hash<std::string_view>{}(id)&0x7fffffff);
            }
        };
        installOpcode<ReferenceValue>(Compiler::Fallout::opcodeReferenceValue);

        TestInterpreterContext context;
        run(block->mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("a")), 8);
    }

    TEST_F(FalloutScriptTest, shouldReadCarriageReturnsAndComments)
    {
        // The source in the ESM is CRLF throughout
        const auto script = compile(
            "scn TestScript\r\n"
            "short a\t; how many times\r\n"
            "\r\n"
            "begin GameMode\r\n"
            "\tset a to 1 ; once\r\n"
            "end\r\n");

        ASSERT_TRUE(script.has_value());
        const Compiler::FalloutBlock* block = findBlock(*script, Compiler::FalloutBlockType::GameMode);
        ASSERT_NE(block, nullptr);

        TestInterpreterContext context;
        run(block->mProgram, context);
        EXPECT_EQ(context.getLocalShort(script->mLocals.getIndex("a")), 1);
    }

    // The dialect changes live in parsers Morrowind shares, so each one is
    // asserted from the other side too. The 42 cases in testscripts.cpp are the
    // broad guard; these two name the specific behaviours that were touched.
    struct MorrowindDialectTest : public ::testing::Test
    {
        MorrowindDialectTest()
            : mParser(mErrorHandler, mContext)
        {
            Compiler::registerExtensions(mExtensions);
            mContext.setExtensions(&mExtensions);
        }

        bool compiles(const std::string& source)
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
                return false;
            }
            return mErrorHandler.isGood();
        }

    protected:
        TestErrorHandler mErrorHandler;
        TestCompilerContext mContext;
        Compiler::FileParser mParser;
        Compiler::Extensions mExtensions;
    };

    TEST_F(MorrowindDialectTest, shouldStillTreatADotAsAMemberVariable)
    {
        // In Morrowind `player.something` reads a member, and a member the
        // context does not know is an error -- not a call on the reference.
        EXPECT_FALSE(compiles("Begin test\nset player.nosuchvariable to 1\nEnd test\n"));
    }

    TEST_F(MorrowindDialectTest, shouldStillRejectLogicalOperators)
    {
        // Morrowind's language has no && or ||; the scanner now reads them, and
        // the expression parser must go on refusing them here.
        EXPECT_FALSE(compiles("Begin test\nshort a\nif ( a == 0 ) && ( a == 0 )\nendif\nEnd test\n"));
    }

    TEST_F(MorrowindDialectTest, shouldStillCompileAnOrdinaryScript)
    {
        EXPECT_TRUE(compiles("Begin test\nshort a\nif ( a == 0 )\n\tset a to 1\nendif\nEnd test\n"));
    }

    TEST_F(FalloutScriptTest, shouldReportAnUnknownBlockType)
    {
        const auto script = compile(
            "scn TestScript\n"
            "begin OnSomethingNobodyHasHeardOf\n"
            "end\n",
            true);

        EXPECT_FALSE(script.has_value());
    }

    // SetStage as the engine installs it, recording what the script asked for.
    struct StageLog
    {
        std::vector<std::pair<std::string, int>> mStages;
        int mStageAnswer = 0;
    };

    class SetStageOpcode : public Interpreter::Opcode0
    {
        StageLog& mLog;

    public:
        explicit SetStageOpcode(StageLog& log)
            : mLog(log)
        {
        }

        void execute(Interpreter::Runtime& runtime) override
        {
            const std::string quest(runtime.getStringLiteral(runtime[0].mInteger));
            runtime.pop();
            const int stage = runtime[0].mInteger;
            runtime.pop();
            mLog.mStages.emplace_back(quest, stage);
        }
    };

    class GetStageOpcode : public Interpreter::Opcode0
    {
        StageLog& mLog;

    public:
        explicit GetStageOpcode(StageLog& log)
            : mLog(log)
        {
        }

        void execute(Interpreter::Runtime& runtime) override
        {
            runtime.pop();
            runtime.push(mLog.mStageAnswer);
        }
    };

    struct FalloutFragmentTest : public FalloutScriptTest
    {
        std::optional<Compiler::FalloutFragment> compileFragment(const std::string& source)
        {
            mErrorHandler.reset();
            Compiler::FalloutFragment fragment;
            if (!Compiler::compileFalloutFragment(source, mErrorHandler, mContext, fragment) || !mErrorHandler.isGood())
            {
                logErrors();
                return {};
            }
            return fragment;
        }
    };

    TEST_F(FalloutFragmentTest, shouldCompileAStageResultScriptWithNoHeaderOrBlock)
    {
        // VMS57 stage 10 and the like: statements, comments, no scn, no begin.
        const auto fragment = compileFragment(
            "; Show objective to stop Tabitha\r\n"
            "SetStage VFreeformGoodsprings 10\r\n"
            "TrudyRef.Enable\r\n");

        ASSERT_TRUE(fragment.has_value());
        StageLog stages;
        CallLog log;
        installOpcode<SetStageOpcode>(Compiler::Fallout::opcodeSetStage, stages);
        installOpcode<ReferenceValueOpcode>(Compiler::Fallout::opcodeReferenceValue, log);
        installOpcode<EnableExplicitOpcode>(Compiler::Fallout::opcodeEnableExplicit, log);
        TestInterpreterContext context;
        run(fragment->mProgram, context);

        ASSERT_EQ(stages.mStages.size(), 1u);
        // The literal reaches the opcode in lower case; the store's name index ignores case.
        EXPECT_EQ(stages.mStages[0], std::make_pair(std::string("vfreeformgoodsprings"), 10));
        ASSERT_EQ(log.mEnabled.size(), 1u);
        EXPECT_EQ(log.mEnabled[0], "trudyref");
    }

    TEST_F(FalloutFragmentTest, shouldBranchOnAQuestFunction)
    {
        const auto fragment = compileFragment(
            "if GetStage VFreeformGoodsprings < 20\n"
            "  SetStage VFreeformGoodsprings 20\n"
            "endif");

        ASSERT_TRUE(fragment.has_value());
        StageLog stages;
        installOpcode<SetStageOpcode>(Compiler::Fallout::opcodeSetStage, stages);
        installOpcode<GetStageOpcode>(Compiler::Fallout::opcodeGetStage, stages);
        TestInterpreterContext context;

        stages.mStageAnswer = 10;
        run(fragment->mProgram, context);
        EXPECT_EQ(stages.mStages.size(), 1u);

        stages.mStageAnswer = 20;
        run(fragment->mProgram, context);
        EXPECT_EQ(stages.mStages.size(), 1u);
    }

    TEST_F(FalloutFragmentTest, shouldSetAQuestVariableThroughTheQuest)
    {
        const auto fragment = compileFragment("set VFreeformGoodsprings.bAllowEnableTrudy to 1\n");
        ASSERT_TRUE(fragment.has_value());
        EXPECT_FALSE(fragment->mProgram.mInstructions.empty());
    }

    TEST_F(FalloutFragmentTest, shouldCompileCommentsOnlyToNothing)
    {
        // 41 log entries in FalloutNV.esm hold only comments.
        const auto fragment = compileFragment("; Player has made it out of the Lucky 38\r\n");
        ASSERT_TRUE(fragment.has_value());
        EXPECT_TRUE(fragment->mProgram.mInstructions.empty());

        const auto emptyFragment = compileFragment("");
        ASSERT_TRUE(emptyFragment.has_value());
        EXPECT_TRUE(emptyFragment->mProgram.mInstructions.empty());
    }

    TEST_F(FalloutFragmentTest, shouldReportAnErrorInAFragment)
    {
        mErrorHandler.reset();
        Compiler::FalloutFragment fragment;
        const bool read
            = Compiler::compileFalloutFragment("set nosuchlocal to 1\nif\n", mErrorHandler, mContext, fragment);
        EXPECT_FALSE(read && mErrorHandler.isGood());
    }

    // ShowMessage's shape: the message's name, then its variables in order,
    // then the optional duration -- all optional arguments, so the opcode
    // gets their count and tells variables from duration by the text.
    struct ShowMessageCall
    {
        std::string mMessage;
        std::vector<float> mArguments;
        int mCalls = 0;
    };

    class ShowMessageOpcode : public Interpreter::Opcode1
    {
        ShowMessageCall& mCall;

    public:
        explicit ShowMessageOpcode(ShowMessageCall& call)
            : mCall(call)
        {
        }

        void execute(Interpreter::Runtime& runtime, unsigned int optional) override
        {
            mCall.mMessage = runtime.getStringLiteral(runtime[0].mInteger);
            runtime.pop();
            mCall.mArguments.clear();
            for (unsigned int i = 0; i < optional; ++i)
            {
                mCall.mArguments.push_back(runtime[0].mFloat);
                runtime.pop();
            }
            ++mCall.mCalls;
        }
    };

    TEST_F(FalloutScriptTest, shouldPassShowMessageItsVariablesAndDurationInOrder)
    {
        const auto script = compile(
            "scn TestScript\n"
            "short rank\n"
            "float skill\n"
            "begin GameMode\n"
            "\tset rank to 3\n"
            "\tset skill to 45\n"
            "\tShowMessage TrapLaserOnDisarmDetectMsg skill rank\n"
            "end\n"
            "begin OnActivate\n"
            "\tShowMessage VCG01CasualHardcoreMessage 1\n"
            "end\n"
            "begin OnLoad\n"
            "\tShowMessage VCG01ChooseSexMessage\n"
            "end\n");
        ASSERT_TRUE(script.has_value());
        EXPECT_TRUE(mContext.getMissingFunctions().empty());

        ShowMessageCall call;
        mInterpreter.installSegment3<ShowMessageOpcode>(Compiler::Fallout::opcodeShowMessage, call);
        TestInterpreterContext context;

        run(findBlock(*script, Compiler::FalloutBlockType::GameMode)->mProgram, context);
        EXPECT_EQ(call.mMessage, "traplaserondisarmdetectmsg");
        ASSERT_EQ(call.mArguments.size(), 2u);
        EXPECT_FLOAT_EQ(call.mArguments[0], 45.f);
        EXPECT_FLOAT_EQ(call.mArguments[1], 3.f);

        run(findBlock(*script, Compiler::FalloutBlockType::OnActivate)->mProgram, context);
        EXPECT_EQ(call.mMessage, "vcg01casualhardcoremessage");
        ASSERT_EQ(call.mArguments.size(), 1u);
        EXPECT_FLOAT_EQ(call.mArguments[0], 1.f);

        run(findBlock(*script, Compiler::FalloutBlockType::OnLoad)->mProgram, context);
        EXPECT_TRUE(call.mArguments.empty());
        EXPECT_EQ(call.mCalls, 3);
    }

    // The chargen calls' shapes: a fixed count, then the optional arguments
    // the opcode gets the number of; SexChange's sex is a name.
    struct ChargenCall
    {
        std::vector<std::string> mNames;
        std::vector<int> mIntegers;
        std::vector<unsigned int> mOptional;
    };

    template <bool name, bool fixed>
    class ChargenOpcode : public Interpreter::Opcode1
    {
        ChargenCall& mCall;

    public:
        explicit ChargenOpcode(ChargenCall& call)
            : mCall(call)
        {
        }

        void execute(Interpreter::Runtime& runtime, unsigned int optional) override
        {
            if constexpr (name)
            {
                mCall.mNames.emplace_back(runtime.getStringLiteral(runtime[0].mInteger));
                runtime.pop();
            }
            if constexpr (fixed)
            {
                mCall.mIntegers.push_back(runtime[0].mInteger);
                runtime.pop();
            }
            for (unsigned int i = 0; i < optional; ++i)
            {
                mCall.mIntegers.push_back(runtime[0].mInteger);
                runtime.pop();
            }
            mCall.mOptional.push_back(optional);
        }
    };

    class CountingOpcode : public Interpreter::Opcode0
    {
        int& mCount;

    public:
        explicit CountingOpcode(int& count)
            : mCount(count)
        {
        }

        void execute(Interpreter::Runtime&) override { ++mCount; }
    };

    class ChargenPointsOpcode : public Interpreter::Opcode0
    {
        ChargenCall& mCall;

    public:
        explicit ChargenPointsOpcode(ChargenCall& call)
            : mCall(call)
        {
        }

        void execute(Interpreter::Runtime& runtime) override
        {
            mCall.mIntegers.push_back(runtime[0].mInteger);
            runtime.pop();
        }
    };

    TEST_F(FalloutScriptTest, shouldCompileTheChargenCallsWithTheGamesArgumentForms)
    {
        const auto script = compile(
            "scn TestScript\n"
            "begin GameMode\n"
            "\tGetPlayerName;\n"
            "\tShowRaceMenu\n"
            "\tShowLoveTesterMenuParams 40;\n"
            "\tSetSPECIALPoints 40\n"
            "\tSetTagSkills 3 1;\n"
            "\tSetTagSkills 3\n"
            "\tShowTraitMenu\n"
            "\tsexChange female 1\n"
            "end\n");
        ASSERT_TRUE(script.has_value());
        EXPECT_TRUE(mContext.getMissingFunctions().empty());

        ChargenCall tester;
        ChargenCall tags;
        ChargenCall sex;
        mInterpreter.installSegment3<ChargenOpcode<false, false>>(Compiler::Fallout::opcodeShowLoveTesterMenu, tester);
        mInterpreter.installSegment3<ChargenOpcode<false, true>>(Compiler::Fallout::opcodeSetTagSkills, tags);
        mInterpreter.installSegment3<ChargenOpcode<true, false>>(Compiler::Fallout::opcodeSexChange, sex);
        int plain = 0;
        mInterpreter.installSegment5<CountingOpcode>(Compiler::Fallout::opcodeGetPlayerName, plain);
        mInterpreter.installSegment5<CountingOpcode>(Compiler::Fallout::opcodeShowRaceMenu, plain);
        mInterpreter.installSegment5<CountingOpcode>(Compiler::Fallout::opcodeShowTraitMenu, plain);
        ChargenCall special;
        mInterpreter.installSegment5<ChargenPointsOpcode>(Compiler::Fallout::opcodeSetSpecialPoints, special);
        TestInterpreterContext context;
        run(findBlock(*script, Compiler::FalloutBlockType::GameMode)->mProgram, context);

        EXPECT_EQ(plain, 3);
        EXPECT_EQ(tester.mIntegers, std::vector<int>{ 40 });
        EXPECT_EQ(special.mIntegers, std::vector<int>{ 40 });
        EXPECT_EQ(tags.mIntegers, (std::vector<int>{ 3, 1, 3 }));
        EXPECT_EQ(tags.mOptional, (std::vector<unsigned int>{ 1, 0 }));
        EXPECT_EQ(sex.mNames, std::vector<std::string>{ "female" });
        EXPECT_EQ(sex.mIntegers, std::vector<int>{ 1 });
    }
}
