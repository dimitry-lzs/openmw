#include <gtest/gtest.h>

#include <components/compiler/locals.hpp>

#include "apps/openmw/mwscript/falloutscripts.hpp"

namespace MWScript
{
    namespace
    {
        // A script instance's values are read back by *name*, not by index:
        // the compiler and the file disagree about whether an integer local is
        // a short or a long, and only the name is common to both.
        Compiler::Locals declarations()
        {
            Compiler::Locals locals;
            locals.declare('s', "bdoonce");
            locals.declare('l', "icount");
            locals.declare('f', "ftimer");
            locals.declareReference("rtarget");
            return locals;
        }

        TEST(FalloutLocalsTest, shouldSizeItselfFromTheDeclarations)
        {
            FalloutLocals locals;
            locals.configure(declarations());

            EXPECT_EQ(locals.mShorts.size(), 1u);
            // A `ref` local is stored as a long, so there are two of those
            EXPECT_EQ(locals.mLongs.size(), 2u);
            EXPECT_EQ(locals.mFloats.size(), 1u);
        }

        TEST(FalloutLocalsTest, shouldStartEveryLocalAtZero)
        {
            FalloutLocals locals;
            locals.configure(declarations());

            const Compiler::Locals names = declarations();
            EXPECT_EQ(locals.get(names, "bdoonce"), 0.0);
            EXPECT_EQ(locals.get(names, "icount"), 0.0);
            EXPECT_EQ(locals.get(names, "ftimer"), 0.0);
            EXPECT_EQ(locals.get(names, "rtarget"), 0.0);
        }

        TEST(FalloutLocalsTest, shouldReadBackWhatItWrote)
        {
            FalloutLocals locals;
            const Compiler::Locals names = declarations();
            locals.configure(names);

            EXPECT_TRUE(locals.set(names, "bdoonce", 1));
            EXPECT_TRUE(locals.set(names, "icount", 40000));
            EXPECT_TRUE(locals.set(names, "ftimer", 2.5));

            EXPECT_EQ(locals.get(names, "bdoonce"), 1.0);
            EXPECT_EQ(locals.get(names, "icount"), 40000.0);
            EXPECT_EQ(locals.get(names, "ftimer"), 2.5);
        }

        TEST(FalloutLocalsTest, shouldHoldAFormIdInAReferenceLocal)
        {
            FalloutLocals locals;
            const Compiler::Locals names = declarations();
            locals.configure(names);

            // TrudyRef, in the 32-bit form the game's own scripts pass about
            EXPECT_TRUE(locals.set(names, "rtarget", 0x00104c6d));
            EXPECT_EQ(locals.get(names, "rtarget"), static_cast<double>(0x00104c6d));
        }

        TEST(FalloutLocalsTest, shouldNotInventALocalItWasNotGiven)
        {
            FalloutLocals locals;
            const Compiler::Locals names = declarations();
            locals.configure(names);

            EXPECT_FALSE(locals.set(names, "nosuchvariable", 7));
            EXPECT_EQ(locals.get(names, "nosuchvariable"), 0.0);
        }

        TEST(FalloutLocalsTest, shouldMatchNamesWhateverTheirCase)
        {
            FalloutLocals locals;
            const Compiler::Locals names = declarations();
            locals.configure(names);

            // Script source spells its own variables however the author typed
            // them, and the same script is inconsistent with itself.
            EXPECT_TRUE(locals.set(names, "bDoOnce", 1));
            EXPECT_EQ(locals.get(names, "BDOONCE"), 1.0);
        }

        TEST(FalloutLocalsTest, shouldSurviveDeclarationsItWasNotConfiguredFor)
        {
            // A script whose source failed to compile has no declarations to
            // size the storage from; reading one must answer zero rather than
            // running off the end of the vector.
            FalloutLocals locals;
            const Compiler::Locals names = declarations();

            EXPECT_EQ(locals.get(names, "icount"), 0.0);
            EXPECT_FALSE(locals.set(names, "icount", 3));
        }
    }
}
