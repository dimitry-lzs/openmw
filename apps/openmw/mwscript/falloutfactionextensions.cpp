#include "falloutfactionextensions.hpp"

#include <charconv>
#include <cmath>
#include <set>
#include <string>

#include <components/compiler/locals.hpp>
#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm/formid.hpp>
#include <components/falloutfaction/factions.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/falloutfactions.hpp"

#include "../mwworld/cellref.hpp"
#include "../mwworld/ptr.hpp"

#include "falloutinterpretercontext.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace FalloutFactionOps
    {
        namespace
        {
            using MWMechanics::FalloutFactions;
            namespace Flag = FalloutFaction::Flag;

            FalloutFactions& factions()
            {
                return FalloutFactions::get();
            }

            FalloutInterpreterContext& context(Interpreter::Runtime& runtime)
            {
                return static_cast<FalloutInterpreterContext&>(runtime.getContext());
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

            MWWorld::Ptr player()
            {
                return MWBase::Environment::get().getWorld()->getPlayerPtr();
            }

            void reportOnce(std::string_view key, const std::string& message)
            {
                static std::set<std::string, std::less<>> reported;
                if (reported.insert(std::string(key)).second)
                    Log(Debug::Warning) << message;
            }

            /// A 'c' argument: a record's editor id, or the name of one of the
            /// running script's `ref` locals holding a FormId.
            ESM::RefId popRecord(Interpreter::Runtime& runtime)
            {
                const std::string name(runtime.getStringLiteral(runtime[0].mInteger));
                runtime.pop();
                FalloutScripts& scripts = context(runtime).getScripts();
                ESM::RefId record = scripts.resolveName(name);
                if (!record.empty())
                    return record;
                const FalloutInstance& instance = context(runtime).getInstance();
                if (const Compiler::Locals* declarations = scripts.getDeclarations(instance.mScript))
                    if (declarations->getType(Misc::StringUtils::lowerCase(name)) != ' ')
                    {
                        const auto value = static_cast<std::uint32_t>(
                            static_cast<std::int64_t>(instance.mLocals.get(*declarations, name)));
                        if (value != 0)
                            return ESM::RefId::formIdRefId(ESM::FormId::fromUint32(value));
                    }
                reportOnce(name, "Fallout script: " + name + " names no record (" + scripts.describe(instance) + ")");
                return {};
            }

            MWWorld::Ptr popActor(Interpreter::Runtime& runtime)
            {
                const ESM::RefId record = popRecord(runtime);
                if (record.empty())
                    return {};
                return context(runtime).getScripts().findReference(record);
            }

            int popInteger(Interpreter::Runtime& runtime)
            {
                const int value = runtime[0].mInteger;
                runtime.pop();
                return value;
            }

            float popFloat(Interpreter::Runtime& runtime)
            {
                const float value = runtime[0].mFloat;
                runtime.pop();
                return value;
            }

            std::string origin(Interpreter::Runtime& runtime)
            {
                return context(runtime).getScripts().describe(context(runtime).getInstance());
            }

            // ---- membership

            enum class Membership
            {
                Add,
                Remove,
                RemoveAll,
                SetRank,
                ModRank,
            };

            template <class Target, Membership kind>
            class OpChangeMembership : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    ESM::RefId faction;
                    int value = 0;
                    if constexpr (kind != Membership::RemoveAll)
                        faction = popRecord(runtime);
                    if constexpr (kind == Membership::Add || kind == Membership::SetRank || kind == Membership::ModRank)
                        value = popInteger(runtime);
                    if (!FalloutFactions::hasFactions(actor))
                    {
                        Log(Debug::Verbose) << "Fallout script: faction change on something that is not an actor ("
                                            << origin(runtime) << ")";
                        return;
                    }
                    switch (kind)
                    {
                        case Membership::Add:
                            factions().addToFaction(actor, faction, value);
                            break;
                        case Membership::Remove:
                            factions().removeFromFaction(actor, faction);
                            break;
                        case Membership::RemoveAll:
                            factions().removeFromAllFactions(actor);
                            break;
                        case Membership::SetRank:
                            factions().setFactionRank(actor, faction, value);
                            break;
                        case Membership::ModRank:
                            factions().modFactionRank(actor, faction, value);
                            break;
                    }
                }
            };

            template <class Target>
            class OpGetInFaction : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    const ESM::RefId faction = popRecord(runtime);
                    runtime.push(factions().isInFaction(actor, faction) ? 1 : 0);
                }
            };

            class OpGetPCInFaction : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId faction = popRecord(runtime);
                    runtime.push(factions().isInFaction(player(), faction) ? 1 : 0);
                }
            };

            template <class Target>
            class OpGetFactionRank : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    const ESM::RefId faction = popRecord(runtime);
                    runtime.push(factions().getFactionRank(actor, faction));
                }
            };

            template <class Target>
            class OpSameFaction : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    const MWWorld::Ptr other = popActor(runtime);
                    runtime.push(factions().sameFaction(actor, other) ? 1 : 0);
                }
            };

            template <class Target>
            class OpSameFactionAsPC : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    runtime.push(factions().sameFaction(actor, player()) ? 1 : 0);
                }
            };

            template <class Target>
            class OpGetFactionRankDifference : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    const ESM::RefId faction = popRecord(runtime);
                    const MWWorld::Ptr other = popActor(runtime);
                    runtime.push(factions().getFactionRankDifference(faction, actor, other));
                }
            };

            // ---- reactions

            class OpGetFactionReaction : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId faction = popRecord(runtime);
                    const ESM::RefId other = popRecord(runtime);
                    runtime.push(factions().getReaction(faction, other));
                }
            };

            template <bool modify>
            class OpChangeFactionReaction : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId faction = popRecord(runtime);
                    const ESM::RefId other = popRecord(runtime);
                    const int value = popInteger(runtime);
                    if (modify)
                        factions().modReaction(faction, other, value);
                    else
                        factions().setReaction(faction, other, value);
                }
            };

            class OpGetFactionCombatReaction : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId faction = popRecord(runtime);
                    const ESM::RefId other = popRecord(runtime);
                    runtime.push(static_cast<Interpreter::Type_Integer>(factions().getCombatReaction(faction, other)));
                }
            };

            /// SetEnemy and SetAlly: two factions, and for each an optional
            /// flag (non-zero: neutral instead of enemy, friend instead of ally).
            template <bool ally>
            class OpSetCombat : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const ESM::RefId first = popRecord(runtime);
                    const ESM::RefId second = popRecord(runtime);
                    int flags[2] = { 0, 0 };
                    for (unsigned int i = 0; i < arg0; ++i)
                    {
                        const int value = popInteger(runtime);
                        if (i < 2)
                            flags[i] = value;
                    }
                    if (ally)
                        factions().setAlly(first, second, flags[0] != 0, flags[1] != 0);
                    else
                        factions().setEnemy(first, second, flags[0] != 0, flags[1] != 0);
                }
            };

            template <class Target>
            class OpGetFactionRelation : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    const MWWorld::Ptr other = popActor(runtime);
                    runtime.push(static_cast<Interpreter::Type_Integer>(factions().getRelation(actor, other).mCombat));
                }
            };

            // ---- the player's standing with a faction

            template <std::uint32_t flag>
            class OpSetPlayerFlag : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId faction = popRecord(runtime);
                    const int value = popInteger(runtime);
                    factions().setFlag(faction, flag, value != 0);
                }
            };

            template <std::uint32_t flag>
            class OpGetPlayerFlag : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId faction = popRecord(runtime);
                    runtime.push(factions().getFlag(faction, flag) ? 1 : 0);
                }
            };

            class OpClearFactionPlayerEnemyFlag : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId faction = popRecord(runtime);
                    factions().setFlag(faction, Flag::PCEnemy, false);
                }
            };

            template <class Target>
            class OpGetActorFactionPlayerEnemy : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    runtime.push(factions().getRelation(actor, player()).mFromCrime ? 1 : 0);
                }
            };

            /// Crimes are not modelled yet: nobody is an enemy through a crime.
            template <class Target>
            class OpGetActorCrimePlayerEnemy : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    Target()(runtime);
                    reportOnce("GetActorCrimePlayerEnemy",
                        "Fallout script: GetActorCrimePlayerEnemy answers 0, crimes are not modelled yet");
                    runtime.push(0);
                }
            };

            template <class Target, bool major>
            class OpGetCrimeCount : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    runtime.push(factions().getCrimeCount(actor, major));
                }
            };

            /// The game raises the alarm: the actor's (or the given faction's)
            /// members turn on the player. There is no FNV combat AI to act on it;
            /// the call is logged.
            template <class Target>
            class OpSendAssaultAlarm : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    std::string args;
                    for (unsigned int i = 0; i < arg0; ++i)
                    {
                        args += " " + std::string(runtime.getStringLiteral(runtime[0].mInteger));
                        runtime.pop();
                    }
                    Log(Debug::Info) << "Fallout script: SendAssaultAlarm" << args << " on "
                                     << (actor.isEmpty() ? std::string("nothing")
                                                         : ESM::RefId(actor.getCellRef().getRefNum()).toDebugString())
                                     << " not acted on: no FNV combat AI yet (" << origin(runtime) << ")";
                }
            };

            template <class Target>
            class OpSendTrespassAlarm : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    Target()(runtime);
                    const std::string name(runtime.getStringLiteral(runtime[0].mInteger));
                    runtime.pop();
                    Log(Debug::Info) << "Fallout script: SendTrespassAlarm " << name
                                     << " not acted on: no FNV combat AI yet (" << origin(runtime) << ")";
                }
            };

            // ---- reputation

            /// The game's script commands refuse a side outside 0 and 1 (and a
            /// threshold mode outside 0 to 2); here the call does nothing and
            /// says so.
            bool sideOk(Interpreter::Runtime& runtime, std::string_view function, int side, int highest = 1)
            {
                if (side >= 0 && side <= highest)
                    return true;
                Log(Debug::Warning) << "Fallout script: " << function << " with " << side
                                    << " ignored, the game takes 0 to " << highest << " (" << origin(runtime) << ")";
                return false;
            }

            template <FalloutFactions::ReputationCall call, bool exact>
            class OpChangeReputation : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId reputation = popRecord(runtime);
                    const int side = popInteger(runtime);
                    const float value = exact ? popFloat(runtime) : static_cast<float>(popInteger(runtime));
                    if (!sideOk(runtime, "reputation change", side))
                        return;
                    if (factions().findReputation(reputation) == nullptr)
                    {
                        Log(Debug::Warning)
                            << "Fallout script: " << reputation << " is not a reputation (" << origin(runtime) << ")";
                        return;
                    }
                    factions().changeReputation(reputation, call, side, value);
                }
            };

            enum class ReputationQuery
            {
                Value,
                Fraction,
                Threshold,
            };

            template <ReputationQuery query>
            class OpGetReputation : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId id = popRecord(runtime);
                    const int argument = popInteger(runtime);
                    const FalloutFaction::Reputation* reputation = factions().findReputation(id);
                    const bool ok = sideOk(runtime,
                        query == ReputationQuery::Threshold ? "GetReputationThreshold" : "GetReputation", argument,
                        query == ReputationQuery::Threshold ? 2 : 1);
                    if constexpr (query == ReputationQuery::Threshold)
                    {
                        runtime.push(static_cast<Interpreter::Type_Integer>(reputation == nullptr || !ok
                                ? 0
                                : reputation->getThreshold(argument, factions().getReputationSettings())));
                    }
                    else
                    {
                        float value = 0.f;
                        if (reputation != nullptr && ok)
                        {
                            const FalloutFaction::Side side = FalloutFaction::toSide(argument);
                            value = query == ReputationQuery::Value ? reputation->getValue(side)
                                                                    : reputation->getFraction(side);
                        }
                        runtime.push(value);
                    }
                }
            };

            // ---- console

            FalloutScripts& scripts()
            {
                return MWBase::Environment::get().getScriptManager()->getFalloutScripts();
            }

            ESM::RefId resolveRecord(std::string_view name)
            {
                if (name.size() > 2 && name[0] == '0' && (name[1] == 'x' || name[1] == 'X'))
                {
                    std::uint32_t value = 0;
                    const auto [end, error] = std::from_chars(name.data() + 2, name.data() + name.size(), value, 16);
                    if (error != std::errc() || end != name.data() + name.size())
                        return {};
                    return ESM::RefId::formIdRefId(ESM::FormId::fromUint32(value));
                }
                return scripts().resolveName(name);
            }

            MWWorld::Ptr resolveReference(std::string_view name)
            {
                const ESM::RefId record = resolveRecord(name);
                return record.empty() ? MWWorld::Ptr() : scripts().findReference(record);
            }

            void report(Interpreter::Runtime& runtime, const std::string& text)
            {
                runtime.getContext().report(text);
                Log(Debug::Info) << text;
            }

            std::string popString(Interpreter::Runtime& runtime)
            {
                std::string value(runtime.getStringLiteral(runtime[0].mInteger));
                runtime.pop();
                return value;
            }

            /// `fnvfactions <ref>`: a reference's factions, ranks and changes.
            class OpFactions : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string name = popString(runtime);
                    const MWWorld::Ptr ptr = resolveReference(name);
                    if (ptr.isEmpty())
                    {
                        report(runtime, "fnvfactions: " + name + " is not a loaded reference");
                        return;
                    }
                    report(runtime, "fnvfactions " + name + ": " + factions().describeActor(ptr));
                }
            };

            /// `fnvfaction <faction>`: its flags and reactions now.
            class OpFactionState : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string name = popString(runtime);
                    report(runtime, "fnvfaction " + name + ": " + factions().describeFaction(resolveRecord(name)));
                }
            };

            /// `fnvfactioncall <ref|faction> <call> <faction> <value>`: one of
            /// addtofaction, removefromfaction, removefromallfactions,
            /// setfactionrank, modfactionrank (on a reference), setenemy,
            /// setally, setreaction (between two factions), setpcenemy,
            /// setpcexpelled (the first name a faction, the value 0 or 1).
            class OpFactionCall : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string first = popString(runtime);
                    const std::string call = Misc::StringUtils::lowerCase(popString(runtime));
                    const std::string second = popString(runtime);
                    const int value = popInteger(runtime);
                    const ESM::RefId faction = resolveRecord(second);
                    FalloutFactions& all = factions();
                    if (call == "setenemy" || call == "setally" || call == "setreaction")
                    {
                        const ESM::RefId from = resolveRecord(first);
                        if (call == "setenemy")
                            all.setEnemy(from, faction, value != 0, value != 0);
                        else if (call == "setally")
                            all.setAlly(from, faction, value != 0, value != 0);
                        else
                            all.setReaction(from, faction, value);
                        report(runtime, "fnvfactioncall " + call + ": " + all.describeFaction(from));
                        return;
                    }
                    if (call == "setpcenemy" || call == "setpcexpelled")
                    {
                        const ESM::RefId target = resolveRecord(first);
                        all.setFlag(target, call == "setpcenemy" ? Flag::PCEnemy : Flag::PCExpelled, value != 0);
                        report(runtime, "fnvfactioncall " + call + ": " + all.describeFaction(target));
                        return;
                    }
                    const MWWorld::Ptr ptr = resolveReference(first);
                    if (!FalloutFactions::hasFactions(ptr))
                    {
                        report(runtime, "fnvfactioncall: " + first + " is not a loaded FNV actor");
                        return;
                    }
                    if (call == "addtofaction")
                        all.addToFaction(ptr, faction, value);
                    else if (call == "removefromfaction")
                        all.removeFromFaction(ptr, faction);
                    else if (call == "removefromallfactions")
                        all.removeFromAllFactions(ptr);
                    else if (call == "setfactionrank")
                        all.setFactionRank(ptr, faction, value);
                    else if (call == "modfactionrank")
                        all.modFactionRank(ptr, faction, value);
                    else
                    {
                        report(runtime, "fnvfactioncall: " + call + " is not a known call");
                        return;
                    }
                    report(runtime,
                        "fnvfactioncall " + first + " " + call + " " + second + " " + std::to_string(value)
                            + ": in faction " + std::to_string(all.isInFaction(ptr, faction) ? 1 : 0)
                            + ", GetFactionRank " + std::to_string(all.getFactionRank(ptr, faction)) + "; "
                            + all.describeActor(ptr));
                }
            };

            class OpReputations : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    report(runtime, "fnvreputations: " + factions().describeReputations());
                }
            };

            /// `fnvrepcall <reputation> <call> <side> <value>`: addreputation,
            /// addreputationexact, removereputation, removereputationexact,
            /// setreputation; side 1 fame, 0 infamy.
            class OpReputationCall : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string name = popString(runtime);
                    const std::string call = Misc::StringUtils::lowerCase(popString(runtime));
                    const int side = static_cast<int>(popFloat(runtime));
                    const float value = popFloat(runtime);
                    using Call = FalloutFactions::ReputationCall;
                    std::optional<Call> which;
                    if (call == "addreputation")
                        which = Call::AddBump;
                    else if (call == "removereputation")
                        which = Call::RemoveBump;
                    else if (call == "addreputationexact")
                        which = Call::AddExact;
                    else if (call == "removereputationexact")
                        which = Call::RemoveExact;
                    else if (call == "setreputation")
                        which = Call::Set;
                    const ESM::RefId id = resolveRecord(name);
                    if (!which || factions().findReputation(id) == nullptr)
                    {
                        report(runtime, "fnvrepcall: " + name + " " + call + ": not a reputation or a known call");
                        return;
                    }
                    const FalloutFaction::ReputationChange change
                        = factions().changeReputation(id, *which, side, value);
                    const FalloutFaction::Reputation& reputation = *factions().findReputation(id);
                    const FalloutFaction::ReputationSettings& settings = factions().getReputationSettings();
                    report(runtime,
                        "fnvrepcall " + name + " " + call + " " + std::to_string(side) + " " + std::to_string(value)
                            + (change.mApplied ? "" : " (no change)") + ": fame "
                            + std::to_string(reputation.getValue(FalloutFaction::Side::Fame)) + " infamy "
                            + std::to_string(reputation.getValue(FalloutFaction::Side::Infamy)) + ", thresholds "
                            + std::to_string(reputation.getThreshold(0, settings)) + " "
                            + std::to_string(reputation.getThreshold(1, settings)) + " "
                            + std::to_string(reputation.getThreshold(2, settings)));
                }
            };

            /// `fnvfactionrelation <ref> <ref>`: GetFactionRelation of the first to the second.
            class OpFactionRelation : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string first = popString(runtime);
                    const std::string second = popString(runtime);
                    const MWWorld::Ptr a = resolveReference(first);
                    const MWWorld::Ptr b = resolveReference(second);
                    const FalloutFaction::ActorRelation relation = factions().getRelation(a, b);
                    report(runtime,
                        "fnvfactionrelation " + first + " -> " + second + ": "
                            + std::to_string(static_cast<int>(relation.mCombat))
                            + (relation.mFromCrime ? " (a faction has the player as an enemy)" : "")
                            + " [0 neutral, 1 enemy, 2 ally, 3 friend]");
                }
            };
        }
    }

    void installFalloutFactionOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutFactionOps;
        namespace Codes = Compiler::Fallout;
        using I = ImplicitTarget;
        using E = ExplicitTarget;

        interpreter.installSegment5<OpChangeMembership<I, Membership::Add>>(Codes::opcodeAddToFaction);
        interpreter.installSegment5<OpChangeMembership<E, Membership::Add>>(Codes::opcodeAddToFactionExplicit);
        interpreter.installSegment5<OpChangeMembership<I, Membership::Remove>>(Codes::opcodeRemoveFromFaction);
        interpreter.installSegment5<OpChangeMembership<E, Membership::Remove>>(Codes::opcodeRemoveFromFactionExplicit);
        interpreter.installSegment5<OpChangeMembership<I, Membership::RemoveAll>>(Codes::opcodeRemoveFromAllFactions);
        interpreter.installSegment5<OpChangeMembership<E, Membership::RemoveAll>>(
            Codes::opcodeRemoveFromAllFactionsExplicit);
        interpreter.installSegment5<OpChangeMembership<I, Membership::SetRank>>(Codes::opcodeSetFactionRank);
        interpreter.installSegment5<OpChangeMembership<E, Membership::SetRank>>(Codes::opcodeSetFactionRankExplicit);
        interpreter.installSegment5<OpChangeMembership<I, Membership::ModRank>>(Codes::opcodeModFactionRank);
        interpreter.installSegment5<OpChangeMembership<E, Membership::ModRank>>(Codes::opcodeModFactionRankExplicit);
        interpreter.installSegment5<OpGetFactionRank<I>>(Codes::opcodeGetFactionRank);
        interpreter.installSegment5<OpGetFactionRank<E>>(Codes::opcodeGetFactionRankExplicit);
        interpreter.installSegment5<OpGetInFaction<I>>(Codes::opcodeGetInFaction);
        interpreter.installSegment5<OpGetInFaction<E>>(Codes::opcodeGetInFactionExplicit);
        interpreter.installSegment5<OpGetPCInFaction>(Codes::opcodeGetPCInFaction);

        interpreter.installSegment5<OpGetFactionReaction>(Codes::opcodeGetFactionReaction);
        interpreter.installSegment5<OpChangeFactionReaction<false>>(Codes::opcodeSetFactionReaction);
        interpreter.installSegment5<OpChangeFactionReaction<true>>(Codes::opcodeModFactionReaction);
        interpreter.installSegment5<OpGetFactionRelation<I>>(Codes::opcodeGetFactionRelation);
        interpreter.installSegment5<OpGetFactionRelation<E>>(Codes::opcodeGetFactionRelationExplicit);
        interpreter.installSegment5<OpGetFactionCombatReaction>(Codes::opcodeGetFactionCombatReaction);
        interpreter.installSegment5<OpSameFaction<I>>(Codes::opcodeSameFaction);
        interpreter.installSegment5<OpSameFaction<E>>(Codes::opcodeSameFactionExplicit);
        interpreter.installSegment5<OpSameFactionAsPC<I>>(Codes::opcodeSameFactionAsPC);
        interpreter.installSegment5<OpSameFactionAsPC<E>>(Codes::opcodeSameFactionAsPCExplicit);
        interpreter.installSegment5<OpGetFactionRankDifference<I>>(Codes::opcodeGetFactionRankDifference);
        interpreter.installSegment5<OpGetFactionRankDifference<E>>(Codes::opcodeGetFactionRankDifferenceExplicit);
        interpreter.installSegment3<OpSetCombat<false>>(Codes::opcodeSetEnemy);
        interpreter.installSegment3<OpSetCombat<true>>(Codes::opcodeSetAlly);

        interpreter.installSegment5<OpSetPlayerFlag<Flag::PCEnemy>>(Codes::opcodeSetPCEnemyofFaction);
        interpreter.installSegment5<OpGetPlayerFlag<Flag::PCEnemy>>(Codes::opcodeGetPCEnemyofFaction);
        interpreter.installSegment5<OpClearFactionPlayerEnemyFlag>(Codes::opcodeClearFactionPlayerEnemyFlag);
        interpreter.installSegment5<OpSetPlayerFlag<Flag::PCExpelled>>(Codes::opcodeSetPCExpelled);
        interpreter.installSegment5<OpGetPlayerFlag<Flag::PCExpelled>>(Codes::opcodeGetPCExpelled);
        interpreter.installSegment5<OpSetPlayerFlag<Flag::PCAttacked>>(Codes::opcodeSetPCFactionAttack);
        interpreter.installSegment5<OpGetPlayerFlag<Flag::PCAttacked>>(Codes::opcodeGetPCFactionAttack);
        interpreter.installSegment5<OpSetPlayerFlag<Flag::PCMurder>>(Codes::opcodeSetPCFactionMurder);
        interpreter.installSegment5<OpGetPlayerFlag<Flag::PCMurder>>(Codes::opcodeGetPCFactionMurder);
        interpreter.installSegment5<OpGetActorFactionPlayerEnemy<I>>(Codes::opcodeGetActorFactionPlayerEnemy);
        interpreter.installSegment5<OpGetActorFactionPlayerEnemy<E>>(Codes::opcodeGetActorFactionPlayerEnemyExplicit);
        interpreter.installSegment5<OpGetActorCrimePlayerEnemy<I>>(Codes::opcodeGetActorCrimePlayerEnemy);
        interpreter.installSegment5<OpGetActorCrimePlayerEnemy<E>>(Codes::opcodeGetActorCrimePlayerEnemyExplicit);
        interpreter.installSegment5<OpGetCrimeCount<I, true>>(Codes::opcodeGetMajorCrimeCount);
        interpreter.installSegment5<OpGetCrimeCount<E, true>>(Codes::opcodeGetMajorCrimeCountExplicit);
        interpreter.installSegment5<OpGetCrimeCount<I, false>>(Codes::opcodeGetMinorCrimeCount);
        interpreter.installSegment5<OpGetCrimeCount<E, false>>(Codes::opcodeGetMinorCrimeCountExplicit);
        interpreter.installSegment3<OpSendAssaultAlarm<I>>(Codes::opcodeSendAssaultAlarm);
        interpreter.installSegment3<OpSendAssaultAlarm<E>>(Codes::opcodeSendAssaultAlarmExplicit);
        interpreter.installSegment5<OpSendTrespassAlarm<I>>(Codes::opcodeSendTrespassAlarm);
        interpreter.installSegment5<OpSendTrespassAlarm<E>>(Codes::opcodeSendTrespassAlarmExplicit);

        using Call = FalloutFactions::ReputationCall;
        interpreter.installSegment5<OpChangeReputation<Call::AddBump, false>>(Codes::opcodeAddReputation);
        interpreter.installSegment5<OpChangeReputation<Call::AddExact, true>>(Codes::opcodeAddReputationExact);
        interpreter.installSegment5<OpChangeReputation<Call::RemoveBump, false>>(Codes::opcodeRemoveReputation);
        interpreter.installSegment5<OpChangeReputation<Call::RemoveExact, true>>(Codes::opcodeRemoveReputationExact);
        interpreter.installSegment5<OpChangeReputation<Call::Set, true>>(Codes::opcodeSetReputation);
        interpreter.installSegment5<OpGetReputation<ReputationQuery::Value>>(Codes::opcodeGetReputation);
        interpreter.installSegment5<OpGetReputation<ReputationQuery::Fraction>>(Codes::opcodeGetReputationPct);
        interpreter.installSegment5<OpGetReputation<ReputationQuery::Threshold>>(Codes::opcodeGetReputationThreshold);
    }

    void installFalloutFactionDebugOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutFactionOps;
        namespace Codes = Compiler::FalloutDebug;
        interpreter.installSegment5<OpFactions>(Codes::opcodeFactions);
        interpreter.installSegment5<OpFactionState>(Codes::opcodeFactionState);
        interpreter.installSegment5<OpFactionCall>(Codes::opcodeFactionCall);
        interpreter.installSegment5<OpReputations>(Codes::opcodeReputations);
        interpreter.installSegment5<OpReputationCall>(Codes::opcodeReputationCall);
        interpreter.installSegment5<OpFactionRelation>(Codes::opcodeFactionRelation);
    }
}
