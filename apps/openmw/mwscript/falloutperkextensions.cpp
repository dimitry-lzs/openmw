#include "falloutperkextensions.hpp"

#include <charconv>
#include <set>
#include <string>

#include <components/compiler/locals.hpp>
#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm/formid.hpp>
#include <components/esm4/loadperk.hpp>
#include <components/falloutav/actorvalue.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/falloutactorvalues.hpp"
#include "../mwmechanics/falloutperks.hpp"

#include "../mwworld/cellref.hpp"
#include "../mwworld/ptr.hpp"

#include "falloutinterpretercontext.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace FalloutPerkOps
    {
        namespace
        {
            using MWMechanics::FalloutPerks;

            FalloutPerks& perks()
            {
                return FalloutPerks::get();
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

            void reportOnce(std::string_view key, const std::string& message)
            {
                static std::set<std::string, std::less<>> reported;
                if (reported.insert(std::string(key)).second)
                    Log(Debug::Warning) << message;
            }

            std::string origin(Interpreter::Runtime& runtime)
            {
                return context(runtime).getScripts().describe(context(runtime).getInstance());
            }

            /// A 'c' argument naming a record: an editor id, or a `ref` local
            /// holding a FormId.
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
                reportOnce(name, "Fallout script: " + name + " names no record (" + origin(runtime) + ")");
                return {};
            }

            int popInteger(Interpreter::Runtime& runtime)
            {
                const int value = runtime[0].mInteger;
                runtime.pop();
                return value;
            }

            std::optional<int> popActorValue(Interpreter::Runtime& runtime)
            {
                const std::string name(runtime.getStringLiteral(runtime[0].mInteger));
                runtime.pop();
                const std::optional<int> code = MWMechanics::FalloutActorValues::findCode(name);
                if (!code)
                    reportOnce(name, "Fallout script: " + name + " is not an actor value");
                return code;
            }

            /// The optional companion flag of AddPerk, RemovePerk and HasPerk.
            bool popCompanion(Interpreter::Runtime& runtime, unsigned int optional)
            {
                bool companion = false;
                for (unsigned int i = 0; i < optional; ++i)
                {
                    const int value = popInteger(runtime);
                    if (i == 0)
                        companion = value != 0;
                }
                return companion;
            }

            std::string describe(const MWWorld::Ptr& ptr)
            {
                if (ptr.isEmpty())
                    return "nothing";
                if (ptr == MWBase::Environment::get().getWorld()->getPlayerPtr())
                    return "the player";
                return ESM::RefId(ptr.getCellRef().getRefNum()).toDebugString();
            }

            /// AddPerk <perk> [companion]: one rank more for the player. On
            /// anyone else it does nothing, as in the original.
            template <class Target>
            class OpAddPerk : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    const ESM::RefId perk = popRecord(runtime);
                    const bool companion = popCompanion(runtime, arg0);
                    if (perk.empty())
                        return;
                    const int rank = perks().addPerk(actor, perk, companion);
                    if (rank == 0)
                        Log(Debug::Info) << "Fallout script: AddPerk " << perk.toDebugString() << " on "
                                         << describe(actor) << " does nothing: only the player holds perks ("
                                         << origin(runtime) << ")";
                }
            };

            template <class Target>
            class OpRemovePerk : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    const ESM::RefId perk = popRecord(runtime);
                    const bool companion = popCompanion(runtime, arg0);
                    if (!perk.empty())
                        perks().removePerk(actor, perk, companion);
                }
            };

            template <class Target>
            class OpHasPerk : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    const ESM::RefId perk = popRecord(runtime);
                    const bool companion = popCompanion(runtime, arg0);
                    const bool has = !perk.empty() && perks().hasPerk(actor, perk, companion);
                    runtime.push(static_cast<Interpreter::Type_Integer>(has ? 1 : 0));
                }
            };

            /// SetPlayerTagSkill <skill> <slot>: the player's, whoever the
            /// script runs on.
            template <class Target>
            class OpSetPlayerTagSkill : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    Target()(runtime);
                    const std::optional<int> skill = popActorValue(runtime);
                    const int slot = popInteger(runtime);
                    if (!skill || !perks().setTagSkillSlot(slot, *skill))
                        Log(Debug::Info) << "Fallout script: SetPlayerTagSkill " << slot
                                         << " ignored: not a skill or not a slot 0-3 (" << origin(runtime) << ")";
                }
            };

            template <class Target>
            class OpIsPlayerTagSkill : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    Target()(runtime);
                    const std::optional<int> skill = popActorValue(runtime);
                    runtime.push(static_cast<Interpreter::Type_Integer>(skill && perks().isTagSkill(*skill) ? 1 : 0));
                }
            };

            /// AddSPECIALPoints and AddTagSkills open the character menu with
            /// points to add; the menu belongs to the character menus, which
            /// read the request from the perks runtime.
            template <class Target, FalloutPerks::CharGenRequest::Kind kind>
            class OpCharGenRequest : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    Target()(runtime);
                    FalloutPerks::CharGenRequest request;
                    request.mKind = kind;
                    request.mPoints = popInteger(runtime);
                    request.mAdd = true;
                    perks().requestCharGenMenu(request);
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
                if (Misc::StringUtils::ciEqual(name, "player") || Misc::StringUtils::ciEqual(name, "playerref"))
                    return MWBase::Environment::get().getWorld()->getPlayerPtr();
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

            /// `fnvperks <ref>`: perks, ranks, entries in effect, tag skills,
            /// the pending level-up.
            class OpPerks : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string name = popString(runtime);
                    const MWWorld::Ptr ptr = resolveReference(name);
                    if (ptr.isEmpty())
                    {
                        report(runtime, "fnvperks: " + name + " is not a loaded reference");
                        return;
                    }
                    report(runtime, "fnvperks " + name + ": " + perks().describe(ptr));
                }
            };

            /// `fnvperkchoices <levelup|trait>`: every perk of the menu with
            /// whether the player could take it now, and why not.
            class OpPerkChoices : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string menu = Misc::StringUtils::lowerCase(popString(runtime));
                    report(runtime, "fnvperkchoices " + menu + ": " + perks().describeChoices(menu == "trait"));
                }
            };

            /// `fnvperkcall <ref> <add|remove|setrank|addcompanion|removecompanion> <perk> <rank>`.
            class OpPerkCall : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string name = popString(runtime);
                    const std::string call = Misc::StringUtils::lowerCase(popString(runtime));
                    const std::string perkName = popString(runtime);
                    const int value = popInteger(runtime);
                    const MWWorld::Ptr ptr = resolveReference(name);
                    const ESM::RefId perk = resolveRecord(perkName);
                    if (perks().findPerk(perk) == nullptr)
                    {
                        report(runtime, "fnvperkcall: " + perkName + " is not a perk");
                        return;
                    }
                    if (call == "add")
                        perks().addPerk(ptr, perk);
                    else if (call == "addcompanion")
                        perks().addPerk(ptr, perk, true);
                    else if (call == "remove")
                        perks().removePerk(ptr, perk);
                    else if (call == "removecompanion")
                        perks().removePerk(ptr, perk, true);
                    else if (call == "setrank")
                        perks().setRank(ptr, perk, value);
                    else
                    {
                        report(runtime, "fnvperkcall: " + call + " is not a known call");
                        return;
                    }
                    report(runtime,
                        "fnvperkcall " + name + " " + call + " " + perkName + ": rank "
                            + std::to_string(perks().getRank(ptr, perk)) + ", HasPerk "
                            + std::to_string(perks().hasPerk(ptr, perk) ? 1 : 0) + ", companion rank "
                            + std::to_string(perks().getRank(ptr, perk, true)));
                }
            };

            /// `fnvperkentry <ref> <entry point> <value>`: the value after the
            /// perks, entry by entry.
            class OpPerkEntryPoint : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string name = popString(runtime);
                    const int entryPoint = popInteger(runtime);
                    const float value = runtime[0].mFloat;
                    runtime.pop();
                    const MWWorld::Ptr ptr = resolveReference(name);
                    report(runtime, "fnvperkentry " + name + ": " + perks().describeEntryPoint(entryPoint, ptr, value));
                }
            };

            /// `fnvlevelup show - 0`, or `fnvlevelup <perk|-> <skill|-> <points>`
            /// to complete the pending level-up.
            class OpLevelUp : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string perkName = popString(runtime);
                    const std::string skillName = popString(runtime);
                    const int points = popInteger(runtime);
                    if (Misc::StringUtils::ciEqual(perkName, "show"))
                    {
                        const auto pending = perks().getPendingLevelUp();
                        if (!pending)
                            report(runtime, "fnvlevelup: no level-up pending");
                        else
                            report(runtime,
                                "fnvlevelup: level " + std::to_string(pending->mLevelUp.mLevel) + ", "
                                    + std::to_string(pending->mLevelUp.mSkillPoints) + " skill points, "
                                    + (pending->mLevelUp.mPerkDue ? "a perk due" : "no perk") + ", "
                                    + std::to_string(pending->mQueued) + " waiting");
                        return;
                    }
                    FalloutPerks::LevelUpChoices choices;
                    if (perkName != "-")
                        choices.mPerk = resolveRecord(perkName);
                    if (skillName != "-")
                    {
                        const std::optional<int> skill = MWMechanics::FalloutActorValues::findCode(skillName);
                        if (!skill)
                        {
                            report(runtime, "fnvlevelup: " + skillName + " is not an actor value");
                            return;
                        }
                        choices.mSkillPoints.emplace_back(*skill, points);
                    }
                    std::string error;
                    if (!perks().completeLevelUp(choices, error))
                        report(runtime, "fnvlevelup: " + error);
                    else
                        report(runtime,
                            "fnvlevelup: done; "
                                + perks().describe(MWBase::Environment::get().getWorld()->getPlayerPtr()));
                }
            };

            /// `fnvtagskill <skill> <0|1>`: untag or tag, as the menus do.
            class OpTagSkill : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string skillName = popString(runtime);
                    const int tagged = popInteger(runtime);
                    const std::optional<int> skill = MWMechanics::FalloutActorValues::findCode(skillName);
                    if (!skill || !perks().setTagSkill(*skill, tagged != 0))
                    {
                        report(runtime, "fnvtagskill: " + skillName + " not changed (not a skill, or no free slot)");
                        return;
                    }
                    const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
                    report(runtime,
                        "fnvtagskill " + skillName + " " + std::to_string(tagged) + ": tag skills "
                            + std::to_string(perks().getTagSkillCount()) + ", " + skillName + " base "
                            + std::to_string(MWMechanics::FalloutActorValues::getBase(player, *skill)) + " current "
                            + std::to_string(MWMechanics::FalloutActorValues::getCurrent(player, *skill)));
                }
            };
        }
    }

    void installFalloutPerkOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutPerkOps;
        namespace Codes = Compiler::Fallout;
        using I = ImplicitTarget;
        using E = ExplicitTarget;
        using Kind = FalloutPerks::CharGenRequest::Kind;

        interpreter.installSegment3<OpAddPerk<I>>(Codes::opcodeAddPerk);
        interpreter.installSegment3<OpAddPerk<E>>(Codes::opcodeAddPerkExplicit);
        interpreter.installSegment3<OpRemovePerk<I>>(Codes::opcodeRemovePerk);
        interpreter.installSegment3<OpRemovePerk<E>>(Codes::opcodeRemovePerkExplicit);
        interpreter.installSegment3<OpHasPerk<I>>(Codes::opcodeHasPerk);
        interpreter.installSegment3<OpHasPerk<E>>(Codes::opcodeHasPerkExplicit);
        interpreter.installSegment5<OpSetPlayerTagSkill<I>>(Codes::opcodeSetPlayerTagSkill);
        interpreter.installSegment5<OpSetPlayerTagSkill<E>>(Codes::opcodeSetPlayerTagSkillExplicit);
        interpreter.installSegment5<OpIsPlayerTagSkill<I>>(Codes::opcodeIsPlayerTagSkill);
        interpreter.installSegment5<OpIsPlayerTagSkill<E>>(Codes::opcodeIsPlayerTagSkillExplicit);
        interpreter.installSegment5<OpCharGenRequest<I, Kind::Special>>(Codes::opcodeAddSpecialPoints);
        interpreter.installSegment5<OpCharGenRequest<E, Kind::Special>>(Codes::opcodeAddSpecialPointsExplicit);
        interpreter.installSegment5<OpCharGenRequest<I, Kind::TagSkills>>(Codes::opcodeAddTagSkills);
        interpreter.installSegment5<OpCharGenRequest<E, Kind::TagSkills>>(Codes::opcodeAddTagSkillsExplicit);
    }

    void installFalloutPerkDebugOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutPerkOps;
        namespace Codes = Compiler::FalloutDebug;
        interpreter.installSegment5<OpPerks>(Codes::opcodePerks);
        interpreter.installSegment5<OpPerkChoices>(Codes::opcodePerkChoices);
        interpreter.installSegment5<OpPerkCall>(Codes::opcodePerkCall);
        interpreter.installSegment5<OpPerkEntryPoint>(Codes::opcodePerkEntryPoint);
        interpreter.installSegment5<OpLevelUp>(Codes::opcodeLevelUp);
        interpreter.installSegment5<OpTagSkill>(Codes::opcodeTagSkill);
    }
}
