#include "falloutmessageextensions.hpp"

#include "extensions.hpp"
#include "opcodes.hpp"

namespace Compiler
{
    void registerFalloutMessageExtensions(Extensions& extensions)
    {
        // Call sites in FalloutNV.esm's SCPT sources, stage and dialogue
        // results (workspace tools/fnv-messages-census.py --calls).
        //
        // ShowMessage <message> [variable ...] [duration]: as many variables
        // as the message's text has conversions (at most nine), then an
        // optional whole number of seconds. The opcode tells them apart by
        // counting the text's conversions, as the game's compiler does.
        extensions.registerInstruction(
            "showmessage", "c/ffffffffff", Fallout::opcodeShowMessage, Fallout::opcodeShowMessageExplicit); // 1001
        // Notes always belong to the player, whoever the call names.
        extensions.registerInstruction("addnote", "c", Fallout::opcodeAddNote, Fallout::opcodeAddNoteExplicit); // 141
        extensions.registerInstruction(
            "removenote", "c", Fallout::opcodeRemoveNote, Fallout::opcodeRemoveNoteExplicit); // 11
        extensions.registerFunction(
            "gethasnote", 'l', "c", Fallout::opcodeGetHasNote, Fallout::opcodeGetHasNoteExplicit); // 70
    }
}
