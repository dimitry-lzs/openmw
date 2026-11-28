#include "falloutdebugextensions.hpp"

#include <charconv>
#include <chrono>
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

#include <components/esm4/loadidle.hpp>
#include <components/esm4/loadinfo.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/format.hpp>

#include "../mwworld/esmstore.hpp"

#include "falloutactorvalueextensions.hpp"
#include "falloutchargenextensions.hpp"
#include "falloutcommandextensions.hpp"
#include "falloutconditions.hpp"
#include "falloutdialogueextensions.hpp"
#include "falloutfactionextensions.hpp"
#include "falloutinventoryextensions.hpp"
#include "falloutmessageextensions.hpp"
#include "falloutpackageextensions.hpp"
#include "falloutperkextensions.hpp"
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

            /// The conditions an INFO, IDLE or PACK record carries.
            std::optional<std::pair<std::string_view, std::span<const ESM4::Condition>>> conditionsOf(
                const ESM::RefId& id)
            {
                const MWWorld::ESMStore& store = scripts().getStore();
                if (const ESM4::DialogInfo* info = store.get<ESM4::DialogInfo>().search(id))
                    return std::make_pair(
                        std::string_view("INFO"), std::span<const ESM4::Condition>(info->mConditions));
                if (const ESM4::IdleAnimation* idle = store.get<ESM4::IdleAnimation>().search(id))
                    return std::make_pair(
                        std::string_view("IDLE"), std::span<const ESM4::Condition>(idle->mConditions));
                if (const ESM4::AIPackage* pack = store.get<ESM4::AIPackage>().search(id))
                    return std::make_pair(
                        std::string_view("PACK"), std::span<const ESM4::Condition>(pack->mConditions));
                return std::nullopt;
            }

            std::string_view comparisonText(std::uint8_t comparison)
            {
                static constexpr std::string_view texts[] = { "==", "!=", ">", ">=", "<", "<=" };
                return comparison < 6 ? texts[comparison] : "?";
            }

            std::string_view runOnText(std::uint32_t runOn)
            {
                static constexpr std::string_view texts[]
                    = { "subject", "target", "reference", "combat target", "linked reference" };
                return runOn < 5 ? texts[runOn] : "subject (anim group)";
            }

            std::string paramText(const ESM4::Condition& condition, std::size_t i)
            {
                if (condition.mForms[i].isSet())
                    return ESM::RefId::formIdRefId(condition.mForms[i]).toDebugString();
                return std::to_string(condition.getInt(i));
            }

            /// fnvconditions <record> <subject> <target>: evaluate a record's
            /// conditions and print every item. A name of "-" is no reference.
            class OpConditions : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string record(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const std::string subjectName(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const std::string targetName(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();

                    auto report = [&](const std::string& line) {
                        runtime.getContext().report(line);
                        Log(Debug::Info) << line;
                    };

                    const ESM::RefId id = resolve(record);
                    const auto found = id.empty() ? std::nullopt : conditionsOf(id);
                    if (!found)
                    {
                        report("fnvconditions: " + record + " is not an INFO, IDLE or PACK record");
                        return;
                    }
                    FalloutScripts& fallout = scripts();
                    auto reference = [&](const std::string& name) {
                        return name == "-" ? MWWorld::Ptr() : fallout.findReference(resolve(name));
                    };
                    const MWWorld::Ptr subject = reference(subjectName);
                    const MWWorld::Ptr target = reference(targetName);

                    std::vector<FalloutConditions::ItemReport> items;
                    const ESM4::ConditionListResult result
                        = fallout.getConditions().evaluate(found->second, subject, target, &items);

                    report("fnvconditions: " + std::string(found->first) + " " + record + ", "
                        + std::to_string(items.size()) + " conditions, subject " + subjectName
                        + (subject.isEmpty() ? " (none)" : "") + ", target " + targetName
                        + (target.isEmpty() ? " (none)" : ""));
                    for (std::size_t i = 0; i < items.size(); ++i)
                    {
                        const ESM4::Condition& c = *items[i].mCondition;
                        const ESM4::ConditionFunctionInfo* info = ESM4::findConditionFunction(c.mFunction);
                        std::string line = "  [" + std::to_string(i) + "] "
                            + (info == nullptr ? "function " + std::to_string(c.mFunction) : std::string(info->mName))
                            + "(" + paramText(c, 0) + ", " + paramText(c, 1) + ") on "
                            + std::string(runOnText(c.mRunOn)) + " " + std::string(comparisonText(c.mComparison)) + " "
                            + (c.usesGlobal() ? ESM::RefId::formIdRefId(c.mGlobal).toDebugString()
                                              : Misc::StringUtils::format("%.2f", c.mValue))
                            + (c.isOr() ? " OR" : "") + "  [" + std::string(toString(getConditionAnswerer(c.mFunction)))
                            + "]";
                        if (!items[i].mEvaluated)
                            line += " -> not evaluated";
                        else if (!items[i].mTrace.mFunctionValue)
                            line += items[i].mTrace.mRunOnEmpty ? " -> no reference to run on: false"
                                                                : " -> cannot be answered: false";
                        else
                            line += " -> " + Misc::StringUtils::format("%.2f", *items[i].mTrace.mFunctionValue) + " vs "
                                + Misc::StringUtils::format("%.2f", items[i].mTrace.mComparedWith) + ": "
                                + (items[i].mResult.mValue ? "true" : "false")
                                + (items[i].mResult.mDispositionFailure ? " (disposition)" : "");
                        report(line);
                    }
                    report(std::string("fnvconditions: ") + record + " is " + (result.mValue ? "TRUE" : "FALSE")
                        + (result.mDispositionFailure ? " (disposition failure)" : "") + ", "
                        + std::to_string(result.mEvaluated) + " items evaluated");
                }
            };

            /// fnvconditionsall <INFO|IDLE|PACK> <subject> <target>: evaluate
            /// every record of a type against one pair, for the census of
            /// what the engine answers in the world and for timing.
            class OpConditionsAll : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string kind(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const std::string subjectName(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const std::string targetName(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();

                    FalloutScripts& fallout = scripts();
                    auto reference = [&](const std::string& name) {
                        return name == "-" ? MWWorld::Ptr() : fallout.findReference(resolve(name));
                    };
                    const MWWorld::Ptr subject = reference(subjectName);
                    const MWWorld::Ptr target = reference(targetName);
                    FalloutConditions& conditions = fallout.getConditions();
                    const MWWorld::ESMStore& store = fallout.getStore();

                    std::size_t lists = 0, items = 0, trueLists = 0, disposition = 0;
                    std::vector<std::string> trueRecords;
                    const auto start = std::chrono::steady_clock::now();
                    auto run = [&](const auto& records) {
                        for (const auto& record : records)
                        {
                            if (record.mConditions.empty())
                                continue;
                            const ESM4::ConditionListResult result
                                = conditions.evaluate(record.mConditions, subject, target);
                            ++lists;
                            items += result.mEvaluated;
                            trueLists += result.mValue;
                            disposition += result.mDispositionFailure;
                            if (result.mValue && trueRecords.size() < 20)
                                trueRecords.push_back(ESM::RefId(record.mId).toDebugString());
                        }
                    };
                    if (Misc::StringUtils::ciEqual(kind, "INFO"))
                        run(store.get<ESM4::DialogInfo>());
                    else if (Misc::StringUtils::ciEqual(kind, "IDLE"))
                        run(store.get<ESM4::IdleAnimation>());
                    else if (Misc::StringUtils::ciEqual(kind, "PACK"))
                        run(store.get<ESM4::AIPackage>());
                    else
                    {
                        runtime.getContext().report("fnvconditionsall: the kind is INFO, IDLE or PACK");
                        Log(Debug::Warning) << "fnvconditionsall: the kind is INFO, IDLE or PACK, not " << kind;
                        return;
                    }
                    const double microseconds
                        = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();

                    std::string message = "fnvconditionsall: " + kind + " against " + subjectName + "/" + targetName
                        + ": " + std::to_string(lists) + " lists, " + std::to_string(items) + " items evaluated, "
                        + std::to_string(trueLists) + " true, " + std::to_string(disposition)
                        + " disposition failures, " + Misc::StringUtils::format("%.0f", microseconds) + " us ("
                        + Misc::StringUtils::format("%.3f", lists == 0 ? 0.0 : microseconds / lists) + " us per list)";
                    runtime.getContext().report(message);
                    Log(Debug::Info) << message;
                    std::string sample = "fnvconditionsall: first true:";
                    for (const std::string& id : trueRecords)
                        sample += " " + id;
                    Log(Debug::Info) << sample;
                }
            };

            class OpConditionStats : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const FalloutConditions& conditions = scripts().getConditions();
                    const FalloutConditions::Stats& stats = conditions.getStats();
                    runtime.getContext().report("Fallout conditions: " + std::to_string(stats.mLists) + " lists, "
                        + std::to_string(stats.mItems) + " items, "
                        + std::to_string(stats.mLists == 0 ? 0 : stats.mNanoseconds / stats.mLists) + " ns per list");
                    conditions.logStats();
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
                    if (!quests.isStarted())
                    {
                        // A scenario's console file runs before the quests
                        // exist: do it once they start.
                        scripts().queueConsoleSetStage(quest, stage, record);
                        const std::string message
                            = "fnvsetstage: " + record + " " + std::to_string(stage) + " queued until the quests start";
                        runtime.getContext().report(message);
                        Log(Debug::Info) << message;
                        return;
                    }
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
            interpreter.installSegment5<OpConditions>(Compiler::FalloutDebug::opcodeConditions);
            interpreter.installSegment5<OpConditionStats>(Compiler::FalloutDebug::opcodeConditionStats);
            interpreter.installSegment5<OpConditionsAll>(Compiler::FalloutDebug::opcodeConditionsAll);
            installFalloutActorValueDebugOpcodes(interpreter);
            installFalloutFactionDebugOpcodes(interpreter);
            installFalloutPerkDebugOpcodes(interpreter);
            interpreter.installSegment5<OpQuestState>(Compiler::FalloutDebug::opcodeQuestState);
            interpreter.installSegment5<OpQuestSetStage>(Compiler::FalloutDebug::opcodeQuestSetStage);
            interpreter.installSegment5<OpQuestList>(Compiler::FalloutDebug::opcodeQuestList);
            installFalloutMessageDebugOpcodes(interpreter);
            installFalloutChargenDebugOpcodes(interpreter);
            installFalloutInventoryDebugOpcodes(interpreter);
            installFalloutDialogueDebugOpcodes(interpreter);
            installFalloutCommandDebugOpcodes(interpreter);
            installFalloutPackageDebugOpcodes(interpreter);
        }
    }
}
