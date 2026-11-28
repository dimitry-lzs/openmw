#ifndef GAME_SCRIPT_FALLOUTINVENTORYEXTENSIONS_H
#define GAME_SCRIPT_FALLOUTINVENTORYEXTENSIONS_H

namespace Interpreter
{
    class Interpreter;
}

namespace MWScript
{
    /// The inventory family of the Fallout function set: AddItem, AddItemHealthPercent, RemoveItem,
    /// RemoveAllItems, GetItemCount, EquipItem, UnequipItem, GetEquipped, Drop.
    void installFalloutInventoryOpcodes(Interpreter::Interpreter& interpreter);

    /// The console's view: `fnvinv <record>` and `fnvinvcall <record> <function> <item> <count>`.
    void installFalloutInventoryDebugOpcodes(Interpreter::Interpreter& interpreter);
}

#endif
