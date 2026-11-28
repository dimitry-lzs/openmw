#include "falloutactorvalueextensions.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>

#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm/formid.hpp>
#include <components/falloutav/actorvalue.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/falloutactorvalues.hpp"

#include "../mwworld/cellref.hpp"
#include "../mwworld/ptr.hpp"

#include "../mwworld/refdata.hpp"
#include "falloutconditionsinventory.hpp"

#include "falloutinterpretercontext.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace FalloutAVOps
    {
        namespace
        {
            namespace AV = MWMechanics::FalloutActorValues;

            FalloutInterpreterContext& context(Interpreter::Runtime& runtime)
            {
                return static_cast<FalloutInterpreterContext&>(runtime.getContext());
            }

            /// The target of an explicit call is a FormId on the stack (see
            /// falloutextensions.cpp); the implicit one is the script's own.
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

            std::string describeTarget(const MWWorld::Ptr& ptr)
            {
                if (ptr.isEmpty())
                    return "nothing";
                if (ptr == MWBase::Environment::get().getWorld()->getPlayerPtr())
                    return "the player";
                return ESM::RefId(ptr.getCellRef().getRefNum()).toDebugString();
            }

            /// The actor value a name argument stands for. A name the game does not
            /// know is reported once per name.
            std::optional<int> popActorValue(Interpreter::Runtime& runtime)
            {
                const std::string_view name = runtime.getStringLiteral(runtime[0].mInteger);
                runtime.pop();
                const std::optional<int> code = AV::findCode(name);
                if (!code)
                {
                    static std::set<std::string> reported;
                    if (reported.insert(std::string(name)).second)
                        Log(Debug::Warning) << "Fallout script: " << name << " is not an actor value";
                }
                return code;
            }

            enum class Query
            {
                Current,
                Base,
                Permanent,
            };

            template <class Target, Query query>
            class OpGetActorValue : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const std::optional<int> code = popActorValue(runtime);
                    const FalloutAV::Sheet* sheet = AV::getSheet(ptr);
                    if (!code || sheet == nullptr)
                    {
                        runtime.push(0.f);
                        return;
                    }
                    float value = 0.f;
                    switch (query)
                    {
                        case Query::Current:
                            // The game answers a disabled actor's value from its record.
                            value = ptr.getRefData().isEnabled() ? sheet->getCurrent(*code)
                                                                 : sheet->getRecordValue(*code);
                            break;
                        case Query::Base:
                            value = std::floor(sheet->getBase(*code));
                            break;
                        case Query::Permanent:
                            value = sheet->getPermanent(*code);
                            break;
                    }
                    runtime.push(value);
                }
            };

            enum class Change
            {
                Set,
                Mod,
                Force,
                Damage,
                Restore,
            };

            constexpr std::string_view changeName(Change change)
            {
                switch (change)
                {
                    case Change::Set:
                        return "SetAV";
                    case Change::Mod:
                        return "ModAV";
                    case Change::Force:
                        return "ForceAV";
                    case Change::Damage:
                        return "DamageAV";
                    case Change::Restore:
                        return "RestoreAV";
                }
                return {};
            }

            /// \return a line for the log when the value moved, empty when it did not
            /// (scripts that set a value every frame would fill it otherwise).
            std::string applyChange(const MWWorld::Ptr& ptr, Change change, int code, float value)
            {
                FalloutAV::Sheet* sheet = AV::getSheet(ptr);
                if (sheet == nullptr)
                    return {};
                if (FalloutAV::hasFlag(code, FalloutAV::Flag::ScriptLocked))
                    return "Fallout script: actor value " + std::string(FalloutAV::getName(code))
                        + " cannot be modified in scripts or the console";
                const float before = sheet->getCurrent(code);
                const float baseBefore = sheet->getBase(code);
                switch (change)
                {
                    case Change::Set:
                        sheet->setBase(code, value);
                        break;
                    case Change::Mod:
                        sheet->modify(code, value);
                        break;
                    case Change::Force:
                        sheet->force(code, value);
                        break;
                    case Change::Damage:
                        sheet->damage(code, value);
                        break;
                    case Change::Restore:
                        sheet->restore(code, value);
                        break;
                }
                const float after = sheet->getCurrent(code);
                if (after == before && sheet->getBase(code) == baseBefore)
                    return {};
                return "Fallout script: " + std::string(changeName(change)) + " "
                    + std::string(FalloutAV::getName(code)) + " " + std::to_string(value) + " on " + describeTarget(ptr)
                    + ": " + std::to_string(before) + " -> " + std::to_string(after) + " (base "
                    + std::to_string(sheet->getBase(code)) + ")";
            }

            template <class Target, Change change>
            class OpChangeActorValue : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const std::optional<int> code = popActorValue(runtime);
                    const float value = runtime[0].mFloat;
                    runtime.pop();
                    if (!code)
                        return;
                    const std::string message = applyChange(ptr, change, *code, value);
                    if (!message.empty())
                        Log(Debug::Info) << message;
                }
            };

            template <class Target>
            class OpGetLevel : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    runtime.push(static_cast<Interpreter::Type_Integer>(AV::getLevel(ptr)));
                }
            };

            template <class Target>
            class OpGetHealthPercentage : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    runtime.push(AV::getHealthFraction(ptr));
                }
            };

            /// The game answers the equipped weapon's condition in percent, 100
            /// for an actor holding no weapon and 0 for anything but an actor:
            /// the condition function's answer (inventory).
            template <class Target>
            class OpGetWeaponHealthPerc : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    runtime.push(static_cast<float>(ConditionInventory::getWeaponHealthPerc(ptr).value_or(0.0)));
                }
            };

            /// RewardXP and RewardKarma reward the player, whoever the script runs on.
            template <class Target>
            class OpRewardXP : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    Target()(runtime);
                    const int amount = runtime[0].mInteger;
                    runtime.pop();
                    AV::rewardExperience(amount);
                }
            };

            template <class Target>
            class OpRewardKarma : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    Target()(runtime);
                    const float amount = runtime[0].mFloat;
                    runtime.pop();
                    AV::rewardKarma(amount);
                }
            };

            template <class Target>
            class OpGetXPForNextLevel : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    Target()(runtime);
                    const int level = AV::getPlayerLevel();
                    runtime.push(static_cast<Interpreter::Type_Integer>(
                        FalloutAV::requiredExperience(level + 1, AV::getSettings())));
                }
            };

            // ---- console

            FalloutScripts& scripts()
            {
                return MWBase::Environment::get().getScriptManager()->getFalloutScripts();
            }

            /// An editor id, `player`, or a FormId written as hex (`0x1210d1`).
            MWWorld::Ptr resolveReference(std::string_view name)
            {
                ESM::RefId record;
                if (name.size() > 2 && name[0] == '0' && (name[1] == 'x' || name[1] == 'X'))
                {
                    std::uint32_t value = 0;
                    const auto [end, error] = std::from_chars(name.data() + 2, name.data() + name.size(), value, 16);
                    if (error != std::errc() || end != name.data() + name.size())
                        return {};
                    record = ESM::RefId::formIdRefId(ESM::FormId::fromUint32(value));
                }
                else
                    record = scripts().resolveName(name);
                if (record.empty())
                    return {};
                return scripts().findReference(record);
            }

            class OpActorValues : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string record(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const MWWorld::Ptr ptr = resolveReference(record);
                    if (ptr.isEmpty())
                    {
                        runtime.getContext().report("fnvav: " + record + " is not a loaded reference");
                        Log(Debug::Warning) << "fnvav: " << record << " is not a loaded reference";
                        return;
                    }
                    const std::string text = "fnvav " + record + ": " + AV::describe(ptr);
                    runtime.getContext().report(text);
                    Log(Debug::Info) << text;
                    const AV::Stats& stats = AV::getStats();
                    Log(Debug::Info) << "fnvav: " << stats.mSheets << " NPC and creature sheets built, "
                                     << stats.mMicroseconds << " us in all ("
                                     << (stats.mSheets == 0 ? 0.0 : stats.mMicroseconds / stats.mSheets) << " us each)";
                }
            };

            /// `fnvavcall <record> <function> <actor value> <value>`: one of the
            /// script calls, made from the console.
            class OpActorValueCall : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string record(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const std::string function(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const std::string name(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    const float value = runtime[0].mFloat;
                    runtime.pop();

                    auto report = [&](const std::string& text) {
                        runtime.getContext().report(text);
                        Log(Debug::Info) << text;
                    };
                    if (Misc::StringUtils::ciEqual(function, "rewardxp"))
                    {
                        AV::rewardExperience(static_cast<int>(value));
                        report("fnvavcall: rewardxp " + std::to_string(static_cast<int>(value)));
                        return;
                    }
                    const MWWorld::Ptr ptr = resolveReference(record);
                    const std::optional<int> code = AV::findCode(name);
                    if (ptr.isEmpty() || !code || AV::getSheet(ptr) == nullptr)
                    {
                        report("fnvavcall: " + record + " " + name + ": no such actor or actor value");
                        return;
                    }
                    std::optional<Change> change;
                    if (Misc::StringUtils::ciEqual(function, "setav"))
                        change = Change::Set;
                    else if (Misc::StringUtils::ciEqual(function, "modav"))
                        change = Change::Mod;
                    else if (Misc::StringUtils::ciEqual(function, "forceav"))
                        change = Change::Force;
                    else if (Misc::StringUtils::ciEqual(function, "damageav"))
                        change = Change::Damage;
                    else if (Misc::StringUtils::ciEqual(function, "restoreav"))
                        change = Change::Restore;
                    if (!change)
                    {
                        report("fnvavcall: " + function
                            + " is not setav, modav, forceav, damageav, restoreav or rewardxp");
                        return;
                    }
                    const std::string message = applyChange(ptr, *change, *code, value);
                    const FalloutAV::Sheet* sheet = AV::getSheet(ptr);
                    report("fnvavcall: " + record + " " + function + " " + name + " " + std::to_string(value)
                        + (message.empty() ? std::string(", no change") : ", " + message) + "; base "
                        + std::to_string(sheet->getBase(*code)) + ", permanent "
                        + std::to_string(sheet->getPermanent(*code)) + ", current "
                        + std::to_string(sheet->getCurrent(*code)));
                }
            };
        }
    }

    void installFalloutActorValueOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutAVOps;
        namespace Codes = Compiler::Fallout;

        interpreter.installSegment5<OpGetActorValue<ImplicitTarget, Query::Current>>(Codes::opcodeGetActorValue);
        interpreter.installSegment5<OpGetActorValue<ExplicitTarget, Query::Current>>(
            Codes::opcodeGetActorValueExplicit);
        interpreter.installSegment5<OpGetActorValue<ImplicitTarget, Query::Base>>(Codes::opcodeGetBaseActorValue);
        interpreter.installSegment5<OpGetActorValue<ExplicitTarget, Query::Base>>(
            Codes::opcodeGetBaseActorValueExplicit);
        interpreter.installSegment5<OpGetActorValue<ImplicitTarget, Query::Permanent>>(
            Codes::opcodeGetPermanentActorValue);
        interpreter.installSegment5<OpGetActorValue<ExplicitTarget, Query::Permanent>>(
            Codes::opcodeGetPermanentActorValueExplicit);

        interpreter.installSegment5<OpChangeActorValue<ImplicitTarget, Change::Set>>(Codes::opcodeSetActorValue);
        interpreter.installSegment5<OpChangeActorValue<ExplicitTarget, Change::Set>>(
            Codes::opcodeSetActorValueExplicit);
        interpreter.installSegment5<OpChangeActorValue<ImplicitTarget, Change::Mod>>(Codes::opcodeModActorValue);
        interpreter.installSegment5<OpChangeActorValue<ExplicitTarget, Change::Mod>>(
            Codes::opcodeModActorValueExplicit);
        interpreter.installSegment5<OpChangeActorValue<ImplicitTarget, Change::Force>>(Codes::opcodeForceActorValue);
        interpreter.installSegment5<OpChangeActorValue<ExplicitTarget, Change::Force>>(
            Codes::opcodeForceActorValueExplicit);
        interpreter.installSegment5<OpChangeActorValue<ImplicitTarget, Change::Damage>>(Codes::opcodeDamageActorValue);
        interpreter.installSegment5<OpChangeActorValue<ExplicitTarget, Change::Damage>>(
            Codes::opcodeDamageActorValueExplicit);
        interpreter.installSegment5<OpChangeActorValue<ImplicitTarget, Change::Restore>>(
            Codes::opcodeRestoreActorValue);
        interpreter.installSegment5<OpChangeActorValue<ExplicitTarget, Change::Restore>>(
            Codes::opcodeRestoreActorValueExplicit);

        interpreter.installSegment5<OpGetLevel<ImplicitTarget>>(Codes::opcodeGetLevel);
        interpreter.installSegment5<OpGetLevel<ExplicitTarget>>(Codes::opcodeGetLevelExplicit);
        interpreter.installSegment5<OpRewardXP<ImplicitTarget>>(Codes::opcodeRewardXP);
        interpreter.installSegment5<OpRewardXP<ExplicitTarget>>(Codes::opcodeRewardXPExplicit);
        interpreter.installSegment5<OpRewardKarma<ImplicitTarget>>(Codes::opcodeRewardKarma);
        interpreter.installSegment5<OpRewardKarma<ExplicitTarget>>(Codes::opcodeRewardKarmaExplicit);
        interpreter.installSegment5<OpGetXPForNextLevel<ImplicitTarget>>(Codes::opcodeGetXPForNextLevel);
        interpreter.installSegment5<OpGetXPForNextLevel<ExplicitTarget>>(Codes::opcodeGetXPForNextLevelExplicit);
        interpreter.installSegment5<OpGetHealthPercentage<ImplicitTarget>>(Codes::opcodeGetHealthPercentage);
        interpreter.installSegment5<OpGetHealthPercentage<ExplicitTarget>>(Codes::opcodeGetHealthPercentageExplicit);
        interpreter.installSegment5<OpGetWeaponHealthPerc<ImplicitTarget>>(Codes::opcodeGetWeaponHealthPerc);
        interpreter.installSegment5<OpGetWeaponHealthPerc<ExplicitTarget>>(Codes::opcodeGetWeaponHealthPercExplicit);
    }

    void installFalloutActorValueDebugOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutAVOps;
        interpreter.installSegment5<OpActorValues>(Compiler::FalloutDebug::opcodeActorValues);
        interpreter.installSegment5<OpActorValueCall>(Compiler::FalloutDebug::opcodeActorValueCall);
    }
}
