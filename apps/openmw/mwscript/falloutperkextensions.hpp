#ifndef GAME_SCRIPT_FALLOUTPERKEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTPERKEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// FNV script functions of the perks, tag skills and levelling family
    /// (MWMechanics::FalloutPerks).
    void installFalloutPerkOpcodes(Interpreter::Interpreter& interpreter);

    /// The fnvperks, fnvperkchoices, fnvperkcall, fnvperkentry, fnvlevelup and
    /// fnvtagskill console commands.
    void installFalloutPerkDebugOpcodes(Interpreter::Interpreter& interpreter);
}

#endif
