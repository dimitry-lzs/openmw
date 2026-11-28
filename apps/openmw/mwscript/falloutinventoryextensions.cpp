#include "falloutinventoryextensions.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

#include <components/compiler/opcodes.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm/formid.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/opcodes.hpp>
#include <components/interpreter/runtime.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/falloutinventory.hpp"

#include "../mwworld/cellref.hpp"
#include "../mwworld/ptr.hpp"

#include "falloutinterpretercontext.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace FalloutInventoryOps
    {
        namespace
        {
            namespace Inv = MWMechanics::FalloutInventory;

            FalloutInterpreterContext& context(Interpreter::Runtime& runtime)
            {
                return static_cast<FalloutInterpreterContext&>(runtime.getContext());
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

            std::string popName(Interpreter::Runtime& runtime)
            {
                std::string name(runtime.getStringLiteral(runtime[0].mInteger));
                runtime.pop();
                return name;
            }

            /// An item argument: the record the source names. A name the files do not declare is
            /// reported and gives nothing.
            ESM::FormId popItem(Interpreter::Runtime& runtime, std::string_view call)
            {
                const std::string name = popName(runtime);
                const ESM::RefId id = context(runtime).getScripts().resolveName(name);
                if (const ESM::FormId* formId = id.getIf<ESM::FormId>())
                    return *formId;
                Log(Debug::Warning) << "Fallout script " << call << ": " << name << " names no record";
                return {};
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

            /// The optional integers of a segment 3 call: those passed, then the defaults.
            template <std::size_t N>
            std::array<int, N> popOptional(Interpreter::Runtime& runtime, unsigned int passed)
            {
                std::array<int, N> values{};
                for (unsigned int i = 0; i < passed; ++i)
                {
                    const int value = popInteger(runtime);
                    if (i < N)
                        values[i] = value;
                }
                return values;
            }

            /// `AddItem <item> <count> [hide message]`
            template <class Target>
            class OpAddItem : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::FormId item = popItem(runtime, "AddItem");
                    const int count = popInteger(runtime);
                    const auto [silent] = popOptional<1>(runtime, arg0);
                    if (!ptr.isEmpty() && !item.isZeroOrUnset())
                        Inv::addItem(ptr, item, count, silent == 1);
                }
            };

            /// `AddItemHealthPercent <item> <count> <health fraction> [hide message]`
            template <class Target>
            class OpAddItemHealthPercent : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::FormId item = popItem(runtime, "AddItemHealthPercent");
                    const int count = popInteger(runtime);
                    const float health = popFloat(runtime);
                    const auto [silent] = popOptional<1>(runtime, arg0);
                    if (!ptr.isEmpty() && !item.isZeroOrUnset())
                        Inv::addItem(ptr, item, count, silent == 1, health);
                }
            };

            /// `RemoveItem <item> <count> [hide message]`
            template <class Target>
            class OpRemoveItem : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::FormId item = popItem(runtime, "RemoveItem");
                    const int count = popInteger(runtime);
                    const auto [silent] = popOptional<1>(runtime, arg0);
                    if (!ptr.isEmpty() && !item.isZeroOrUnset())
                        Inv::removeItem(ptr, item, count, silent != 0);
                }
            };

            /// `RemoveAllItems [target container] [retain ownership] [hide message]`
            template <class Target>
            class OpRemoveAllItems : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    MWWorld::Ptr target;
                    if (arg0 > 0)
                    {
                        const std::string name = popName(runtime);
                        FalloutScripts& scripts = context(runtime).getScripts();
                        target = scripts.findReference(scripts.resolveName(name));
                        if (target.isEmpty())
                            Log(Debug::Warning) << "Fallout script RemoveAllItems: " << name
                                                << " is not a reference; the items are removed";
                        --arg0;
                    }
                    const auto [retain, silent] = popOptional<2>(runtime, arg0);
                    if (!ptr.isEmpty())
                        Inv::removeAllItems(ptr, target, retain != 0, silent != 0);
                }
            };

            /// `EquipItem <item> [no unequip] [hide message]`
            template <class Target>
            class OpEquipItem : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::FormId item = popItem(runtime, "EquipItem");
                    const auto [lock, silent] = popOptional<2>(runtime, arg0);
                    if (!ptr.isEmpty() && !item.isZeroOrUnset())
                        Inv::equipItem(ptr, item, lock > 0, silent != 0);
                }
            };

            /// `UnequipItem <item> [no equip] [hide message]`
            template <class Target>
            class OpUnequipItem : public Interpreter::Opcode1
            {
            public:
                void execute(Interpreter::Runtime& runtime, unsigned int arg0) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::FormId item = popItem(runtime, "UnequipItem");
                    const auto [lock, silent] = popOptional<2>(runtime, arg0);
                    if (!ptr.isEmpty() && !item.isZeroOrUnset())
                        Inv::unequipItem(ptr, item, lock > 0, silent != 0);
                }
            };

            template <class Target>
            class OpGetItemCount : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::FormId item = popItem(runtime, "GetItemCount");
                    const int count = item.isZeroOrUnset() ? 0 : Inv::getItemCount(ptr, item);
                    Log(Debug::Verbose) << "Fallout script GetItemCount " << ESM::RefId(item) << ": " << count << " ("
                                        << context(runtime).getScripts().describe(context(runtime).getInstance())
                                        << ")";
                    runtime.push(count);
                }
            };

            template <class Target>
            class OpGetEquipped : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::FormId item = popItem(runtime, "GetEquipped");
                    runtime.push(!item.isZeroOrUnset() && Inv::isEquipped(ptr, item) ? 1 : 0);
                }
            };

            /// `Drop <item> <count>`: out of the inventory. Placing it in the world is the world
            /// pickup target's; until then it is only removed.
            template <class Target>
            class OpDrop : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const MWWorld::Ptr ptr = Target()(runtime);
                    const ESM::FormId item = popItem(runtime, "Drop");
                    const int count = popInteger(runtime);
                    if (ptr.isEmpty() || item.isZeroOrUnset())
                        return;
                    Inv::removeItem(ptr, item, count, true);
                    Log(Debug::Info) << "Fallout script Drop: the item is not placed in the world (not implemented)";
                }
            };

            FalloutScripts& scripts()
            {
                return MWBase::Environment::get().getScriptManager()->getFalloutScripts();
            }

            MWWorld::Ptr resolveReference(std::string_view name)
            {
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
                    record = scripts().resolveName(name);
                if (record.empty())
                    return {};
                return scripts().findReference(record);
            }

            void report(Interpreter::Runtime& runtime, const std::string& text)
            {
                runtime.getContext().report(text);
                Log(Debug::Info) << text;
            }

            /// `fnvinv <record>`: every stack and where it came from.
            class OpInventory : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string record = popName(runtime);
                    const MWWorld::Ptr ptr = resolveReference(record);
                    if (ptr.isEmpty())
                    {
                        report(runtime, "fnvinv: " + record + " is not a loaded reference");
                        return;
                    }
                    report(runtime, "fnvinv " + record + ": " + Inv::describe(ptr));
                    const Inv::Stats& stats = Inv::getStats();
                    Log(Debug::Info) << "fnvinv: " << stats.mBuilt << " inventories built, " << stats.mLevelledResolved
                                     << " levelled entries resolved, " << stats.mRenderingDiffers
                                     << " NPCs drawn in other armour than they wear, " << stats.mMicroseconds
                                     << " us in all (" << (stats.mBuilt == 0 ? 0.0 : stats.mMicroseconds / stats.mBuilt)
                                     << " us each)";
                }
            };

            /// `fnvinvcall <record> <function> <item> <count>`: additem, removeitem, equipitem,
            /// unequipitem, count (GetItemCount), equipped (GetEquipped) or removeallitems (the
            /// item is then the target, "-" for none), made from the console. (GetItemCount is a
            /// Morrowind function name, which the console's dialect will not take as a word.)
            class OpInventoryCall : public Interpreter::Opcode0
            {
            public:
                void execute(Interpreter::Runtime& runtime) override
                {
                    const std::string record = popName(runtime);
                    const std::string function = popName(runtime);
                    const std::string itemName = popName(runtime);
                    const int count = static_cast<int>(std::lround(popFloat(runtime)));

                    const MWWorld::Ptr ptr = resolveReference(record);
                    if (ptr.isEmpty())
                    {
                        report(runtime, "fnvinvcall: " + record + " is not a loaded reference");
                        return;
                    }
                    const auto is = [&](std::string_view name) { return Misc::StringUtils::ciEqual(function, name); };
                    if (is("removeallitems"))
                    {
                        const MWWorld::Ptr target = itemName == "-" ? MWWorld::Ptr() : resolveReference(itemName);
                        Inv::removeAllItems(ptr, target, false, false);
                        report(runtime, "fnvinvcall " + record + " removeallitems " + itemName + ": done");
                        return;
                    }
                    const ESM::RefId id = scripts().resolveName(itemName);
                    const ESM::FormId* item = id.getIf<ESM::FormId>();
                    if (item == nullptr)
                    {
                        report(runtime, "fnvinvcall: " + itemName + " names no record");
                        return;
                    }
                    std::string result;
                    if (is("additem"))
                        result = std::to_string(Inv::addItem(ptr, *item, count, false)) + " added";
                    else if (is("removeitem"))
                        result = std::to_string(Inv::removeItem(ptr, *item, count, false)) + " removed";
                    else if (is("equipitem"))
                        result = Inv::equipItem(ptr, *item, count > 0, false) ? "worn" : "not worn";
                    else if (is("unequipitem"))
                        result = Inv::unequipItem(ptr, *item, count > 0, false) ? "taken off" : "was not worn";
                    else if (is("count"))
                        result = std::to_string(Inv::getItemCount(ptr, *item));
                    else if (is("equipped"))
                        result = Inv::isEquipped(ptr, *item) ? "1" : "0";
                    else
                    {
                        report(runtime, "fnvinvcall: unknown function " + function);
                        return;
                    }
                    report(runtime,
                        "fnvinvcall " + record + " " + function + " " + itemName + " " + std::to_string(count) + ": "
                            + result);
                }
            };
        }
    }

    void installFalloutInventoryOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutInventoryOps;
        namespace Codes = Compiler::Fallout;
        interpreter.installSegment3<OpAddItem<ImplicitTarget>>(Codes::opcodeAddItem);
        interpreter.installSegment3<OpAddItem<ExplicitTarget>>(Codes::opcodeAddItemExplicit);
        interpreter.installSegment3<OpAddItemHealthPercent<ImplicitTarget>>(Codes::opcodeAddItemHealthPercent);
        interpreter.installSegment3<OpAddItemHealthPercent<ExplicitTarget>>(Codes::opcodeAddItemHealthPercentExplicit);
        interpreter.installSegment3<OpRemoveItem<ImplicitTarget>>(Codes::opcodeRemoveItem);
        interpreter.installSegment3<OpRemoveItem<ExplicitTarget>>(Codes::opcodeRemoveItemExplicit);
        interpreter.installSegment3<OpRemoveAllItems<ImplicitTarget>>(Codes::opcodeRemoveAllItems);
        interpreter.installSegment3<OpRemoveAllItems<ExplicitTarget>>(Codes::opcodeRemoveAllItemsExplicit);
        interpreter.installSegment3<OpEquipItem<ImplicitTarget>>(Codes::opcodeEquipItem);
        interpreter.installSegment3<OpEquipItem<ExplicitTarget>>(Codes::opcodeEquipItemExplicit);
        interpreter.installSegment3<OpUnequipItem<ImplicitTarget>>(Codes::opcodeUnequipItem);
        interpreter.installSegment3<OpUnequipItem<ExplicitTarget>>(Codes::opcodeUnequipItemExplicit);
        interpreter.installSegment5<OpGetItemCount<ImplicitTarget>>(Codes::opcodeGetItemCount);
        interpreter.installSegment5<OpGetItemCount<ExplicitTarget>>(Codes::opcodeGetItemCountExplicit);
        interpreter.installSegment5<OpGetEquipped<ImplicitTarget>>(Codes::opcodeGetEquipped);
        interpreter.installSegment5<OpGetEquipped<ExplicitTarget>>(Codes::opcodeGetEquippedExplicit);
        interpreter.installSegment5<OpDrop<ImplicitTarget>>(Codes::opcodeDrop);
        interpreter.installSegment5<OpDrop<ExplicitTarget>>(Codes::opcodeDropExplicit);
    }

    void installFalloutInventoryDebugOpcodes(Interpreter::Interpreter& interpreter)
    {
        using namespace FalloutInventoryOps;
        interpreter.installSegment5<OpInventory>(Compiler::FalloutDebug::opcodeInventory);
        interpreter.installSegment5<OpInventoryCall>(Compiler::FalloutDebug::opcodeInventoryCall);
    }
}
