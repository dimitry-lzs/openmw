#ifndef GAME_SCRIPT_FALLOUTACTORVALUEEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTACTORVALUEEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// The actor value family of the Fallout function set (GetAV, SetAV, ModAV,
    /// ForceAV, DamageAV, RestoreAV, GetBaseAV, GetPermanentAV, GetLevel,
    /// RewardXP, RewardKarma, GetXPForNextLevel).
    void installFalloutActorValueOpcodes(Interpreter::Interpreter& interpreter);

    /// The console's view of them: `fnvav <record>` and `fnvavcall <record>
    /// <function> <actor value> <value>`.
    void installFalloutActorValueDebugOpcodes(Interpreter::Interpreter& interpreter);
}

#endif
