#include "falloutdebugextensions.hpp"

#include <charconv>
#include <cstdint>

#include <components/compiler/locals.hpp>
#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/interpreter/context.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/world.hpp"

#include "falloutactorvalueextensions.hpp"
#include <components/esm4/loadqust.hpp>

#include "falloutquests.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace FalloutDebug
    {
        namespace
        {
            FalloutScripts& scripts()
            {
                return MWBase::Environment::get().getScriptManager()->getFalloutScripts();
            }

            /// An editor id, or a FormId written as hex (`0x1210d1`) for the
            /// many references the game never named.
            ESM::RefId resolve(std::string_view name)
            {
                if (name.size() > 2 && name[0] == '0' && (name[1] == 'x' || name[1] == 'X'))
                {
                    std::uint32_t value = 0;
                    const auto [end, error] = std::from_chars(name.data() + 2, name.data() + name.size(), value, 16);
                    if (error == std::errc() && end == name.data() + name.size())
                        return ESM::RefId::formIdRefId(ESM::FormId::fromUint32(value));
                    return {};
                }
                return scripts().resolveName(name);
            }

            /// The instance holding \a name's variables: a quest's, or a
            /// placed reference's.
            FalloutInstance* instanceOf(std::string_view name)
            {
                FalloutScripts& fallout = scripts();
                const ESM::RefId record = resolve(name);
                if (record.empty())
                    return nullptr;
                if (FalloutInstance* quest = fallout.getQuestInstance(record))
                    return quest;
                return fallout.findInstance(record);
            }

            class OpSetVar : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string record(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const std::string variable(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const float value = runtime[0].mFloat;
                    runtime.pop();

                    FalloutInstance* instance = instanceOf(record);
                    if (instance == nullptr)
                    {
                        Log(Debug::Warning) << "fnvsetvar: " << record << " has no script instance";
                        runtime.getContext().report("fnvsetvar: " + record + " has no script instance");
                        return;
                    }
                    const Compiler::Locals* declarations = scripts().getDeclarations(instance->mScript);
                    if (declarations == nullptr || !instance->mLocals.set(*declarations, variable, value))
                    {
                        Log(Debug::Warning) << "fnvsetvar: " << record << " has no variable " << variable;
                        runtime.getContext().report("fnvsetvar: " + record + " has no variable " + variable);
                        return;
                    }
                    const std::string message = record + "." + variable + " = " + std::to_string(value);
                    runtime.getContext().report(message);
                    Log(Debug::Info) << "fnvsetvar: " << message;
                }
            };

            class OpGetVar : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string record(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const std::string variable(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();

                    FalloutInstance* instance = instanceOf(record);
                    const Compiler::Locals* declarations
                        = instance == nullptr ? nullptr : scripts().getDeclarations(instance->mScript);
                    if (declarations == nullptr)
                    {
                        runtime.getContext().report("fnvgetvar: " + record + " has no script instance");
                        runtime.push(0.f);
                        return;
                    }
                    runtime.push(static_cast<float>(instance->mLocals.get(*declarations, variable)));
                }
            };

            /// The script side of the player activating \a name: the call
            /// Player::activate makes, without having to aim the camera.
            class OpActivate : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string record(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();

                    const MWWorld::Ptr target = scripts().findReference(resolve(record));
                    if (target.isEmpty())
                    {
                        runtime.getContext().report("fnvactivate: " + record + " is not a loaded reference");
                        return;
                    }
                    const std::size_t before = scripts().getStats().mBlocksRun;
                    scripts().onActivate(target, MWBase::Environment::get().getWorld()->getPlayerPtr());
                    const std::string message = "fnvactivate: " + record + ", "
                        + std::to_string(scripts().getStats().mBlocksRun - before) + " blocks run";
                    runtime.getContext().report(message);
                    Log(Debug::Info) << message;
                }
            };

            class OpScriptStats : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const FalloutScripts::Stats& stats = scripts().getStats();
                    runtime.getContext().report("Fallout scripts: " + std::to_string(stats.mCompiled) + " compiled, "
                        + std::to_string(stats.mFailed) + " failed, " + std::to_string(stats.mInstances)
                        + " reference instances, " + std::to_string(stats.mQuests) + " quest instances, "
                        + std::to_string(stats.mBlocksRun) + " blocks run");
                    scripts().logCensus();
                }
            };

            /// fnvquest <quest>: the quest's state in one line.
            class OpQuestState : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string record(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const std::string message = "fnvquest: " + scripts().getQuests().describe(resolve(record));
                    runtime.getContext().report(message);
                    Log(Debug::Info) << message;
                }
            };

            /// fnvsetstage <quest> <stage>: what `SetStage` does in a script.
            class OpQuestSetStage : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string record(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const int stage = runtime[0].mInteger;
                    runtime.pop();
                    FalloutQuests& quests = scripts().getQuests();
                    const ESM::RefId quest = resolve(record);
                    const bool found = quests.setStage(quest, stage);
                    const std::string message = "fnvsetstage: " + record + " " + std::to_string(stage)
                        + (found ? "" : " (no such stage)") + " -> " + quests.describe(quest);
                    runtime.getContext().report(message);
                    Log(Debug::Info) << message;
                }
            };

            /// fnvquests: every running quest.
            class OpQuestList : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const FalloutQuests& quests = scripts().getQuests();
                    const std::vector<const ESM4::Quest*> running = quests.getRunningQuests();
                    std::string names;
                    for (const ESM4::Quest* quest : running)
                        names += (names.empty() ? "" : " ") + quest->mEditorId;
                    const std::string message = "fnvquests: " + std::to_string(running.size()) + " of "
                        + std::to_string(quests.getStats().mQuests) + " running: " + names;
                    runtime.getContext().report(message);
                    Log(Debug::Info) << message;
                }
            };
        }

        void installOpcodes(Interpreter::Interpreter& interpreter)
        {
            interpreter.installSegment5<OpSetVar>(Compiler::FalloutDebug::opcodeSetVar);
            interpreter.installSegment5<OpGetVar>(Compiler::FalloutDebug::opcodeGetVar);
            interpreter.installSegment5<OpScriptStats>(Compiler::FalloutDebug::opcodeScriptStats);
            interpreter.installSegment5<OpActivate>(Compiler::FalloutDebug::opcodeActivate);
            installFalloutActorValueDebugOpcodes(interpreter);
            interpreter.installSegment5<OpQuestState>(Compiler::FalloutDebug::opcodeQuestState);
            interpreter.installSegment5<OpQuestSetStage>(Compiler::FalloutDebug::opcodeQuestSetStage);
            interpreter.installSegment5<OpQuestList>(Compiler::FalloutDebug::opcodeQuestList);
        }
    }
}
