#include "falloutchargenextensions.hpp"

#include <charconv>
#include <string>

#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/falloutchargen/menu.hpp>
#include <components/interpreter/context.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"

#include "falloutchargen.hpp"
#include "falloutinterpretercontext.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace
    {
        using Request = FalloutChargenRuntime::Request;

        FalloutInterpreterContext& context(Interpreter::Runtime& runtime)
        {
            return static_cast<FalloutInterpreterContext&>(runtime.getContext());
        }

        FalloutChargenRuntime& chargen(Interpreter::Runtime& runtime)
        {
            return context(runtime).getScripts().getChargen();
        }

        int popInteger(Interpreter::Runtime& runtime)
        {
            const int value = runtime[0].mInteger;
            runtime.pop();
            return value;
        }

        std::string popString(Interpreter::Runtime& runtime)
        {
            std::string value(runtime.getStringLiteral(runtime[0].mInteger));
            runtime.pop();
            return value;
        }

        /// A menu with no arguments.
        template <Request request>
        class OpShowMenu : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override { chargen(runtime).request(request); }
        };

        /// A menu with a number of points.
        template <Request request>
        class OpShowPointsMenu : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const int points = popInteger(runtime);
                // The original opens nothing for no points.
                if (points <= 0)
                {
                    Log(Debug::Warning) << "Fallout chargen: no menu for " << points << " points";
                    return;
                }
                chargen(runtime).request(request, points);
            }
        };

        /// ShowLoveTesterMenuParams [total]: 35 without it.
        class OpShowLoveTesterMenu : public Interpreter::Opcode1
        {
        public:
            void execute(Interpreter::Runtime& runtime, unsigned int optional) override
            {
                const int total = optional > 0 ? popInteger(runtime) : 0;
                chargen(runtime).request(Request::VigorTester, total);
            }
        };

        /// SetTagSkills <count> [show tagged]: the tags the player has show,
        /// picked, unless the second argument is given as something other
        /// than 1.
        class OpSetTagSkills : public Interpreter::Opcode1
        {
        public:
            void execute(Interpreter::Runtime& runtime, unsigned int optional) override
            {
                const int count = popInteger(runtime);
                const int show = optional > 0 ? popInteger(runtime) : 1;
                if (count <= 0)
                {
                    Log(Debug::Warning) << "Fallout chargen: no tag skill menu for " << count << " tags";
                    return;
                }
                chargen(runtime).request(Request::SetTags, count, show == 1);
            }
        };

        /// SexChange <male|female> [default face]; on the reference it runs
        /// on when that is a character, else on the player.
        template <bool explicitTarget>
        class OpSexChange : public Interpreter::Opcode1
        {
        public:
            void execute(Interpreter::Runtime& runtime, unsigned int optional) override
            {
                MWWorld::Ptr target;
                if constexpr (explicitTarget)
                    target = context(runtime).getExplicitTarget(popInteger(runtime));
                else
                    target = context(runtime).getTargetPtr();
                const std::string sexName = popString(runtime);
                const int defaultFace = optional > 0 ? popInteger(runtime) : 0;
                int sex = -1;
                if (Misc::StringUtils::ciEqual(sexName, "male"))
                    sex = 0;
                else if (Misc::StringUtils::ciEqual(sexName, "female"))
                    sex = 1;
                else
                    std::from_chars(sexName.data(), sexName.data() + sexName.size(), sex);
                chargen(runtime).sexChange(target, sex, defaultFace != 0);
            }
        };

        // The console runs in the Morrowind dialect: these reach the runtime
        // directly.
        FalloutChargenRuntime& consoleChargen()
        {
            return MWBase::Environment::get().getScriptManager()->getFalloutScripts().getChargen();
        }

        void report(Interpreter::Runtime& runtime, const std::string& message)
        {
            runtime.getContext().report(message);
            Log(Debug::Info) << message;
        }

        std::string state()
        {
            return consoleChargen().describe();
        }

        /// fnvchargen: the open menu, the queue, the player's race and sex.
        class OpDebugState : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override { report(runtime, "fnvchargen: " + state()); }
        };

        /// fnvchargenopen <menu> <n>: what the script call would ask for
        /// (name, race, tester, special, addspecial, tags, addtags, traits,
        /// levelup); 0 for a menu's default count.
        class OpDebugOpen : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string menu = popString(runtime);
                const int count = popInteger(runtime);
                static const std::pair<const char*, Request> sMenus[]
                    = { { "name", Request::Name }, { "race", Request::RaceSex }, { "tester", Request::VigorTester },
                          { "special", Request::SetSpecial }, { "addspecial", Request::AddSpecial },
                          { "tags", Request::SetTags }, { "addtags", Request::AddTags }, { "traits", Request::Traits },
                          { "levelup", Request::LevelUp } };
                for (const auto& [name, request] : sMenus)
                    if (Misc::StringUtils::ciEqual(menu, name))
                    {
                        consoleChargen().request(request, count, true);
                        report(runtime, "fnvchargenopen: " + menu + " requested");
                        return;
                    }
                report(runtime, "fnvchargenopen: no menu called " + menu);
            }
        };

        /// fnvchargentext "<text>": type into the name entry.
        class OpDebugText : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string text = popString(runtime);
                const bool done = consoleChargen().setText(text);
                report(runtime, "fnvchargentext '" + text + "': " + (done ? "typed" : "refused"));
            }
        };

        enum class RowAction
        {
            Select,
            Increase,
            Decrease,
        };

        /// fnvchargenselect / fnvchargenup / fnvchargendown "<row>": a row by
        /// its label (spaces may be left out) or its number.
        template <RowAction action>
        class OpDebugRow : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string row = popString(runtime);
                FalloutChargenRuntime& c = consoleChargen();
                bool done = false;
                const char* name = "fnvchargenselect";
                switch (action)
                {
                    case RowAction::Select:
                        done = c.select(row);
                        break;
                    case RowAction::Increase:
                        done = c.increase(row);
                        name = "fnvchargenup";
                        break;
                    case RowAction::Decrease:
                        done = c.decrease(row);
                        name = "fnvchargendown";
                        break;
                }
                report(runtime, std::string(name) + " " + row + ": " + (done ? "done" : "refused"));
            }
        };

        /// fnvchargenset "<row>" <value>: raise or lower it to that value.
        class OpDebugSet : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string row = popString(runtime);
                const int value = popInteger(runtime);
                const bool done = consoleChargen().setValue(row, value);
                report(runtime,
                    "fnvchargenset " + row + " " + std::to_string(value) + ": "
                        + (done ? "done" : "stopped short (the menu refused)"));
            }
        };

        /// fnvchargenwhen <menu id> "<console command>": run the command once
        /// that menu is open (and has been for a frame).
        class OpDebugWhen : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const int menu = popInteger(runtime);
                const std::string command = popString(runtime);
                consoleChargen().addPlan(menu, command);
                report(runtime, "fnvchargenwhen " + std::to_string(menu) + ": '" + command + "' planned");
            }
        };

        template <FalloutChargen::ButtonAction action>
        class OpDebugButton : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const bool done = consoleChargen().press(action);
                static const char* const sNames[] = { "confirm", "reset", "back", "cancel" };
                report(runtime,
                    std::string("fnvchargen") + sNames[static_cast<int>(action)] + ": "
                        + (done ? "done" : "refused (no menu open, or the menu does not allow it now)"));
            }
        };
    }

    void installFalloutChargenOpcodes(Interpreter::Interpreter& interpreter)
    {
        namespace Codes = Compiler::Fallout;
        interpreter.installSegment5<OpShowMenu<Request::Name>>(Codes::opcodeGetPlayerName);
        interpreter.installSegment5<OpShowMenu<Request::RaceSex>>(Codes::opcodeShowRaceMenu);
        interpreter.installSegment5<OpShowMenu<Request::Traits>>(Codes::opcodeShowTraitMenu);
        interpreter.installSegment5<OpShowPointsMenu<Request::SetSpecial>>(Codes::opcodeSetSpecialPoints);
        interpreter.installSegment5<OpShowPointsMenu<Request::AddSpecial>>(Codes::opcodeAddSpecialPoints);
        interpreter.installSegment5<OpShowPointsMenu<Request::AddTags>>(Codes::opcodeAddTagSkills);
        interpreter.installSegment3<OpShowLoveTesterMenu>(Codes::opcodeShowLoveTesterMenu);
        interpreter.installSegment3<OpSetTagSkills>(Codes::opcodeSetTagSkills);
        interpreter.installSegment3<OpSexChange<false>>(Codes::opcodeSexChange);
        interpreter.installSegment3<OpSexChange<true>>(Codes::opcodeSexChangeExplicit);
    }

    void installFalloutChargenDebugOpcodes(Interpreter::Interpreter& interpreter)
    {
        namespace Codes = Compiler::FalloutDebug;
        using B = FalloutChargen::ButtonAction;
        interpreter.installSegment5<OpDebugState>(Codes::opcodeChargenState);
        interpreter.installSegment5<OpDebugOpen>(Codes::opcodeChargenOpen);
        interpreter.installSegment5<OpDebugText>(Codes::opcodeChargenText);
        interpreter.installSegment5<OpDebugRow<RowAction::Select>>(Codes::opcodeChargenSelect);
        interpreter.installSegment5<OpDebugRow<RowAction::Increase>>(Codes::opcodeChargenIncrease);
        interpreter.installSegment5<OpDebugRow<RowAction::Decrease>>(Codes::opcodeChargenDecrease);
        interpreter.installSegment5<OpDebugSet>(Codes::opcodeChargenSet);
        interpreter.installSegment5<OpDebugWhen>(Codes::opcodeChargenWhen);
        interpreter.installSegment5<OpDebugButton<B::Confirm>>(Codes::opcodeChargenConfirm);
        interpreter.installSegment5<OpDebugButton<B::Back>>(Codes::opcodeChargenBack);
        interpreter.installSegment5<OpDebugButton<B::Reset>>(Codes::opcodeChargenReset);
        interpreter.installSegment5<OpDebugButton<B::Cancel>>(Codes::opcodeChargenCancel);
    }
}
