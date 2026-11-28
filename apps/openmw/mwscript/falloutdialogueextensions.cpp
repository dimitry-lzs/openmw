#include "falloutdialogueextensions.hpp"

#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm/formid.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>

#include <charconv>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwgui/mode.hpp"

#include "../mwworld/class.hpp"

#include "falloutdialogue.hpp"
#include "falloutdialogueruntime.hpp"
#include "falloutinterpretercontext.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace FalloutDialogueOps
    {
        namespace
        {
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

            std::string_view popName(Interpreter::Runtime& runtime)
            {
                const std::string_view name = runtime.getStringLiteral(runtime[0].mInteger);
                runtime.pop();
                return name;
            }

            MWWorld::Ptr popReference(Interpreter::Runtime& runtime)
            {
                FalloutScripts& scripts = context(runtime).getScripts();
                return scripts.findReference(scripts.resolveName(popName(runtime)));
            }

            /// A topic argument: the DIAL its editor id names, or empty.
            ESM::FormId popTopic(Interpreter::Runtime& runtime)
            {
                const ESM::RefId id = context(runtime).getScripts().resolveName(popName(runtime));
                const ESM::FormId* formId = id.getIf<ESM::FormId>();
                return formId == nullptr ? ESM::FormId() : *formId;
            }

            /// SayTo <target> <topic> [force subtitle] [no head tracking]
            template <class Target>
            class OpSayTo : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr speaker = Target()(runtime);
                    const MWWorld::Ptr target = popReference(runtime);
                    const ESM::FormId topic = popTopic(runtime);
                    bool subtitle = false;
                    for (unsigned int i = 0; i < arg0; ++i)
                    {
                        if (i == 0)
                            subtitle = runtime[0].mInteger != 0;
                        runtime.pop();
                    }
                    context(runtime).getScripts().getDialogue().say(speaker, target, topic, subtitle);
                }
            };

            /// Say <topic> [force subtitle] [actor] [no head tracking]
            template <class Target>
            class OpSay : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr speaker = Target()(runtime);
                    const ESM::FormId topic = popTopic(runtime);
                    bool subtitle = false;
                    for (unsigned int i = 0; i < arg0; ++i)
                    {
                        if (i == 0)
                            subtitle = runtime[0].mInteger != 0;
                        runtime.pop();
                    }
                    context(runtime).getScripts().getDialogue().say(speaker, {}, topic, subtitle);
                }
            };

            /// StartConversation <target> [topic] [speaker location] [target
            /// location] [head track] [move]
            template <class Target>
            class OpStartConversation : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr speaker = Target()(runtime);
                    const MWWorld::Ptr target = popReference(runtime);
                    ESM::FormId topic;
                    for (unsigned int i = 0; i < arg0; ++i)
                    {
                        if (i == 0)
                            topic = popTopic(runtime);
                        else
                            runtime.pop();
                    }
                    context(runtime).getScripts().getDialogue().startConversation(speaker, target, topic);
                }
            };

            class OpAddTopic : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const ESM::FormId topic = popTopic(runtime);
                    context(runtime).getScripts().getDialogue().getDialogue().addTopic(topic);
                }
            };

            template <class Target>
            class OpGetTalkedToPC : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    const bool talked = !actor.isEmpty() && actor.getClass().isActor()
                        && context(runtime).getScripts().getDialogue().getDialogue().hasTalkedToPlayer(actor);
                    runtime.push(talked ? 1 : 0);
                }
            };

            template <class Target>
            class OpIsTalking : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr actor = Target()(runtime);
                    runtime.push(
                        !actor.isEmpty() && context(runtime).getScripts().getDialogue().isTalking(actor) ? 1 : 0);
                }
            };
        }
    }

    namespace FalloutDialogueDebug
    {
        namespace
        {
            FalloutScripts& scripts()
            {
                return MWBase::Environment::get().getScriptManager()->getFalloutScripts();
            }

            /// An editor id, a FormId in hex (`0x2104c6d`), or `-` for none.
            ESM::RefId resolve(std::string_view name)
            {
                if (name.empty() || name == "-")
                    return {};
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

            ESM::FormId toFormId(const ESM::RefId& id)
            {
                const ESM::FormId* formId = id.getIf<ESM::FormId>();
                return formId == nullptr ? ESM::FormId() : *formId;
            }

            std::string popString(Interpreter::Runtime& runtime)
            {
                std::string value(runtime.getStringLiteral(runtime[0].mInteger));
                runtime.pop();
                return value;
            }

            void report(Interpreter::Runtime& runtime, const std::string& message)
            {
                runtime.getContext().report(message);
                Log(Debug::Info) << message;
            }

            /// fnvtalk <ref> <topic|->: the player starts talking to <ref>,
            /// on GREETING or the topic given.
            class OpTalk : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string name = popString(runtime);
                    const std::string topic = popString(runtime);
                    const MWWorld::Ptr speaker = scripts().findReference(resolve(name));
                    if (speaker.isEmpty())
                    {
                        report(runtime, "fnvtalk: no loaded reference " + name);
                        return;
                    }
                    const bool started = scripts().getDialogue().startConversation(
                        MWBase::Environment::get().getWorld()->getPlayerPtr(), speaker, toFormId(resolve(topic)));
                    report(runtime,
                        "fnvtalk: " + name + (started ? " talks\n" : " has nothing to say\n")
                            + scripts().getDialogue().describeConversation());
                }
            };

            /// fnvchoices: what the player can say now.
            class OpChoices : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    report(runtime, "fnvchoices: " + scripts().getDialogue().describeConversation());
                }
            };

            /// fnvchoose <n>: the player says choice n.
            class OpChoose : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const int index = runtime[0].mInteger;
                    runtime.pop();
                    FalloutDialogue& dialogue = scripts().getDialogue().getDialogue();
                    const bool chosen = index >= 0 && dialogue.choose(static_cast<std::size_t>(index));
                    report(runtime,
                        "fnvchoose " + std::to_string(index) + (chosen ? "\n" : ": no such choice\n")
                            + scripts().getDialogue().describeConversation());
                }
            };

            /// fnvdialogue <topic> <speaker> <target|->: every step of picking
            /// the topic's INFO.
            class OpExplain : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string topic = popString(runtime);
                    const std::string speaker = popString(runtime);
                    const std::string target = popString(runtime);
                    MWWorld::Ptr targetPtr = scripts().findReference(resolve(target));
                    report(runtime,
                        "fnvdialogue: "
                            + scripts().getDialogue().explain(
                                toFormId(resolve(topic)), scripts().findReference(resolve(speaker)), targetPtr));
                }
            };

            /// fnvsayto <speaker> <target|-> <topic>: SayTo (Say with -).
            class OpSayTo : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string speaker = popString(runtime);
                    const std::string target = popString(runtime);
                    const std::string topic = popString(runtime);
                    const bool said = scripts().getDialogue().say(scripts().findReference(resolve(speaker)),
                        scripts().findReference(resolve(target)), toFormId(resolve(topic)), true);
                    report(
                        runtime, "fnvsayto: " + speaker + " " + target + " " + topic + (said ? "" : ": nothing said"));
                }
            };

            /// fnvbye: the player leaves the conversation.
            class OpBye : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    scripts().getDialogue().getDialogue().endConversation();
                    MWBase::WindowManager* windows = MWBase::Environment::get().getWindowManager();
                    if (windows->containsMode(MWGui::GM_Dialogue))
                        windows->removeGuiMode(MWGui::GM_Dialogue);
                    report(runtime, "fnvbye");
                }
            };
        }
    }

    void installFalloutDialogueDebugOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutDialogueDebug;
        namespace Codes = Compiler::FalloutDebug;
        interpreter.installSegment5<OpTalk>(Codes::opcodeDialogueTalk);
        interpreter.installSegment5<OpChoices>(Codes::opcodeDialogueChoices);
        interpreter.installSegment5<OpChoose>(Codes::opcodeDialogueChoose);
        interpreter.installSegment5<OpExplain>(Codes::opcodeDialogueExplain);
        interpreter.installSegment5<OpSayTo>(Codes::opcodeDialogueSayTo);
        interpreter.installSegment5<OpBye>(Codes::opcodeDialogueBye);
    }

    void installFalloutDialogueOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutDialogueOps;
        namespace Codes = Compiler::Fallout;

        interpreter.installSegment3<OpSayTo<ImplicitTarget>>(Codes::opcodeSayTo);
        interpreter.installSegment3<OpSayTo<ExplicitTarget>>(Codes::opcodeSayToExplicit);
        interpreter.installSegment3<OpSay<ImplicitTarget>>(Codes::opcodeSay);
        interpreter.installSegment3<OpSay<ExplicitTarget>>(Codes::opcodeSayExplicit);
        interpreter.installSegment3<OpStartConversation<ImplicitTarget>>(Codes::opcodeStartConversation);
        interpreter.installSegment3<OpStartConversation<ExplicitTarget>>(Codes::opcodeStartConversationExplicit);
        interpreter.installSegment5<OpAddTopic>(Codes::opcodeAddTopic);
        interpreter.installSegment5<OpGetTalkedToPC<ImplicitTarget>>(Codes::opcodeGetTalkedToPC);
        interpreter.installSegment5<OpGetTalkedToPC<ExplicitTarget>>(Codes::opcodeGetTalkedToPCExplicit);
        interpreter.installSegment5<OpIsTalking<ImplicitTarget>>(Codes::opcodeIsTalking);
        interpreter.installSegment5<OpIsTalking<ExplicitTarget>>(Codes::opcodeIsTalkingExplicit);
    }
}
