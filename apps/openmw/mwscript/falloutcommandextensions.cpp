#include "falloutcommandextensions.hpp"

#include <charconv>
#include <cmath>
#include <string>
#include <variant>
#include <vector>

#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm/formid.hpp>
#include <components/esm4/loadacti.hpp>
#include <components/esm4/loadcont.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loaddoor.hpp>
#include <components/esm4/loadgmst.hpp>
#include <components/esm4/loadidle.hpp>
#include <components/esm4/loadlvlc.hpp>
#include <components/esm4/loadlvln.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadsoun.hpp>
#include <components/esm4/loadterm.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>
#include <components/misc/rng.hpp>
#include <components/misc/strings/lower.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/inputmanager.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/soundmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwclass/esm4base.hpp"

#include "../mwmechanics/falloutactorvalues.hpp"
#include "../mwmechanics/falloutanimcommands.hpp"

#include "../mwworld/cellref.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/manualref.hpp"

#include "falloutcommands.hpp"
#include "falloutinterpretercontext.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace FalloutCommandOps
    {
        namespace
        {
            using namespace FalloutCommandRules;

            FalloutInterpreterContext& context(Interpreter::Runtime& runtime)
            {
                return static_cast<FalloutInterpreterContext&>(runtime.getContext());
            }

            FalloutScripts& scriptsOf(Interpreter::Runtime& runtime)
            {
                return context(runtime).getScripts();
            }

            FalloutCommandRuntime& commands(Interpreter::Runtime& runtime)
            {
                return scriptsOf(runtime).getCommands();
            }

            std::string where(Interpreter::Runtime& runtime)
            {
                return scriptsOf(runtime).describe(context(runtime).getInstance());
            }

            /// The target of an explicit call is a FormId on the stack (falloutextensions.cpp).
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

            std::vector<int> popIntegers(Interpreter::Runtime& runtime, unsigned int count)
            {
                std::vector<int> values;
                for (unsigned int i = 0; i < count; ++i)
                    values.push_back(popInteger(runtime));
                return values;
            }

            std::string nameOf(const MWWorld::Ptr& ptr)
            {
                if (ptr.isEmpty())
                    return "<none>";
                return ptr.getCellRef().getRefId().toDebugString() + " ref " + ptr.getCellRef().getRefNum().toString();
            }

            bool isPlayer(const MWWorld::Ptr& ptr)
            {
                return !ptr.isEmpty() && ptr == MWBase::Environment::get().getWorld()->getPlayerPtr();
            }

            /// The four kinds of form the game gives an open/close state
            /// (BGSOpenCloseForm::HasOpenCloseComponent 0x0047a490).
            bool opens(const MWWorld::Ptr& ptr)
            {
                const unsigned int type = ptr.getType();
                return type == ESM4::Door::sRecordId || type == ESM4::Activator::sRecordId
                    || type == ESM4::Container::sRecordId || type == ESM4::Terminal::sRecordId;
            }

            int levelOf(const MWWorld::Ptr& ptr)
            {
                // Not traced: the level a non-actor places levelled lists at.
                // The player's, as anything placed is placed for the player.
                const MWWorld::Ptr actor
                    = ptr.getClass().isActor() ? ptr : MWBase::Environment::get().getWorld()->getPlayerPtr();
                return MWMechanics::FalloutActorValues::getLevel(actor);
            }

            /// The base PlaceAtMe creates for \a record: the record itself, or
            /// what a levelled creature or character list gives at \a level
            /// (the original resolves the list at the placer's level).
            ESM::RefId placeableBase(const MWWorld::ESMStore& store, const ESM::RefId& record, int level)
            {
                using MWClass::ESM4Impl::resolveLevelled;
                switch (store.find(record))
                {
                    case ESM::REC_LVLC4:
                        if (const ESM4::Creature* creature
                            = resolveLevelled<ESM4::LevelledCreature, ESM4::Creature>(record, level))
                            return creature->mId;
                        return {};
                    case ESM::REC_LVLN4:
                        if (const ESM4::Npc* npc = resolveLevelled<ESM4::LevelledNpc, ESM4::Npc>(record, level))
                            return npc->mId;
                        return {};
                    default:
                        return record;
                }
            }
        }

        /// PlaceAtMe's work, shared with the console: \return the last
        /// reference placed, empty when nothing was.
        MWWorld::Ptr placeAtMe(FalloutScripts& scripts, const MWWorld::Ptr& placer, const ESM::RefId& record, int count,
            int distance, int direction, std::string& why)
        {
            if (placer.isEmpty() || placer.getCell() == nullptr)
            {
                why = "no reference to place at";
                return {};
            }
            if (record.empty())
            {
                why = "the name is no record this engine loads (explosions and projectiles are not)";
                return {};
            }
            const MWWorld::ESMStore& store = scripts.getStore();
            const ESM::RefId base = placeableBase(store, record, levelOf(placer));
            if (base.empty())
            {
                why = "the levelled list gives nothing at this level";
                return {};
            }
            const ESM::Position& origin = placer.getRefData().getPosition();
            const osg::Vec3f centre = origin.asVec3() + placeOffset(origin.rot[2], distance, direction);
            // The ring starts at a random eighth of a turn, as the game's does.
            const int startEighth = Misc::Rng::rollDice(8);

            MWWorld::Ptr placed;
            for (int i = 0; i < std::max(count, 1); ++i)
            {
                MWWorld::Ptr baseObject;
                std::optional<MWWorld::ManualRef> ref;
                try
                {
                    ref.emplace(store, base);
                }
                catch (const std::exception& e)
                {
                    why = std::string("no object of that kind in this engine: ") + e.what();
                    return placed;
                }
                ESM::Position position = origin;
                // Not done: the game's ray test that keeps a ring spot out of
                // walls; the spot keeps the placer's height, as there.
                const osg::Vec3f spot = placeSpot(centre, i, startEighth);
                position.pos[0] = spot.x();
                position.pos[1] = spot.y();
                position.pos[2] = origin.pos[2];
                placed = MWBase::Environment::get().getWorld()->placeObject(ref->getPtr(), placer.getCell(), position);
            }
            return placed;
        }

        namespace
        {
            class OpExpressionError : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    // CExpression::Eval fails on operands left over, and
                    // ScriptRunner::EvaluateLine stops the script on the line.
                    Log(Debug::Warning) << "Fallout script " << where(runtime)
                                        << ": failed to evaluate an expression (operands left over); the script stops "
                                           "here, as the game's does";
                    runtime.setPC(-1);
                }
            };

            class OpAbs : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override { runtime.push(std::fabs(popFloat(runtime))); }
            };

            template <class Target, bool disable>
            class OpControls : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    Target()(runtime); // the controls are the player's whoever the call names
                    const std::uint8_t mask = controlMask(popIntegers(runtime, arg0), disable);
                    const std::uint8_t now = commands(runtime).changeControls(mask, disable);
                    Log(Debug::Info) << "Fallout script "
                                     << (disable ? "DisablePlayerControls" : "EnablePlayerControls") << " ("
                                     << where(runtime) << "): " << describeControls(now);
                }
            };

            template <class Target>
            class OpGetPlayerControlsDisabled : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    Target()(runtime);
                    const std::uint8_t mask = controlMask(popIntegers(runtime, arg0), false);
                    runtime.push(anyDisabled(commands(runtime).getDisabledControls(), mask) ? 1 : 0);
                }
            };

            template <class Target>
            class OpSetDestroyed : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const int value = popInteger(runtime);
                    if (ptr.isEmpty())
                        return;
                    commands(runtime).setDestroyed(ptr, value != 0);
                    Log(Debug::Info) << "Fallout script SetDestroyed " << value << " on " << nameOf(ptr) << " ("
                                     << where(runtime) << ")";
                }
            };

            template <class Target>
            class OpGetDestroyed : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    runtime.push(commands(runtime).isDestroyed(ptr) ? 1 : 0);
                }
            };

            template <class Target>
            class OpPlaceAtMe : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr placer = Target()(runtime);
                    const std::string name = popString(runtime);
                    const std::vector<int> optional = popIntegers(runtime, arg0);
                    const int count = optional.size() > 0 ? optional[0] : 1;
                    const int distance = optional.size() > 1 ? optional[1] : 0;
                    const int direction = optional.size() > 2 ? optional[2] : 0;

                    FalloutScripts& scripts = scriptsOf(runtime);
                    std::string why;
                    const MWWorld::Ptr placed
                        = placeAtMe(scripts, placer, scripts.resolveName(name), count, distance, direction, why);
                    if (placed.isEmpty())
                    {
                        if (commands(runtime).logOnce("placeatme " + name + why))
                            Log(Debug::Info) << "Fallout script PlaceAtMe " << name << ": nothing placed, " << why
                                             << " (" << where(runtime) << ")";
                        runtime.push(0);
                        return;
                    }
                    Log(Debug::Info) << "Fallout script PlaceAtMe " << name << " x" << count << " at " << nameOf(placer)
                                     << ": placed " << nameOf(placed) << " (" << where(runtime) << ")";
                    runtime.push(static_cast<Interpreter::Type_Integer>(
                        FalloutCommandRuntime::createdReferenceId(placed.getCellRef().getRefNum())));
                }
            };

            template <class Target>
            class OpRemoveMe : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    Target()(runtime);
                    popIntegers(runtime, arg0);
                    // The game removes the item whose script runs from the
                    // container holding it (Script::RemoveMeFunction
                    // 0x005b53d0). Items in inventories run no scripts here, so
                    // the call never has a container.
                    if (commands(runtime).logOnce("removeme"))
                        Log(Debug::Info)
                            << "Fallout script RemoveMe: no container (scripts of carried items do not run "
                               "in this engine) ("
                            << where(runtime) << ")";
                }
            };

            template <class Target>
            class OpMoveToMarkerWithFade : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    FalloutScripts& scripts = scriptsOf(runtime);
                    const std::string markerName = popString(runtime);
                    const MWWorld::Ptr marker = scripts.findReference(scripts.resolveName(markerName));
                    float offset[3] = { 0.f, 0.f, 0.f };
                    for (unsigned int i = 0; i < arg0; ++i)
                    {
                        const float value = popFloat(runtime);
                        if (i < 3)
                            offset[i] = value;
                    }
                    if (ptr.isEmpty() || marker.isEmpty() || marker.getCell() == nullptr)
                        return;
                    // The move MoveTo makes; the original fades an actor out
                    // and in around it (HighProcess::FadeOutAndMove), which
                    // this engine has no counterpart of.
                    const osg::Vec3f position
                        = marker.getRefData().getPosition().asVec3() + osg::Vec3f(offset[0], offset[1], offset[2]);
                    MWBase::Environment::get().getWorld()->moveObject(ptr, marker.getCell(), position, true, true);
                    Log(Debug::Info) << "Fallout script MoveToMarkerWithFade " << markerName << ": moved "
                                     << nameOf(ptr) << " (" << where(runtime) << ")";
                }
            };

            template <class Target>
            class OpSetOpenState : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const bool open = popInteger(runtime) != 0;
                    if (ptr.isEmpty() || !opens(ptr))
                        return;
                    FalloutCommandRuntime& state = commands(runtime);
                    if (!setOpenStateActs(state.getOpenState(ptr), open))
                        return;
                    state.setOpen(ptr, open);
                    std::string why;
                    const bool animated = MWMechanics::FalloutAnim::playGroup(ptr, open ? "open" : "close", 0, why);
                    Log(Debug::Info) << "Fallout script SetOpenState " << open << " on " << nameOf(ptr) << " ("
                                     << where(runtime) << ")" << (animated ? "" : "; not animated: " + why);
                }
            };

            template <class Target>
            class OpGetOpenState : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    if (ptr.isEmpty() || !opens(ptr))
                    {
                        runtime.push(0);
                        return;
                    }
                    runtime.push(static_cast<int>(commands(runtime).getOpenState(ptr)));
                }
            };

            template <class Target>
            class OpPlayGroup : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const std::string group = popString(runtime);
                    const std::vector<int> flags = popIntegers(runtime, arg0);
                    if (ptr.isEmpty())
                        return;
                    commands(runtime).setLastGroup(ptr, Misc::StringUtils::lowerCase(group));
                    std::string why;
                    if (!MWMechanics::FalloutAnim::playGroup(ptr, group, flags.empty() ? 0 : flags[0], why)
                        && commands(runtime).logOnce("playgroup " + nameOf(ptr) + group))
                        Log(Debug::Info) << "Fallout script PlayGroup " << group << " on " << nameOf(ptr)
                                         << ": not played, " << why << " (" << where(runtime) << ")";
                }
            };

            template <class Target>
            class OpIsAnimPlaying : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const std::string group = arg0 > 0 ? popString(runtime) : std::string();
                    runtime.push(!ptr.isEmpty() && MWMechanics::FalloutAnim::isAnimPlaying(ptr, group) ? 1 : 0);
                }
            };

            template <class Target>
            class OpPlayIdle : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const std::string name = popString(runtime);
                    FalloutScripts& scripts = scriptsOf(runtime);
                    const ESM::RefId id = scripts.resolveName(name);
                    const ESM4::IdleAnimation* idle = scripts.getStore().get<ESM4::IdleAnimation>().search(id);
                    if (ptr.isEmpty() || idle == nullptr)
                        return;
                    std::string why;
                    const bool played = MWMechanics::FalloutAnim::playIdle(ptr, *idle, why);
                    if (played)
                        commands(runtime).setLastIdle(ptr, id);
                    Log(Debug::Info) << "Fallout script PlayIdle " << name << " on " << nameOf(ptr)
                                     << (played ? ": playing " + MWMechanics::FalloutAnim::idleGroup(*idle)
                                                : ": not played, " + why)
                                     << " (" << where(runtime) << ")";
                }
            };

            ESM::RefId popSound(Interpreter::Runtime& runtime, std::string& name)
            {
                name = popString(runtime);
                FalloutScripts& scripts = scriptsOf(runtime);
                const ESM::RefId id = scripts.resolveName(name);
                if (scripts.getStore().get<ESM4::Sound>().search(id) == nullptr)
                    return {};
                return id;
            }

            template <class Target>
            class OpPlaySound : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    Target()(runtime);
                    std::string name;
                    const ESM::RefId sound = popSound(runtime, name);
                    popIntegers(runtime, arg0);
                    // Not positioned, whatever the call names
                    // (Script::PlaySoundFunction 0x005c21e0).
                    if (sound.empty())
                        return;
                    MWBase::Environment::get().getSoundManager()->playSound(sound, 1.f, 1.f);
                    Log(Debug::Verbose) << "Fallout script PlaySound " << name << " (" << where(runtime) << ")";
                }
            };

            template <class Target>
            class OpPlaySound3D : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    std::string name;
                    const ESM::RefId sound = popSound(runtime, name);
                    // Only a reference with 3D, and the sound follows it
                    // (Script::PlaySound3DFunction 0x005c22f0).
                    if (sound.empty() || ptr.isEmpty() || ptr.getRefData().getBaseNode() == nullptr)
                        return;
                    MWBase::Environment::get().getSoundManager()->playSound3D(ptr, sound, 1.f, 1.f);
                    Log(Debug::Verbose) << "Fallout script PlaySound3D " << name << " at " << nameOf(ptr) << " ("
                                        << where(runtime) << ")";
                }
            };

            enum class ActorFlag
            {
                Teammate,
                Unconscious,
                Ghost,
            };

            const char* flagName(ActorFlag flag)
            {
                switch (flag)
                {
                    case ActorFlag::Teammate:
                        return "SetPlayerTeammate";
                    case ActorFlag::Unconscious:
                        return "SetUnconscious";
                    case ActorFlag::Ghost:
                        return "SetGhost";
                }
                return "";
            }

            template <class Target, ActorFlag flag>
            class OpSetActorFlag : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const int value = popInteger(runtime);
                    // Actors only; the player is never its own teammate
                    // (Actor::SetPlayerTeammate 0x008bca90). SetGhost takes
                    // any value above 0 as on (Script::SetGhostFunction).
                    if (ptr.isEmpty() || !ptr.getClass().isActor() || isPlayer(ptr))
                        return;
                    FalloutCommandRuntime& state = commands(runtime);
                    switch (flag)
                    {
                        case ActorFlag::Teammate:
                            state.setTeammate(ptr, value != 0);
                            break;
                        case ActorFlag::Unconscious:
                            state.setUnconscious(ptr, value != 0);
                            break;
                        case ActorFlag::Ghost:
                            state.setGhost(ptr, value > 0);
                            break;
                    }
                    Log(Debug::Info) << "Fallout script " << flagName(flag) << " " << value << " on " << nameOf(ptr)
                                     << " (" << where(runtime) << ")";
                }
            };

            template <class Target, ActorFlag flag>
            class OpGetActorFlag : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    if (ptr.isEmpty() || !ptr.getClass().isActor())
                    {
                        runtime.push(0);
                        return;
                    }
                    const FalloutCommandRuntime& state = commands(runtime);
                    bool value = false;
                    switch (flag)
                    {
                        case ActorFlag::Teammate:
                            value = state.isTeammate(ptr);
                            break;
                        case ActorFlag::Unconscious:
                            value = state.isUnconscious(ptr);
                            break;
                        case ActorFlag::Ghost:
                            value = state.isGhost(ptr);
                            break;
                    }
                    runtime.push(value ? 1 : 0);
                }
            };

            class OpGetPlayerTeammateCount : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    runtime.push(commands(runtime).getTeammateCount());
                }
            };

            template <class Target>
            class OpGetIsID : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    FalloutScripts& scripts = scriptsOf(runtime);
                    const ESM::RefId wanted = scripts.resolveName(popString(runtime));
                    if (ptr.isEmpty() || wanted.empty())
                    {
                        runtime.push(0);
                        return;
                    }
                    // The base object of the reference (the condition function
                    // of the same name, Script::GetIsID 0x005c7bb0).
                    const ESM::RefId base = isPlayer(ptr) ? scripts.resolveName("player") : ptr.getCellRef().getRefId();
                    runtime.push(base == wanted ? 1 : 0);
                }
            };

            class OpGetGameSetting : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    FalloutScripts& scripts = scriptsOf(runtime);
                    const std::string name = popString(runtime);
                    const ESM4::GameSetting* setting
                        = scripts.getStore().get<ESM4::GameSetting>().search(scripts.resolveName(name));
                    // Integers and floats answer their value; a string setting,
                    // or none of that name, answers 0
                    // (Script::GetGameSettingFunction 0x005be900).
                    float value = 0.f;
                    if (setting != nullptr)
                        std::visit(
                            [&](const auto& data) {
                                using T = std::decay_t<decltype(data)>;
                                if constexpr (
                                    std::is_same_v<T,
                                        float> || std::is_same_v<T, std::int32_t> || std::is_same_v<T, std::uint32_t> || std::is_same_v<T, bool>)
                                    value = static_cast<float>(data);
                            },
                            setting->mData);
                    runtime.push(value);
                }
            };

            class OpShowMap : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    FalloutScripts& scripts = scriptsOf(runtime);
                    const std::string marker = popString(runtime);
                    popIntegers(runtime, arg0);
                    commands(runtime).showMapMarker(scripts.resolveName(marker));
                    Log(Debug::Info) << "Fallout script ShowMap " << marker
                                     << ": recorded (no world map in this engine yet) (" << where(runtime) << ")";
                }
            };

            class OpEnableFastTravel : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const std::vector<int> values = popIntegers(runtime, arg0);
                    const bool enabled = values.empty() || values[0] != 0;
                    commands(runtime).setFastTravel(enabled);
                    Log(Debug::Info) << "Fallout script EnableFastTravel " << enabled
                                     << ": recorded (no fast travel in this engine yet) (" << where(runtime) << ")";
                }
            };

            class OpSwapTexture : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string target = popString(runtime);
                    const std::string node = popString(runtime);
                    const std::string texture = popString(runtime);
                    if (commands(runtime).logOnce("swaptexture " + target + texture))
                        Log(Debug::Info) << "Fallout script SwapTexture " << target << " " << node << " " << texture
                                         << ": not done (texture swaps are not implemented) (" << where(runtime) << ")";
                }
            };

            // Console read-back. The console runs in the Morrowind dialect, so
            // these reach the runtime through the script manager.
            FalloutScripts& consoleScripts()
            {
                return MWBase::Environment::get().getScriptManager()->getFalloutScripts();
            }

            MWWorld::Ptr resolveReference(std::string_view name)
            {
                FalloutScripts& scripts = consoleScripts();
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
                    record = scripts.resolveName(name);
                return record.empty() ? MWWorld::Ptr() : scripts.findReference(record);
            }

            void report(Interpreter::Runtime& runtime, const std::string& text)
            {
                runtime.getContext().report(text);
                Log(Debug::Info) << text;
            }

            /// fnvcommandstate <ref>: destroyed, open state, actor flags, last idle.
            class OpDebugCommandState : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string name = popString(runtime);
                    const MWWorld::Ptr ptr = resolveReference(name);
                    if (ptr.isEmpty())
                    {
                        report(runtime, "fnvcommandstate: " + name + " is not a loaded reference");
                        return;
                    }
                    FalloutCommandRuntime& state = consoleScripts().getCommands();
                    report(runtime,
                        "fnvcommandstate: " + name + " (" + nameOf(ptr) + ") " + state.describe(ptr) + " openable="
                            + (opens(ptr) ? "1" : "0") + " teammates=" + std::to_string(state.getTeammateCount()));
                }
            };

            /// fnvcontrols: the disabled bits and the engine's switches.
            class OpDebugControls : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    MWBase::InputManager* input = MWBase::Environment::get().getInputManager();
                    std::string switches;
                    for (const char* name :
                        { "playercontrols", "playerlooking", "playerfighting", "playermagic", "playerviewswitch" })
                        switches += std::string(" ") + name + "=" + (input->getControlSwitch(name) ? "1" : "0");
                    report(runtime,
                        "fnvcontrols: " + describeControls(consoleScripts().getCommands().getDisabledControls())
                            + "; engine switches" + switches);
                }
            };

            /// fnvplaceatme <placer> <object> <count>: PlaceAtMe from the console.
            class OpDebugPlaceAtMe : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string placerName = popString(runtime);
                    const std::string object = popString(runtime);
                    const int count = popInteger(runtime);
                    FalloutScripts& scripts = consoleScripts();
                    const MWWorld::Ptr placer = resolveReference(placerName);
                    std::string why;
                    const MWWorld::Ptr placed
                        = placeAtMe(scripts, placer, scripts.resolveName(object), count, 0, 0, why);
                    if (placed.isEmpty())
                        report(runtime, "fnvplaceatme: nothing placed: " + why);
                    else
                    {
                        const osg::Vec3f p = placed.getRefData().getPosition().asVec3();
                        report(runtime,
                            "fnvplaceatme: placed " + nameOf(placed) + " at " + std::to_string(p.x()) + " "
                                + std::to_string(p.y()) + " " + std::to_string(p.z()) + " (script id "
                                + ESM::FormId::fromUint32(
                                    FalloutCommandRuntime::createdReferenceId(placed.getCellRef().getRefNum()))
                                      .toString()
                                + ")");
                    }
                }
            };
        }
    }

    void installFalloutCommandOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutCommandOps;
        namespace Codes = Compiler::Fallout;
        interpreter.installSegment5<OpExpressionError>(Codes::opcodeExpressionError);
        interpreter.installSegment5<OpAbs>(Codes::opcodeAbs);

        interpreter.installSegment3<OpControls<ImplicitTarget, true>>(Codes::opcodeDisablePlayerControls);
        interpreter.installSegment3<OpControls<ExplicitTarget, true>>(Codes::opcodeDisablePlayerControlsExplicit);
        interpreter.installSegment3<OpControls<ImplicitTarget, false>>(Codes::opcodeEnablePlayerControls);
        interpreter.installSegment3<OpControls<ExplicitTarget, false>>(Codes::opcodeEnablePlayerControlsExplicit);
        interpreter.installSegment3<OpGetPlayerControlsDisabled<ImplicitTarget>>(
            Codes::opcodeGetPlayerControlsDisabled);
        interpreter.installSegment3<OpGetPlayerControlsDisabled<ExplicitTarget>>(
            Codes::opcodeGetPlayerControlsDisabledExplicit);

        interpreter.installSegment5<OpSetDestroyed<ImplicitTarget>>(Codes::opcodeSetDestroyed);
        interpreter.installSegment5<OpSetDestroyed<ExplicitTarget>>(Codes::opcodeSetDestroyedExplicit);
        interpreter.installSegment5<OpGetDestroyed<ImplicitTarget>>(Codes::opcodeGetDestroyed);
        interpreter.installSegment5<OpGetDestroyed<ExplicitTarget>>(Codes::opcodeGetDestroyedExplicit);

        interpreter.installSegment3<OpPlaceAtMe<ImplicitTarget>>(Codes::opcodePlaceAtMe);
        interpreter.installSegment3<OpPlaceAtMe<ExplicitTarget>>(Codes::opcodePlaceAtMeExplicit);
        interpreter.installSegment3<OpRemoveMe<ImplicitTarget>>(Codes::opcodeRemoveMe);
        interpreter.installSegment3<OpRemoveMe<ExplicitTarget>>(Codes::opcodeRemoveMeExplicit);
        interpreter.installSegment3<OpMoveToMarkerWithFade<ImplicitTarget>>(Codes::opcodeMoveToMarkerWithFade);
        interpreter.installSegment3<OpMoveToMarkerWithFade<ExplicitTarget>>(Codes::opcodeMoveToMarkerWithFadeExplicit);

        interpreter.installSegment5<OpSetOpenState<ImplicitTarget>>(Codes::opcodeSetOpenState);
        interpreter.installSegment5<OpSetOpenState<ExplicitTarget>>(Codes::opcodeSetOpenStateExplicit);
        interpreter.installSegment5<OpGetOpenState<ImplicitTarget>>(Codes::opcodeGetOpenState);
        interpreter.installSegment5<OpGetOpenState<ExplicitTarget>>(Codes::opcodeGetOpenStateExplicit);

        interpreter.installSegment3<OpPlayGroup<ImplicitTarget>>(Codes::opcodePlayGroup);
        interpreter.installSegment3<OpPlayGroup<ExplicitTarget>>(Codes::opcodePlayGroupExplicit);
        interpreter.installSegment3<OpIsAnimPlaying<ImplicitTarget>>(Codes::opcodeIsAnimPlaying);
        interpreter.installSegment3<OpIsAnimPlaying<ExplicitTarget>>(Codes::opcodeIsAnimPlayingExplicit);
        interpreter.installSegment5<OpPlayIdle<ImplicitTarget>>(Codes::opcodePlayIdle);
        interpreter.installSegment5<OpPlayIdle<ExplicitTarget>>(Codes::opcodePlayIdleExplicit);

        interpreter.installSegment3<OpPlaySound<ImplicitTarget>>(Codes::opcodePlaySound);
        interpreter.installSegment3<OpPlaySound<ExplicitTarget>>(Codes::opcodePlaySoundExplicit);
        interpreter.installSegment5<OpPlaySound3D<ImplicitTarget>>(Codes::opcodePlaySound3D);
        interpreter.installSegment5<OpPlaySound3D<ExplicitTarget>>(Codes::opcodePlaySound3DExplicit);

        interpreter.installSegment5<OpSetActorFlag<ImplicitTarget, ActorFlag::Teammate>>(
            Codes::opcodeSetPlayerTeammate);
        interpreter.installSegment5<OpSetActorFlag<ExplicitTarget, ActorFlag::Teammate>>(
            Codes::opcodeSetPlayerTeammateExplicit);
        interpreter.installSegment5<OpGetActorFlag<ImplicitTarget, ActorFlag::Teammate>>(
            Codes::opcodeGetPlayerTeammate);
        interpreter.installSegment5<OpGetActorFlag<ExplicitTarget, ActorFlag::Teammate>>(
            Codes::opcodeGetPlayerTeammateExplicit);
        interpreter.installSegment5<OpGetPlayerTeammateCount>(Codes::opcodeGetPlayerTeammateCount);
        interpreter.installSegment5<OpSetActorFlag<ImplicitTarget, ActorFlag::Unconscious>>(
            Codes::opcodeSetUnconscious);
        interpreter.installSegment5<OpSetActorFlag<ExplicitTarget, ActorFlag::Unconscious>>(
            Codes::opcodeSetUnconsciousExplicit);
        interpreter.installSegment5<OpGetActorFlag<ImplicitTarget, ActorFlag::Unconscious>>(
            Codes::opcodeGetUnconscious);
        interpreter.installSegment5<OpGetActorFlag<ExplicitTarget, ActorFlag::Unconscious>>(
            Codes::opcodeGetUnconsciousExplicit);
        interpreter.installSegment5<OpSetActorFlag<ImplicitTarget, ActorFlag::Ghost>>(Codes::opcodeSetGhost);
        interpreter.installSegment5<OpSetActorFlag<ExplicitTarget, ActorFlag::Ghost>>(Codes::opcodeSetGhostExplicit);
        interpreter.installSegment5<OpGetActorFlag<ImplicitTarget, ActorFlag::Ghost>>(Codes::opcodeGetIsGhost);
        interpreter.installSegment5<OpGetActorFlag<ExplicitTarget, ActorFlag::Ghost>>(Codes::opcodeGetIsGhostExplicit);

        interpreter.installSegment5<OpGetIsID<ImplicitTarget>>(Codes::opcodeGetIsID);
        interpreter.installSegment5<OpGetIsID<ExplicitTarget>>(Codes::opcodeGetIsIDExplicit);
        interpreter.installSegment5<OpGetGameSetting>(Codes::opcodeGetGameSetting);
        interpreter.installSegment3<OpShowMap>(Codes::opcodeShowMap);
        interpreter.installSegment3<OpEnableFastTravel>(Codes::opcodeEnableFastTravel);
        interpreter.installSegment5<OpSwapTexture>(Codes::opcodeSwapTexture);
    }

    void installFalloutCommandDebugOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutCommandOps;
        namespace Codes = Compiler::FalloutDebug;
        interpreter.installSegment5<OpDebugCommandState>(Codes::opcodeCommandState);
        interpreter.installSegment5<OpDebugControls>(Codes::opcodeControls);
        interpreter.installSegment5<OpDebugPlaceAtMe>(Codes::opcodePlaceAtMe);
    }
}
