#ifndef GAME_SCRIPT_FALLOUTMESSAGEEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTMESSAGEEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// ShowMessage, GetButtonPressed, AddNote, RemoveNote, GetHasNote.
    void installFalloutMessageOpcodes(Interpreter::Interpreter& interpreter);

    /// fnvshowmessage, fnvbutton, fnvnotes, fnvaddnote, fnvnotify,
    /// fnvmessages (console, --script-console).
    void installFalloutMessageDebugOpcodes(Interpreter::Interpreter& interpreter);
}

#endif
