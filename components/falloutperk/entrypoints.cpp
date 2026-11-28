#include "entrypoints.hpp"

#include <array>
#include <cmath>

#include <components/esm4/loadperk.hpp>
#include <components/misc/strings/algorithm.hpp>

namespace FalloutPerk
{
    namespace
    {
        // What each tab of an entry point runs on. The game keeps these lists
        // in the executable (0x01196e94..0x01196edc); every entry point points
        // at one of them.
        constexpr std::array<std::string_view, 1> sOwner{ "Perk Owner" };
        constexpr std::array<std::string_view, 2> sOwnerWeapon{ "Perk Owner", "Weapon" };
        constexpr std::array<std::string_view, 3> sOwnerWeaponTarget{ "Perk Owner", "Weapon", "Target" };
        constexpr std::array<std::string_view, 2> sOwnerTarget{ "Perk Owner", "Target" };
        constexpr std::array<std::string_view, 2> sOwnerAttacker{ "Perk Owner", "Attacker" };
        constexpr std::array<std::string_view, 3> sOwnerAttackerWeapon{ "Perk Owner", "Attacker", "Attacker Weapon" };
        constexpr std::array<std::string_view, 3> sOwnerAttackerAttackee{ "Perk Owner", "Attacker", "Attackee" };
        constexpr std::array<std::string_view, 2> sOwnerItem{ "Perk Owner", "Item" };

        using T = FunctionType;

        // The executable's table at 0x01196ee0 (74 entries of name, tab list
        // and function type), filled by its static initialiser.
        const std::array<EntryPointInfo, sEntryPointCount> sEntryPoints{ {
            { "Calculate Weapon Damage", sOwnerWeaponTarget, T::Value }, // 0
            { "Calculate My Critical Hit Chance", sOwnerWeaponTarget, T::Value },
            { "Calculate My Critical Hit Damage", sOwnerWeaponTarget, T::Value },
            { "Calculate Weapon Attack AP Cost", sOwnerWeapon, T::Value },
            { "Calculate Mine Explode Chance", sOwnerItem, T::Value },
            { "Adjust Range Penalty", sOwnerWeapon, T::Value },
            { "Adjust Limb Damage", sOwnerAttackerWeapon, T::Value },
            { "Calculate Weapon Range", sOwnerWeapon, T::Value },
            { "Calculate To Hit Chance", sOwnerWeaponTarget, T::Value },
            { "Adjust Experience Points", sOwner, T::Value },
            { "Adjust Gained Skill Points", sOwner, T::Value }, // 10
            { "Adjust Book Skill Points", sOwner, T::Value },
            { "Modify Recovered Health", sOwner, T::Value },
            { "Calculate Inventory AP Cost", sOwner, T::Value },
            { "Get Disposition", sOwnerTarget, T::Value },
            { "Get Should Attack", sOwnerAttacker, T::Value },
            { "Get Should Assist", sOwnerAttackerAttackee, T::Value },
            { "Calculate Buy Price", sOwnerItem, T::Value },
            { "Get Bad Karma", sOwner, T::Value },
            { "Get Good Karma", sOwner, T::Value },
            { "Ignore Locked Terminal", sOwner, T::Value }, // 20
            { "Add Leveled List On Death", sOwnerTarget, T::LeveledList },
            { "Get Max Carry Weight", sOwner, T::Value },
            { "Modify Addiction Chance", sOwner, T::Value },
            { "Modify Addiction Duration", sOwner, T::Value },
            { "Modify Positive Chem Duration", sOwner, T::Value },
            { "Adjust Drinking Radiation", sOwner, T::Value },
            { "Activate", sOwnerTarget, T::Activate },
            { "Mysterious Stranger", sOwner, T::Value },
            { "Has Paralyzing Palm", sOwner, T::Value },
            { "Hacking Science Bonus", sOwner, T::Value }, // 30
            { "Ignore Running During Detection", sOwner, T::Value },
            { "Ignore Broken Lock", sOwner, T::Value },
            { "Has Concentrated Fire", sOwner, T::Value },
            { "Calculate Gun Spread", sOwnerWeapon, T::Value },
            { "Player Kill AP Reward", sOwnerWeaponTarget, T::Value },
            { "Modify Enemy Critical Hit Chance", sOwnerWeaponTarget, T::Value },
            { "Reload Speed", sOwnerWeapon, T::Value },
            { "Equip Speed", sOwnerWeapon, T::Value },
            { "Action Point Regen", sOwnerWeapon, T::Value },
            { "Action Point Cost", sOwnerWeapon, T::Value }, // 40
            { "Miss Fortune", sOwner, T::Value },
            { "Modify Run Speed", sOwner, T::Value },
            { "Modify Attack Speed", sOwnerWeapon, T::Value },
            { "Modify Radiation Consumed", sOwner, T::Value },
            { "Has Pip Hacker", sOwner, T::Value },
            { "Has Meltdown", sOwner, T::Value },
            { "See Enemy Health", sOwner, T::Value },
            { "Has Jury Rigging", sOwner, T::Value },
            { "Modify Threat Range", sOwnerWeapon, T::Value },
            { "Modify Threat", sOwnerWeapon, T::Value }, // 50
            { "Has Fast Travel Always", sOwner, T::Value },
            { "Knockdown Chance", sOwnerWeapon, T::Value },
            { "Modify Weapon Strength Req", sOwnerWeapon, T::Value },
            { "Modify Aiming Move Speed", sOwnerWeapon, T::Value },
            { "Modify Light Items", sOwner, T::Value },
            { "Modify Damage Threshold (defender)", sOwnerAttackerWeapon, T::Value },
            { "Modify Chance for Ammo Item", sOwnerWeapon, T::Value },
            { "Modify Damage Threshold (attacker)", sOwnerWeaponTarget, T::Value },
            { "Modify Throwing Velocity", sOwnerWeapon, T::Value },
            { "Chance for Item On Fire", sOwnerWeapon, T::Value }, // 60
            { "Has Unarmed Forward Power Attack", sOwner, T::Value },
            { "Has Unarmed Back Power Attack", sOwner, T::Value },
            { "Has Unarmed Crouched Power Attack", sOwner, T::Value },
            { "Has Unarmed Counter Attack", sOwner, T::Value },
            { "Has Unarmed Left Power Attack", sOwner, T::Value },
            { "Has Unarmed Right Power Attack", sOwner, T::Value },
            { "VATS HelperChance", sOwner, T::Value },
            { "Modify Item Damage", sOwner, T::Value },
            { "Has Improved Detection", sOwner, T::Value },
            { "Has Improved Spotting", sOwner, T::Value }, // 70
            { "Has Improved Item Detection", sOwner, T::Value },
            { "Adjust Explosion Radius", sOwnerWeapon, T::Value },
            { "Adjust Heavy Weapon Weight", sOwner, T::Value },
        } };

        constexpr std::array<std::string_view, sFunctionCount> sFunctionNames{ "Null Function", "Set Value",
            "Add Value", "Multiply Value", "Add Range To Value", "Add Actor Value Mult", "Absolute Value",
            "Negative Absolute Value", "Add Leveled List", "Add Activate Choice" };

        using DataType = ESM4::PerkEntry::DataType;

        /// The game's argument check: the entry point is of the function's
        /// kind, and data, where the entry has any, is of the type the
        /// function reads.
        bool fits(
            const ESM4::PerkEntry& entry, FunctionType entryPointType, FunctionType expected, DataType expectedData)
        {
            if (entryPointType != expected)
                return false;
            return entry.mDataType == DataType::None || entry.mDataType == expectedData;
        }
    }

    const EntryPointInfo* getEntryPoint(int entryPoint)
    {
        if (entryPoint < 0 || entryPoint >= sEntryPointCount)
            return nullptr;
        return &sEntryPoints[static_cast<std::size_t>(entryPoint)];
    }

    std::optional<int> findEntryPoint(std::string_view name)
    {
        for (int i = 0; i < sEntryPointCount; ++i)
            if (Misc::StringUtils::ciEqual(sEntryPoints[static_cast<std::size_t>(i)].mName, name))
                return i;
        return std::nullopt;
    }

    std::string_view getFunctionName(int function)
    {
        if (function < 0 || function >= sFunctionCount)
            return "unknown function";
        return sFunctionNames[static_cast<std::size_t>(function)];
    }

    FunctionType getFunctionType(Function function)
    {
        switch (function)
        {
            case Function::AddLeveledList:
                return FunctionType::LeveledList;
            case Function::AddActivateChoice:
                return FunctionType::Activate;
            default:
                return FunctionType::Value;
        }
    }

    int getArgumentCount(FunctionType type)
    {
        // The executable's argument counts by type, at 0x01197400.
        switch (type)
        {
            case FunctionType::Value:
            case FunctionType::LeveledList:
                return 1;
            case FunctionType::Activate:
                return 2;
            case FunctionType::Special:
                return 0;
        }
        return 0;
    }

    bool applyValueFunction(
        const ESM4::PerkEntry& entry, FunctionType entryPointType, float& value, const ValueInputs& inputs)
    {
        switch (static_cast<Function>(entry.mFunction))
        {
            case Function::SetValue:
            case Function::AddValue:
            case Function::MultiplyValue:
            {
                // The game reads its one value without checking it is there
                // (and fails on an entry without data); here such an entry
                // does nothing.
                if (!fits(entry, entryPointType, FunctionType::Value, DataType::OneValue)
                    || entry.mDataType == DataType::None)
                    return false;
                const float data = entry.mValue1;
                if (entry.mFunction == static_cast<std::uint8_t>(Function::SetValue))
                    value = data;
                else if (entry.mFunction == static_cast<std::uint8_t>(Function::AddValue))
                    value += data;
                else
                    value *= data;
                return true;
            }
            case Function::AddRangeToValue:
                if (!fits(entry, entryPointType, FunctionType::Value, DataType::TwoValues)
                    || entry.mDataType == DataType::None)
                    return false;
                value += inputs.mRandom ? inputs.mRandom(entry.mValue1, entry.mValue2) : entry.mValue1;
                return true;
            case Function::AddActorValueMult:
            {
                if (!fits(entry, entryPointType, FunctionType::Value, DataType::TwoValues)
                    || entry.mDataType == DataType::None)
                    return false;
                // The first value is the multiplier, the second the actor value
                // (whose whole-number value is read).
                const int code = static_cast<int>(entry.mValue2);
                const float actorValue = inputs.mActorValue ? inputs.mActorValue(code) : 0.f;
                value += static_cast<float>(static_cast<int>(actorValue)) * entry.mValue1;
                return true;
            }
            case Function::AbsoluteValue:
                if (!fits(entry, entryPointType, FunctionType::Value, DataType::None))
                    return false;
                value = std::abs(value);
                return true;
            case Function::NegativeAbsoluteValue:
                if (!fits(entry, entryPointType, FunctionType::Value, DataType::None))
                    return false;
                value = -std::abs(value);
                return true;
            default:
                return false;
        }
    }
}
