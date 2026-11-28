#include "falloutpackageextensions.hpp"

#include <string>

#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/interpreter/context.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"

#include "../mwworld/esmstore.hpp"

#include "falloutconditionspackages.hpp"
#include "falloutinterpretercontext.hpp"
#include "falloutpackages.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace
    {
        FalloutInterpreterContext& context(Interpreter::Runtime& runtime)
        {
            return static_cast<FalloutInterpreterContext&>(runtime.getContext());
        }

        FalloutScripts& scriptsOf(Interpreter::Runtime& runtime)
        {
            return context(runtime).getScripts();
        }

        struct ExplicitTarget
        {
            MWWorld::Ptr operator()(Interpreter::Runtime& runtime) const
            {
                const int formId = runtime[0].mInteger;
                runtime.pop();
                return context(runtime).getExplicitTarget(formId);
            }
        };

        struct ImplicitTarget
        {
            MWWorld::Ptr operator()(Interpreter::Runtime& runtime) const { return context(runtime).getTargetPtr(); }
        };

        std::string popString(Interpreter::Runtime& runtime)
        {
            std::string value(runtime.getStringLiteral(runtime[0].mInteger));
            runtime.pop();
            return value;
        }

        ESM::RefId popNamedRecord(Interpreter::Runtime& runtime)
        {
            return scriptsOf(runtime).resolveName(popString(runtime));
        }

        MWWorld::Ptr popNamedReference(Interpreter::Runtime& runtime)
        {
            FalloutScripts& scripts = scriptsOf(runtime);
            return scripts.findReference(scripts.resolveName(popString(runtime)));
        }

        void dropOptional(Interpreter::Runtime& runtime, unsigned int count)
        {
            for (unsigned int i = 0; i < count; ++i)
                runtime.pop();
        }

        /// EvaluatePackage / evp [package]: Script::EvaluatePackageFunction
        /// reads no argument; the few sources that name one are ignored.
        template <class Target>
        class OpEvaluatePackage : public Interpreter::Opcode1
        {
        public:
            void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                dropOptional(runtime, arg0);
                if (!actor.isEmpty())
                    scriptsOf(runtime).getPackages().evaluatePackage(actor, false);
            }
        };

        template <class Target>
        class OpResetAI : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                if (!actor.isEmpty())
                    scriptsOf(runtime).getPackages().evaluatePackage(actor, true);
            }
        };

        template <class Target>
        class OpAddScriptPackage : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                const ESM::RefId id = popNamedRecord(runtime);
                FalloutScripts& scripts = scriptsOf(runtime);
                const ESM4::AIPackage* package = scripts.getStore().get<ESM4::AIPackage>().search(id);
                if (package == nullptr)
                {
                    Log(Debug::Warning) << "Fallout AddScriptPackage: " << id << " is not a package";
                    return;
                }
                if (!actor.isEmpty())
                    scripts.getPackages().addScriptPackage(actor, package);
            }
        };

        template <class Target>
        class OpRemoveScriptPackage : public Interpreter::Opcode1
        {
        public:
            void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                dropOptional(runtime, arg0);
                if (!actor.isEmpty())
                    scriptsOf(runtime).getPackages().removeScriptPackage(actor);
            }
        };

        template <class Target>
        class OpGetIsCurrentPackage : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                const ESM::RefId package = popNamedRecord(runtime);
                runtime.push(static_cast<Interpreter::Type_Integer>(
                    ConditionPackages::getIsCurrentPackage(scriptsOf(runtime), actor, package)));
            }
        };

        template <class Target, double (*query)(FalloutScripts&, const MWWorld::Ptr&)>
        class OpScriptsQuery : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                runtime.push(static_cast<Interpreter::Type_Integer>(query(scriptsOf(runtime), actor)));
            }
        };

        template <class Target, double (*query)(const MWWorld::Ptr&)>
        class OpActorQuery : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                runtime.push(static_cast<Interpreter::Type_Integer>(query(actor)));
            }
        };

        template <class Target>
        class OpSetRestrained : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                const int value = runtime[0].mInteger;
                runtime.pop();
                if (!actor.isEmpty())
                    scriptsOf(runtime).getPackages().setRestrained(actor, value != 0);
            }
        };

        template <class Target>
        class OpLook : public Interpreter::Opcode1
        {
        public:
            void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                const MWWorld::Ptr target = popNamedReference(runtime);
                int face = 0;
                if (arg0 > 0)
                {
                    face = runtime[0].mInteger;
                    runtime.pop();
                    dropOptional(runtime, arg0 - 1);
                }
                if (!actor.isEmpty())
                    scriptsOf(runtime).getPackages().look(actor, target, face != 0);
            }
        };

        template <class Target>
        class OpStopLook : public Interpreter::Opcode1
        {
        public:
            void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                dropOptional(runtime, arg0);
                if (!actor.isEmpty())
                    scriptsOf(runtime).getPackages().stopLook(actor);
            }
        };

        template <class Target>
        class OpIsCurrentFurnitureRef : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                const MWWorld::Ptr furniture = popNamedReference(runtime);
                runtime.push(
                    static_cast<Interpreter::Type_Integer>(ConditionPackages::isCurrentFurnitureRef(actor, furniture)));
            }
        };

        template <class Target>
        class OpIsCurrentFurnitureObj : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const MWWorld::Ptr actor = Target()(runtime);
                const ESM::RefId object = popNamedRecord(runtime);
                runtime.push(static_cast<Interpreter::Type_Integer>(
                    ConditionPackages::isCurrentFurnitureObj(scriptsOf(runtime), actor, object)));
            }
        };

        // The console runs in the Morrowind dialect: its context is not a
        // FalloutInterpreterContext, so these reach the runtime directly.
        FalloutScripts& falloutScripts()
        {
            return MWBase::Environment::get().getScriptManager()->getFalloutScripts();
        }

        void report(Interpreter::Runtime& runtime, const std::string& message)
        {
            runtime.getContext().report(message);
            Log(Debug::Info) << message;
        }

        MWWorld::Ptr consoleReference(const std::string& name)
        {
            FalloutScripts& scripts = falloutScripts();
            return scripts.findReference(scripts.resolveName(name));
        }

        /// fnvpackages "<ref>": the actor's package list, each package's
        /// schedule and conditions now, and the one it runs.
        class OpDebugPackages : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string name = popString(runtime);
                report(runtime, "fnvpackages: " + falloutScripts().getPackages().describe(consoleReference(name)));
            }
        };

        /// fnvevp "<ref>" <reset>: choose again now (1: as ResetAI).
        class OpDebugPackageEvaluate : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string name = popString(runtime);
                const int reset = runtime[0].mInteger;
                runtime.pop();
                report(runtime,
                    "fnvevp: " + falloutScripts().getPackages().evaluateNow(consoleReference(name), reset != 0));
            }
        };
    }

    namespace
    {
        /// fnvaddscriptpackage "<ref>" <package>: AddScriptPackage.
        class OpDebugAddScriptPackage : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string name = popString(runtime);
                const std::string packageName = popString(runtime);
                FalloutScripts& scripts = falloutScripts();
                const ESM4::AIPackage* package
                    = scripts.getStore().get<ESM4::AIPackage>().search(scripts.resolveName(packageName));
                const MWWorld::Ptr actor = consoleReference(name);
                if (package == nullptr || actor.isEmpty())
                {
                    report(runtime, "fnvaddscriptpackage: " + name + " " + packageName + ": not found");
                    return;
                }
                scripts.getPackages().addScriptPackage(actor, package);
                report(runtime, "fnvaddscriptpackage: " + scripts.getPackages().describe(actor));
            }
        };

        /// fnvremovescriptpackage "<ref>": RemoveScriptPackage.
        class OpDebugRemoveScriptPackage : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string name = popString(runtime);
                FalloutScripts& scripts = falloutScripts();
                const MWWorld::Ptr actor = consoleReference(name);
                scripts.getPackages().removeScriptPackage(actor);
                report(runtime, "fnvremovescriptpackage: " + scripts.getPackages().describe(actor));
            }
        };
    }

    void installFalloutPackageOpcodes(Interpreter::Interpreter& interpreter)
    {
        namespace Codes = Compiler::Fallout;
        namespace Q = ConditionPackages;
        interpreter.installSegment3<OpEvaluatePackage<ImplicitTarget>>(Codes::opcodeEvaluatePackage);
        interpreter.installSegment3<OpEvaluatePackage<ExplicitTarget>>(Codes::opcodeEvaluatePackageExplicit);
        interpreter.installSegment5<OpResetAI<ImplicitTarget>>(Codes::opcodeResetAI);
        interpreter.installSegment5<OpResetAI<ExplicitTarget>>(Codes::opcodeResetAIExplicit);
        interpreter.installSegment5<OpAddScriptPackage<ImplicitTarget>>(Codes::opcodeAddScriptPackage);
        interpreter.installSegment5<OpAddScriptPackage<ExplicitTarget>>(Codes::opcodeAddScriptPackageExplicit);
        interpreter.installSegment3<OpRemoveScriptPackage<ImplicitTarget>>(Codes::opcodeRemoveScriptPackage);
        interpreter.installSegment3<OpRemoveScriptPackage<ExplicitTarget>>(Codes::opcodeRemoveScriptPackageExplicit);
        interpreter.installSegment5<OpGetIsCurrentPackage<ImplicitTarget>>(Codes::opcodeGetIsCurrentPackage);
        interpreter.installSegment5<OpGetIsCurrentPackage<ExplicitTarget>>(Codes::opcodeGetIsCurrentPackageExplicit);
        interpreter.installSegment5<OpScriptsQuery<ImplicitTarget, Q::getCurrentAIPackage>>(
            Codes::opcodeGetCurrentAIPackage);
        interpreter.installSegment5<OpScriptsQuery<ExplicitTarget, Q::getCurrentAIPackage>>(
            Codes::opcodeGetCurrentAIPackageExplicit);
        interpreter.installSegment5<OpScriptsQuery<ImplicitTarget, Q::getCurrentAIProcedure>>(
            Codes::opcodeGetCurrentAIProcedure);
        interpreter.installSegment5<OpScriptsQuery<ExplicitTarget, Q::getCurrentAIProcedure>>(
            Codes::opcodeGetCurrentAIProcedureExplicit);
        interpreter.installSegment5<OpSetRestrained<ImplicitTarget>>(Codes::opcodeSetRestrained);
        interpreter.installSegment5<OpSetRestrained<ExplicitTarget>>(Codes::opcodeSetRestrainedExplicit);
        interpreter.installSegment5<OpScriptsQuery<ImplicitTarget, Q::getRestrained>>(Codes::opcodeGetRestrained);
        interpreter.installSegment5<OpScriptsQuery<ExplicitTarget, Q::getRestrained>>(
            Codes::opcodeGetRestrainedExplicit);
        interpreter.installSegment3<OpLook<ImplicitTarget>>(Codes::opcodeLook);
        interpreter.installSegment3<OpLook<ExplicitTarget>>(Codes::opcodeLookExplicit);
        interpreter.installSegment3<OpStopLook<ImplicitTarget>>(Codes::opcodeStopLook);
        interpreter.installSegment3<OpStopLook<ExplicitTarget>>(Codes::opcodeStopLookExplicit);
        interpreter.installSegment5<OpActorQuery<ImplicitTarget, Q::getSitting>>(Codes::opcodeGetSitting);
        interpreter.installSegment5<OpActorQuery<ExplicitTarget, Q::getSitting>>(Codes::opcodeGetSittingExplicit);
        interpreter.installSegment5<OpActorQuery<ImplicitTarget, Q::getSleeping>>(Codes::opcodeGetSleeping);
        interpreter.installSegment5<OpActorQuery<ExplicitTarget, Q::getSleeping>>(Codes::opcodeGetSleepingExplicit);
        interpreter.installSegment5<OpActorQuery<ImplicitTarget, Q::getFurnitureMarkerId>>(
            Codes::opcodeGetFurnitureMarkerID);
        interpreter.installSegment5<OpActorQuery<ExplicitTarget, Q::getFurnitureMarkerId>>(
            Codes::opcodeGetFurnitureMarkerIDExplicit);
        interpreter.installSegment5<OpIsCurrentFurnitureRef<ImplicitTarget>>(Codes::opcodeIsCurrentFurnitureRef);
        interpreter.installSegment5<OpIsCurrentFurnitureRef<ExplicitTarget>>(
            Codes::opcodeIsCurrentFurnitureRefExplicit);
        interpreter.installSegment5<OpIsCurrentFurnitureObj<ImplicitTarget>>(Codes::opcodeIsCurrentFurnitureObj);
        interpreter.installSegment5<OpIsCurrentFurnitureObj<ExplicitTarget>>(
            Codes::opcodeIsCurrentFurnitureObjExplicit);
    }

    void installFalloutPackageDebugOpcodes(Interpreter::Interpreter& interpreter)
    {
        namespace Codes = Compiler::FalloutDebug;
        interpreter.installSegment5<OpDebugPackages>(Codes::opcodePackages);
        interpreter.installSegment5<OpDebugPackageEvaluate>(Codes::opcodePackageEvaluate);
        interpreter.installSegment5<OpDebugAddScriptPackage>(Codes::opcodePackageAdd);
        interpreter.installSegment5<OpDebugRemoveScriptPackage>(Codes::opcodePackageRemove);
    }
}
