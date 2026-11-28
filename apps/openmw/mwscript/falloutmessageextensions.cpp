#include "falloutmessageextensions.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm4/loadmesg.hpp>
#include <components/esm4/loadnote.hpp>
#include <components/falloutmessages/messagetext.hpp>
#include <components/interpreter/context.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"

#include "../mwworld/esmstore.hpp"

#include "falloutinterpretercontext.hpp"
#include "falloutmessages.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace
    {
        FalloutInterpreterContext& context(Interpreter::Runtime& runtime)
        {
            return static_cast<FalloutInterpreterContext&>(runtime.getContext());
        }

        FalloutMessageRuntime& messages(Interpreter::Runtime& runtime)
        {
            return context(runtime).getScripts().getMessages();
        }

        ESM::RefId popNamedRecord(Interpreter::Runtime& runtime)
        {
            const std::string_view name = runtime.getStringLiteral(runtime[0].mInteger);
            runtime.pop();
            return context(runtime).getScripts().resolveName(name);
        }

        /// Notes and messages are the player's whoever the call names: an
        /// explicit target is taken off the stack and not used.
        template <bool explicitTarget>
        void dropTarget(Interpreter::Runtime& runtime)
        {
            if constexpr (explicitTarget)
                runtime.pop();
        }

        /// Who a message box's answer goes back to, as the original keeps it:
        /// the reference the script runs on, or the script itself when it
        /// runs on none (a quest script).
        ESM::RefId requesterOf(Interpreter::Runtime& runtime)
        {
            FalloutInterpreterContext& ctx = context(runtime);
            const FalloutInstance& instance = ctx.getInstance();
            if (instance.mQuest.empty() && !ctx.getTargetPtr().isEmpty())
                return ctx.getScripts().getScriptIdOf(ctx.getTargetPtr());
            return instance.mScript;
        }

        template <bool explicitTarget>
        class OpShowMessage : public Interpreter::Opcode1
        {
        public:
            void execute(Interpreter::Runtime& runtime, unsigned int optional) override
            {
                dropTarget<explicitTarget>(runtime);
                const ESM::RefId message = popNamedRecord(runtime);
                std::vector<double> arguments;
                for (unsigned int i = 0; i < optional; ++i)
                {
                    arguments.push_back(runtime[0].mFloat);
                    runtime.pop();
                }

                FalloutScripts& scripts = context(runtime).getScripts();
                const ESM4::Message* record = scripts.getStore().get<ESM4::Message>().search(message);
                if (record == nullptr)
                {
                    Log(Debug::Warning) << "Fallout ShowMessage: no message for "
                                        << scripts.describe(context(runtime).getInstance());
                    return;
                }
                // The text says how many of the arguments are variables; one
                // more is the duration.
                const std::size_t variables = std::min({ ::FalloutMessages::countVariables(record->mDescription),
                    ::FalloutMessages::sMaxVariables, arguments.size() });
                std::optional<int> duration;
                if (arguments.size() > variables)
                    duration = static_cast<int>(arguments[variables]);
                arguments.resize(variables);
                messages(runtime).showMessage(message, arguments, requesterOf(runtime), duration);
            }
        };

        class OpGetButtonPressed : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                runtime.push(messages(runtime).getButtonPressed(requesterOf(runtime)));
            }
        };

        template <bool explicitTarget>
        class OpAddNote : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                dropTarget<explicitTarget>(runtime);
                const ESM::RefId note = popNamedRecord(runtime);
                if (!note.empty())
                    messages(runtime).addNote(note);
            }
        };

        template <bool explicitTarget>
        class OpRemoveNote : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                dropTarget<explicitTarget>(runtime);
                messages(runtime).removeNote(popNamedRecord(runtime));
            }
        };

        template <bool explicitTarget>
        class OpGetHasNote : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                dropTarget<explicitTarget>(runtime);
                runtime.push(messages(runtime).hasNote(popNamedRecord(runtime)) ? 1 : 0);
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

        std::string popString(Interpreter::Runtime& runtime)
        {
            std::string value(runtime.getStringLiteral(runtime[0].mInteger));
            runtime.pop();
            return value;
        }

        /// fnvshowmessage <message>: ShowMessage with no variables, answered
        /// to the console.
        class OpDebugShowMessage : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string name = popString(runtime);
                FalloutScripts& scripts = falloutScripts();
                const FalloutMessageRuntime::Shown shown = scripts.getMessages().showMessage(
                    scripts.resolveName(name), {}, ESM::RefId::stringRefId("console"));
                report(runtime,
                    "fnvshowmessage: " + name
                        + (!shown.mFound ? " is not a message"
                                         : (shown.mMessageBox ? " (message box)" : " (notification)")
                                    + std::string(": '") + shown.mText + "'"));
            }
        };

        /// fnvbutton <index>: choose the button with that index (the
        /// message's own numbering) in the message box on the screen.
        class OpDebugPressButton : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const int index = runtime[0].mInteger;
                runtime.pop();
                const bool pressed = index >= 0 && falloutScripts().getMessages().pressButton(index);
                report(runtime,
                    "fnvbutton: " + std::to_string(index)
                        + (pressed ? " pressed" : " not pressed (no box open, or it does not show that button)"));
            }
        };

        /// fnvnotes: the notes the player knows, newest first.
        class OpDebugNotes : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                FalloutScripts& scripts = falloutScripts();
                const std::vector<ESM::RefId>& notes = scripts.getMessages().getNotes();
                std::string list;
                for (const ESM::RefId& id : notes)
                {
                    const ESM4::Note* note = scripts.getStore().get<ESM4::Note>().search(id);
                    list += (list.empty() ? "" : ", ")
                        + (note == nullptr ? id.toDebugString() : note->mEditorId + " '" + note->mFullName + "'");
                }
                report(runtime, "fnvnotes: " + std::to_string(notes.size()) + " known: " + list);
            }
        };

        /// fnvaddnote <note>: what AddNote does.
        class OpDebugAddNote : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string name = popString(runtime);
                FalloutScripts& scripts = falloutScripts();
                const bool added = scripts.getMessages().addNote(scripts.resolveName(name));
                report(runtime, "fnvaddnote: " + name + (added ? " added" : " not added (unknown, or known already)"));
            }
        };

        /// fnvnotify "<text>": a corner notification.
        class OpDebugNotify : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                const std::string text = popString(runtime);
                falloutScripts().getMessages().notify({ .mText = text });
                report(runtime, "fnvnotify: '" + text + "'");
            }
        };

        /// fnvmessages: the boxes waiting, the notifications queued, the
        /// notes known.
        class OpDebugMessages : public Interpreter::Opcode0
        {
        public:
            void execute(Interpreter::Runtime& runtime) override
            {
                report(runtime, "fnvmessages: " + falloutScripts().getMessages().describe());
            }
        };
    }

    void installFalloutMessageOpcodes(Interpreter::Interpreter& interpreter)
    {
        namespace Codes = Compiler::Fallout;
        interpreter.installSegment3<OpShowMessage<false>>(Codes::opcodeShowMessage);
        interpreter.installSegment3<OpShowMessage<true>>(Codes::opcodeShowMessageExplicit);
        interpreter.installSegment5<OpGetButtonPressed>(Codes::opcodeGetButtonPressed);
        interpreter.installSegment5<OpAddNote<false>>(Codes::opcodeAddNote);
        interpreter.installSegment5<OpAddNote<true>>(Codes::opcodeAddNoteExplicit);
        interpreter.installSegment5<OpRemoveNote<false>>(Codes::opcodeRemoveNote);
        interpreter.installSegment5<OpRemoveNote<true>>(Codes::opcodeRemoveNoteExplicit);
        interpreter.installSegment5<OpGetHasNote<false>>(Codes::opcodeGetHasNote);
        interpreter.installSegment5<OpGetHasNote<true>>(Codes::opcodeGetHasNoteExplicit);
    }

    void installFalloutMessageDebugOpcodes(Interpreter::Interpreter& interpreter)
    {
        namespace Codes = Compiler::FalloutDebug;
        interpreter.installSegment5<OpDebugShowMessage>(Codes::opcodeShowMessage);
        interpreter.installSegment5<OpDebugPressButton>(Codes::opcodePressButton);
        interpreter.installSegment5<OpDebugNotes>(Codes::opcodeNotes);
        interpreter.installSegment5<OpDebugAddNote>(Codes::opcodeAddNote);
        interpreter.installSegment5<OpDebugNotify>(Codes::opcodeNotify);
        interpreter.installSegment5<OpDebugMessages>(Codes::opcodeMessages);
    }
}
