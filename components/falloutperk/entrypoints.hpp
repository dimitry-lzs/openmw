#ifndef OPENMW_COMPONENTS_FALLOUTPERK_ENTRYPOINTS_H
#define OPENMW_COMPONENTS_FALLOUTPERK_ENTRYPOINTS_H

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>

namespace ESM4
{
    struct PerkEntry;
}

namespace FalloutPerk
{
    /// What an entry point hands its perks' functions: a number to change, a
    /// levelled list to add, a list of activation choices, or nothing.
    enum class FunctionType : std::uint8_t
    {
        Value = 0,
        LeveledList = 1,
        Activate = 2,
        Special = 3,
    };

    /// An entry point entry's function (DATA's second byte).
    enum class Function : std::uint8_t
    {
        None = 0,
        SetValue = 1,
        AddValue = 2,
        MultiplyValue = 3,
        AddRangeToValue = 4,
        AddActorValueMult = 5,
        AbsoluteValue = 6,
        NegativeAbsoluteValue = 7,
        AddLeveledList = 8,
        AddActivateChoice = 9,
    };

    constexpr int sEntryPointCount = 74;
    constexpr int sFunctionCount = 10;

    /// The entry points the engine asks about by number (the game's numbers).
    namespace EntryPoint
    {
        constexpr int CalculateWeaponDamage = 0;
        constexpr int AdjustExperiencePoints = 9;
        constexpr int AdjustGainedSkillPoints = 10;
        constexpr int AdjustBookSkillPoints = 11;
        constexpr int GetMaxCarryWeight = 22;
        constexpr int Activate = 27;
        constexpr int ModifyDamageThresholdDefender = 56;
    }

    struct EntryPointInfo
    {
        std::string_view mName;
        /// What each tab's conditions run on, in order: the perk's owner
        /// first, then the forms the caller passes.
        std::span<const std::string_view> mTabs;
        FunctionType mType;
    };

    /// The game's entry point table. Null outside 0..73.
    const EntryPointInfo* getEntryPoint(int entryPoint);
    /// By name, ignoring case.
    std::optional<int> findEntryPoint(std::string_view name);

    std::string_view getFunctionName(int function);
    /// The kind of entry point a function works on.
    FunctionType getFunctionType(Function function);
    /// How many arguments an entry point of this kind passes its functions.
    int getArgumentCount(FunctionType type);

    /// What a value function may need besides its own data.
    struct ValueInputs
    {
        /// The perk owner's current actor value (Add Actor Value Mult).
        std::function<float(int code)> mActorValue;
        /// A uniform random number between the two (Add Range To Value).
        std::function<float(float low, float high)> mRandom;
    };

    /// Apply one entry point entry's function to \a value, as the game's
    /// value functions do. \a entryPointType is the kind of entry point the
    /// entry is on. \return false when the entry is not a value function that
    /// fits (wrong kind of entry point, wrong data type, missing data): the
    /// game skips such an entry with a warning, and \a value is unchanged.
    bool applyValueFunction(
        const ESM4::PerkEntry& entry, FunctionType entryPointType, float& value, const ValueInputs& inputs);
}

#endif
