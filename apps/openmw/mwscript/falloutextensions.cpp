#include "falloutextensions.hpp"

#include <components/compiler/locals.hpp>
#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm/formid.hpp>
#include <components/esm4/loadrefr.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>
#include <components/misc/rng.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/creaturestats.hpp"

#include "../mwworld/cell.hpp"
#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"

#include "falloutactorvalueextensions.hpp"
#include "falloutcommandextensions.hpp"
#include "falloutdialogueextensions.hpp"
#include "falloutfactionextensions.hpp"
#include "falloutinterpretercontext.hpp"
#include "falloutinventoryextensions.hpp"
#include "falloutchargenextensions.hpp"
#include "falloutmessageextensions.hpp"
#include "falloutperkextensions.hpp"
#include "falloutpackageextensions.hpp"
#include "falloutqueries.hpp"
#include "falloutquests.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace Fallout
    {
        namespace
        {
            FalloutInterpreterContext& context(Interpreter::Runtime& runtime)
            {
                return static_cast<FalloutInterpreterContext&>(runtime.getContext());
            }

            /// Milestone A settled on one shape for every explicit call: the
            /// target is a FormId on top of the stack, whether the source
            /// wrote a name or a `ref` local. So this is the only way an
            /// opcode reads one, and there is nothing to tell apart.
            struct ExplicitTarget
            {
                static constexpr bool explicitRef = true;

                MWWorld::Ptr operator()(Interpreter::Runtime& runtime) const
                {
                    const int formId = runtime[0].mInteger;
                    runtime.pop();
                    return context(runtime).getExplicitTarget(formId);
                }
            };

            struct ImplicitTarget
            {
                static constexpr bool explicitRef = false;

                MWWorld::Ptr operator()(Interpreter::Runtime& runtime) const { return context(runtime).getTargetPtr(); }
            };

            /// A 'c' argument: the source named a record, and the string
            /// literal is on the stack.
            MWWorld::Ptr popNamedReference(Interpreter::Runtime& runtime)
            {
                const std::string_view name = runtime.getStringLiteral(runtime[0].mInteger);
                runtime.pop();
                FalloutScripts& scripts = context(runtime).getScripts();
                return scripts.findReference(scripts.resolveName(name));
            }

            ESM::RefId popNamedRecord(Interpreter::Runtime& runtime)
            {
                const std::string_view name = runtime.getStringLiteral(runtime[0].mInteger);
                runtime.pop();
                return context(runtime).getScripts().resolveName(name);
            }

            int toScriptId(Interpreter::Runtime& runtime, const MWWorld::Ptr& ptr)
            {
                const ESM::RefId id = context(runtime).getScripts().getScriptIdOf(ptr);
                const ESM::FormId* formId = id.getIf<ESM::FormId>();
                return formId == nullptr ? 0 : static_cast<int>(formId->toUint32());
            }

            template <class Target>
            class OpEnable : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    if (ptr.isEmpty())
                        return;
                    MWBase::Environment::get().getWorld()->enable(ptr);
                    Log(Debug::Verbose) << "Fallout script enabled " << ptr.getCellRef().getRefNum() << " ("
                                        << context(runtime).getScripts().describe(context(runtime).getInstance())
                                        << ")";
                }
            };

            template <class Target>
            class OpDisable : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    if (ptr.isEmpty() || ptr == MWBase::Environment::get().getWorld()->getPlayerPtr())
                        return;
                    MWBase::Environment::get().getWorld()->disable(ptr);
                    Log(Debug::Verbose) << "Fallout script disabled " << ptr.getCellRef().getRefNum() << " ("
                                        << context(runtime).getScripts().describe(context(runtime).getInstance())
                                        << ")";
                }
            };

            template <class Target>
            class OpGetDisabled : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    runtime.push(ptr.isEmpty() || !ptr.getRefData().isEnabled() ? 1 : 0);
                }
            };

            template <class Target>
            class OpMarkForDelete : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    if (ptr.isEmpty() || ptr == MWBase::Environment::get().getWorld()->getPlayerPtr())
                        return;

                    FalloutScripts& scripts = context(runtime).getScripts();
                    if (FalloutInstance* instance = scripts.findInstance(ptr))
                        instance->mDeleted = true;
                    MWBase::Environment::get().getWorld()->deleteObject(ptr);
                }
            };

            template <class Target>
            class OpUnlock : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    if (ptr.isEmpty())
                        return;
                    ptr.getCellRef().unlock();
                }
            };

            template <class Target>
            class OpLock : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    int level = 100;
                    if (arg0 > 0)
                    {
                        level = runtime[0].mInteger;
                        runtime.pop();
                        --arg0;
                    }
                    for (unsigned int i = 0; i < arg0; ++i)
                        runtime.pop();
                    if (ptr.isEmpty())
                        return;
                    ptr.getCellRef().lock(level);
                }
            };

            template <class Target>
            class OpActivate : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    for (unsigned int i = 0; i < arg0; ++i)
                        runtime.pop();
                    if (ptr.isEmpty())
                        return;

                    // A scripted Activate runs the target's OnActivate block
                    // with the caller as the action reference, which is what
                    // the calling scripts are after. It does not open doors or
                    // containers yet: that is the activation milestone.
                    const MWWorld::Ptr actor = context(runtime).getTargetPtr();
                    context(runtime).getScripts().onActivate(ptr, actor);
                }
            };

            template <class Target>
            class OpMoveTo : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const MWWorld::Ptr marker = popNamedReference(runtime);

                    float offset[3] = { 0.f, 0.f, 0.f };
                    for (unsigned int i = 0; i < arg0 && i < 3; ++i)
                    {
                        offset[i] = runtime[0].mFloat;
                        runtime.pop();
                    }
                    for (unsigned int i = 3; i < arg0; ++i)
                        runtime.pop();

                    if (ptr.isEmpty() || marker.isEmpty())
                        return;

                    const osg::Vec3f position
                        = marker.getRefData().getPosition().asVec3() + osg::Vec3f(offset[0], offset[1], offset[2]);
                    MWBase::Environment::get().getWorld()->moveObject(
                        ptr, marker.getCell(), position, /*movePhysics=*/true, /*moveToActive=*/true);
                }
            };

            template <class Target>
            class OpGetDead : public Interpreter::Opcode0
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
                    runtime.push(ptr.getClass().getCreatureStats(ptr).isDead() ? 1 : 0);
                }
            };

            class OpGetSelf : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    runtime.push(toScriptId(runtime, context(runtime).getTargetPtr()));
                }
            };

            class OpGetActionRef : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    runtime.push(toScriptId(runtime, context(runtime).getActionRef()));
                }
            };

            class OpIsActionRef : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId wanted = popNamedRecord(runtime);
                    const MWWorld::Ptr actionRef = context(runtime).getActionRef();
                    runtime.push(context(runtime).getScripts().isReferenceTo(actionRef, wanted) ? 1 : 0);
                }
            };

            template <class Target>
            class OpGetIsReference : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::RefId wanted = popNamedRecord(runtime);
                    runtime.push(context(runtime).getScripts().isReferenceTo(ptr, wanted) ? 1 : 0);
                }
            };

            template <class Target>
            class OpGetDistance : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const MWWorld::Ptr other = popNamedReference(runtime);
                    if (ptr.isEmpty() || other.isEmpty())
                    {
                        // The game answers a very large number for a target it
                        // cannot see, so `if GetDistance X < 100` stays false
                        // rather than accidentally true at distance zero.
                        runtime.push(std::numeric_limits<float>::max());
                        return;
                    }
                    const osg::Vec3f delta
                        = ptr.getRefData().getPosition().asVec3() - other.getRefData().getPosition().asVec3();
                    runtime.push(delta.length());
                }
            };

            class OpGetSecondsPassed : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    // In a quest script: the time since that script last ran,
                    // which is what a quest timer counting down in steps of
                    // its delay needs. The frame time when that is not known.
                    FalloutScripts& scripts = context(runtime).getScripts();
                    const float questSeconds = scripts.getQuestScriptSeconds();
                    if (!context(runtime).getInstance().mQuest.empty() && questSeconds > 0.f)
                        runtime.push(questSeconds);
                    else
                        runtime.push(scripts.getFrameDuration());
                }
            };

            template <class Target>
            class OpGetLinkedRef : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    // XLKR is parsed by no loader yet, so this answers "no
                    // link" rather than guessing. 157 scripts ask.
                    Target()(runtime);
                    runtime.push(0);
                }
            };

            template <class Target>
            class OpGetInCell : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::RefId wanted = popNamedRecord(runtime);
                    if (ptr.isEmpty() || wanted.empty() || ptr.getCell() == nullptr)
                    {
                        runtime.push(0);
                        return;
                    }
                    runtime.push(ptr.getCell()->getCell()->getId() == wanted ? 1 : 0);
                }
            };

            class OpGetRandomPercent : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    runtime.push(static_cast<int>(Misc::Rng::rollDice(100)));
                }
            };

            /// A reference named where a value belongs: `set rBox to SomeREF`,
            /// `if rUser == Player`. The name is a string literal; what the
            /// script wants is the FormId the rest of the engine passes about.
            class OpReferenceValue : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string_view name = runtime.getStringLiteral(runtime[0].mInteger);
                    runtime.pop();
                    FalloutScripts& scripts = context(runtime).getScripts();
                    ESM::RefId record = scripts.resolveName(name);
                    // `player` in value position is the player's reference,
                    // not its NPC_ record, so `if rUser == player` compares
                    // like with like.
                    if (scripts.isPlayerRecord(record))
                        record = scripts.getScriptIdOf(MWBase::Environment::get().getWorld()->getPlayerPtr());
                    const ESM::FormId* formId = record.getIf<ESM::FormId>();
                    runtime.push(formId == nullptr ? 0 : static_cast<int>(formId->toUint32()));
                }
            };
        }
    }

    namespace Fallout
    {
        namespace
        {
            FalloutQuests& quests(Interpreter::Runtime& runtime)
            {
                return context(runtime).getScripts().getQuests();
            }

            int popInteger(Interpreter::Runtime& runtime)
            {
                const int value = runtime[0].mInteger;
                runtime.pop();
                return value;
            }

            class OpSetStage : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId quest = popNamedRecord(runtime);
                    const int stage = popInteger(runtime);
                    Log(Debug::Verbose) << "Fallout script SetStage " << quest << " " << stage << " ("
                                        << context(runtime).getScripts().describe(context(runtime).getInstance())
                                        << ")";
                    quests(runtime).setStage(quest, stage);
                }
            };

            class OpGetStage : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId quest = popNamedRecord(runtime);
                    runtime.push(quests(runtime).getCurrentStage(quest));
                }
            };

            class OpGetStageDone : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId quest = popNamedRecord(runtime);
                    const int stage = popInteger(runtime);
                    runtime.push(quests(runtime).isStageDone(quest, stage) ? 1 : 0);
                }
            };

            template <bool displayed>
            class OpSetObjective : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId quest = popNamedRecord(runtime);
                    const int objective = popInteger(runtime);
                    const bool flag = popInteger(runtime) != 0;
                    if constexpr (displayed)
                        quests(runtime).setObjectiveDisplayed(quest, objective, flag);
                    else
                        quests(runtime).setObjectiveCompleted(quest, objective, flag);
                }
            };

            template <bool displayed>
            class OpGetObjective : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId quest = popNamedRecord(runtime);
                    const int objective = popInteger(runtime);
                    const bool value = displayed ? quests(runtime).isObjectiveDisplayed(quest, objective)
                                                 : quests(runtime).isObjectiveCompleted(quest, objective);
                    runtime.push(value ? 1 : 0);
                }
            };

            enum class QuestCall
            {
                Start,
                Stop,
                Complete,
                CompleteAllObjectives,
                Reset,
                ForceActive,
            };

            template <QuestCall call>
            class OpQuest : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId quest = popNamedRecord(runtime);
                    FalloutQuests& state = quests(runtime);
                    switch (call)
                    {
                        case QuestCall::Start:
                            state.startQuest(quest);
                            break;
                        case QuestCall::Stop:
                            state.stopQuest(quest);
                            break;
                        case QuestCall::Complete:
                            state.completeQuest(quest);
                            break;
                        case QuestCall::CompleteAllObjectives:
                            state.completeAllObjectives(quest);
                            break;
                        case QuestCall::Reset:
                            if (state.resetQuest(quest))
                            {
                                // and the quest script's variables with it
                                FalloutScripts& scripts = context(runtime).getScripts();
                                if (FalloutInstance* instance = scripts.getQuestInstance(quest))
                                    if (const Compiler::Locals* declarations
                                        = scripts.getDeclarations(instance->mScript))
                                        instance->mLocals.configure(*declarations);
                            }
                            break;
                        case QuestCall::ForceActive:
                            state.forceActiveQuest(quest);
                            break;
                    }
                }
            };

            template <bool completed>
            class OpGetQuestState : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId quest = popNamedRecord(runtime);
                    const bool value
                        = completed ? quests(runtime).isCompleted(quest) : quests(runtime).isRunning(quest);
                    runtime.push(value ? 1 : 0);
                }
            };

            class OpSetQuestDelay : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::RefId quest = popNamedRecord(runtime);
                    const float delay = runtime[0].mFloat;
                    runtime.pop();
                    quests(runtime).setScriptDelay(quest, delay);
                }
            };
        }
    }

    namespace Fallout
    {
        namespace
        {
            class OpGetCurrentTime : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override { runtime.push(FalloutQueries::getCurrentTime()); }
            };

            class OpGetDayOfWeek : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override { runtime.push(FalloutQueries::getDayOfWeek()); }
            };

            template <class Target>
            class OpIsInInterior : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    runtime.push(FalloutQueries::isInInterior(ptr) ? 1 : 0);
                }
            };

            template <class Target>
            class OpGetInWorldspace : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::RefId worldspace = popNamedRecord(runtime);
                    runtime.push(FalloutQueries::isInWorldspace(ptr, worldspace) ? 1 : 0);
                }
            };

            template <class Target>
            class OpGetInSameCell : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const MWWorld::Ptr other = popNamedReference(runtime);
                    runtime.push(FalloutQueries::isInSameCell(ptr, other) ? 1 : 0);
                }
            };

            class OpGetGlobalValue : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string_view name = runtime.getStringLiteral(runtime[0].mInteger);
                    runtime.pop();
                    // The game answers -1 for something that is not a global.
                    FalloutScripts& scripts = context(runtime).getScripts();
                    if (scripts.getGlobalType(name) == ' ')
                        runtime.push(-1.f);
                    else
                        runtime.push(scripts.getGlobal(name));
                }
            };

            template <class Target>
            class OpIsInCombat : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    runtime.push(FalloutQueries::isInCombat(ptr) ? 1 : 0);
                }
            };
        }
    }

    void installFalloutOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace Fallout;
        namespace Codes = Compiler::Fallout;

        interpreter.installSegment5<OpReferenceValue>(Codes::opcodeReferenceValue);

        interpreter.installSegment5<OpEnable<ImplicitTarget>>(Codes::opcodeEnable);
        interpreter.installSegment5<OpEnable<ExplicitTarget>>(Codes::opcodeEnableExplicit);
        interpreter.installSegment5<OpDisable<ImplicitTarget>>(Codes::opcodeDisable);
        interpreter.installSegment5<OpDisable<ExplicitTarget>>(Codes::opcodeDisableExplicit);
        interpreter.installSegment5<OpGetDisabled<ImplicitTarget>>(Codes::opcodeGetDisabled);
        interpreter.installSegment5<OpGetDisabled<ExplicitTarget>>(Codes::opcodeGetDisabledExplicit);
        interpreter.installSegment5<OpMarkForDelete<ImplicitTarget>>(Codes::opcodeMarkForDelete);
        interpreter.installSegment5<OpMarkForDelete<ExplicitTarget>>(Codes::opcodeMarkForDeleteExplicit);
        interpreter.installSegment5<OpUnlock<ImplicitTarget>>(Codes::opcodeUnlock);
        interpreter.installSegment5<OpUnlock<ExplicitTarget>>(Codes::opcodeUnlockExplicit);
        interpreter.installSegment3<OpLock<ImplicitTarget>>(Codes::opcodeLock);
        interpreter.installSegment3<OpLock<ExplicitTarget>>(Codes::opcodeLockExplicit);
        interpreter.installSegment3<OpActivate<ImplicitTarget>>(Codes::opcodeActivate);
        interpreter.installSegment3<OpActivate<ExplicitTarget>>(Codes::opcodeActivateExplicit);
        interpreter.installSegment3<OpMoveTo<ImplicitTarget>>(Codes::opcodeMoveTo);
        interpreter.installSegment3<OpMoveTo<ExplicitTarget>>(Codes::opcodeMoveToExplicit);

        interpreter.installSegment5<OpGetDead<ImplicitTarget>>(Codes::opcodeGetDead);
        interpreter.installSegment5<OpGetDead<ExplicitTarget>>(Codes::opcodeGetDeadExplicit);
        interpreter.installSegment5<OpGetSelf>(Codes::opcodeGetSelf);
        interpreter.installSegment5<OpGetIsReference<ImplicitTarget>>(Codes::opcodeGetIsReference);
        interpreter.installSegment5<OpGetIsReference<ExplicitTarget>>(Codes::opcodeGetIsReferenceExplicit);
        interpreter.installSegment5<OpGetActionRef>(Codes::opcodeGetActionRef);
        interpreter.installSegment5<OpIsActionRef>(Codes::opcodeIsActionRef);
        interpreter.installSegment5<OpGetDistance<ImplicitTarget>>(Codes::opcodeGetDistance);
        interpreter.installSegment5<OpGetDistance<ExplicitTarget>>(Codes::opcodeGetDistanceExplicit);
        interpreter.installSegment5<OpGetSecondsPassed>(Codes::opcodeGetSecondsPassed);
        interpreter.installSegment5<OpGetLinkedRef<ImplicitTarget>>(Codes::opcodeGetLinkedRef);
        interpreter.installSegment5<OpGetLinkedRef<ExplicitTarget>>(Codes::opcodeGetLinkedRefExplicit);
        interpreter.installSegment5<OpGetInCell<ImplicitTarget>>(Codes::opcodeGetInCell);
        interpreter.installSegment5<OpGetInCell<ExplicitTarget>>(Codes::opcodeGetInCellExplicit);
        interpreter.installSegment5<OpGetRandomPercent>(Codes::opcodeGetRandomPercent);

        installFalloutActorValueOpcodes(interpreter);
        installFalloutFactionOpcodes(interpreter);
        installFalloutPerkOpcodes(interpreter);
        installFalloutInventoryOpcodes(interpreter);
        installFalloutDialogueOpcodes(interpreter);
        interpreter.installSegment5<OpSetStage>(Codes::opcodeSetStage);
        interpreter.installSegment5<OpGetStage>(Codes::opcodeGetStage);
        interpreter.installSegment5<OpGetStageDone>(Codes::opcodeGetStageDone);
        interpreter.installSegment5<OpSetObjective<true>>(Codes::opcodeSetObjectiveDisplayed);
        interpreter.installSegment5<OpGetObjective<true>>(Codes::opcodeGetObjectiveDisplayed);
        interpreter.installSegment5<OpSetObjective<false>>(Codes::opcodeSetObjectiveCompleted);
        interpreter.installSegment5<OpGetObjective<false>>(Codes::opcodeGetObjectiveCompleted);
        interpreter.installSegment5<OpQuest<QuestCall::Start>>(Codes::opcodeStartQuest);
        interpreter.installSegment5<OpQuest<QuestCall::Stop>>(Codes::opcodeStopQuest);
        interpreter.installSegment5<OpQuest<QuestCall::Complete>>(Codes::opcodeCompleteQuest);
        interpreter.installSegment5<OpGetQuestState<false>>(Codes::opcodeGetQuestRunning);
        interpreter.installSegment5<OpGetQuestState<true>>(Codes::opcodeGetQuestCompleted);
        interpreter.installSegment5<OpSetQuestDelay>(Codes::opcodeSetQuestDelay);
        interpreter.installSegment5<OpQuest<QuestCall::CompleteAllObjectives>>(Codes::opcodeCompleteAllObjectives);
        interpreter.installSegment5<OpQuest<QuestCall::Reset>>(Codes::opcodeResetQuest);
        interpreter.installSegment5<OpQuest<QuestCall::ForceActive>>(Codes::opcodeForceActiveQuest);

        interpreter.installSegment5<OpGetCurrentTime>(Codes::opcodeGetCurrentTime);
        interpreter.installSegment5<OpGetDayOfWeek>(Codes::opcodeGetDayOfWeek);
        interpreter.installSegment5<OpIsInInterior<ImplicitTarget>>(Codes::opcodeIsInInterior);
        interpreter.installSegment5<OpIsInInterior<ExplicitTarget>>(Codes::opcodeIsInInteriorExplicit);
        interpreter.installSegment5<OpGetInWorldspace<ImplicitTarget>>(Codes::opcodeGetInWorldspace);
        interpreter.installSegment5<OpGetInWorldspace<ExplicitTarget>>(Codes::opcodeGetInWorldspaceExplicit);
        interpreter.installSegment5<OpGetInSameCell<ImplicitTarget>>(Codes::opcodeGetInSameCell);
        interpreter.installSegment5<OpGetInSameCell<ExplicitTarget>>(Codes::opcodeGetInSameCellExplicit);
        interpreter.installSegment5<OpGetGlobalValue>(Codes::opcodeGetGlobalValue);
        interpreter.installSegment5<OpIsInCombat<ImplicitTarget>>(Codes::opcodeIsInCombat);
        interpreter.installSegment5<OpIsInCombat<ExplicitTarget>>(Codes::opcodeIsInCombatExplicit);
        // GetButtonPressed among them.
        installFalloutMessageOpcodes(interpreter);
        installFalloutCommandOpcodes(interpreter);
        installFalloutPackageOpcodes(interpreter);
        installFalloutChargenOpcodes(interpreter);
    }
}
