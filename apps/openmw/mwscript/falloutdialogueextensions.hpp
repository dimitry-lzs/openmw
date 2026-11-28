#ifndef GAME_SCRIPT_FALLOUTDIALOGUEEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTDIALOGUEEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// SayTo, Say, StartConversation, AddTopic, GetTalkedToPC, IsTalking.
    void installFalloutDialogueOpcodes(Interpreter::Interpreter& interpreter);

    /// The console's fnvtalk, fnvchoices, fnvchoose, fnvdialogue, fnvsayto
    /// and fnvbye (with --script-console).
    void installFalloutDialogueDebugOpcodes(Interpreter::Interpreter& interpreter);
}

#endif
