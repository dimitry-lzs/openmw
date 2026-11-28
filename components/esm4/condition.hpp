#ifndef OPENMW_COMPONENTS_ESM4_CONDITION_H
#define OPENMW_COMPONENTS_ESM4_CONDITION_H

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>

#include <components/esm/formid.hpp>

namespace ESM4
{
    class Reader;

    /// What a condition function's parameter holds. Every kind from `Form`
    /// on names a record, and the reader adjusts it to the load order; the
    /// rest are numbers whose meaning the function decides.
    enum class ConditionParam : std::uint8_t
    {
        None,
        Float,
        Integer,
        QuestObjective,
        QuestStage,
        VariableName, // the index of a script local (SLSD), not a name
        VatsValueParam, // a record or a number, depending on the first parameter
        ActorValue,
        Alignment,
        Axis,
        BodyLocation,
        CreatureType,
        CrimeType,
        CriticalStage,
        EquipType,
        FormType,
        MenuMode,
        MiscStat,
        PlayerAction,
        Sex,
        VatsValueFunction,
        // records
        Form,
        Actor,
        ActorBase,
        Armor,
        BaseEffect,
        BaseObject,
        Casino,
        Cell,
        Challenge,
        Class,
        EffectItem,
        EncounterZone,
        Faction,
        FormList,
        Furniture,
        Global,
        Idle,
        InventoryObject,
        Note,
        Owner,
        Package,
        Perk,
        Quest,
        Race,
        Reference,
        Region,
        Reputation,
        VoiceType,
        Weapon,
        Weather,
        Worldspace,
    };

    /// Where a function's name in the table was confirmed.
    enum class ConditionNameSource : std::uint8_t
    {
        /// The game's own scripts call it by this index (their compiled
        /// bytecode against their source) and the public list agrees.
        ScriptsAndList,
        /// Only the public list (xEdit's FNV definitions) names it: no script
        /// in the game or its add-ons calls it.
        ListOnly,
    };

    struct ConditionFunctionInfo
    {
        std::uint16_t mIndex;
        std::string_view mName;
        std::array<ConditionParam, 2> mParams;
        ConditionNameSource mSource;
    };

    /// Every condition function of Fallout: New Vegas (indices below 0x1000).
    std::span<const ConditionFunctionInfo> getConditionFunctions();
    const ConditionFunctionInfo* findConditionFunction(std::uint16_t index);
    /// Case-insensitive.
    const ConditionFunctionInfo* findConditionFunction(std::string_view name);

    bool isFormParam(ConditionParam param);
    /// Parameters a function takes a reference for. When the record leaves
    /// one empty, the evaluator fills in the other party to the condition.
    bool isReferenceParam(ConditionParam param);

    enum class ConditionComparison : std::uint8_t
    {
        Equal = 0,
        NotEqual = 1,
        Greater = 2,
        GreaterOrEqual = 3,
        Less = 4,
        LessOrEqual = 5,
    };

    enum class ConditionRunOn : std::uint32_t
    {
        Subject = 0,
        Target = 1,
        Reference = 2,
        CombatTarget = 3,
        LinkedReference = 4,
    };

    /// One CTDA subrecord.
    struct Condition
    {
        // The type byte: the comparison in the top three bits, flags below.
        static constexpr std::uint8_t sFlagOr = 0x01;
        static constexpr std::uint8_t sFlagRunOnTarget = 0x02; // older files; folded into mRunOn
        static constexpr std::uint8_t sFlagUseGlobal = 0x04;
        static constexpr std::uint8_t sFlagRunOnReference = 0x08; // older files; folded into mRunOn

        /// The raw comparison code: 0..5 are ConditionComparison, anything
        /// above compares true (as the original does).
        std::uint8_t mComparison = 0;
        /// The type byte's flags, minus the two run-on ones.
        std::uint8_t mFlags = 0;
        float mValue = 0.f;
        /// The comparison value when sFlagUseGlobal is set.
        ESM::FormId mGlobal;
        std::uint16_t mFunction = 0;
        /// Each parameter's four bytes as stored. Where the function takes a
        /// record there, mForms holds it adjusted to the load order.
        std::array<std::uint32_t, 2> mParams = {};
        std::array<ESM::FormId, 2> mForms = {};
        /// 0..4 are ConditionRunOn. IsFacingUp and IsLeftUp keep an
        /// animation group in this field instead.
        std::uint32_t mRunOn = 0;
        ESM::FormId mReference;

        bool isOr() const { return mFlags & sFlagOr; }
        bool usesGlobal() const { return mFlags & sFlagUseGlobal; }
        std::int32_t getInt(std::size_t i) const { return static_cast<std::int32_t>(mParams[i]); }
        float getFloat(std::size_t i) const;
        bool isForm(std::size_t i) const;

        /// Read the current CTDA subrecord. Takes the 28-byte FO3/FNV form,
        /// the 24-byte TES4 form and the 20-byte form without run-on fields.
        /// \return false when the subrecord is shorter than 20 bytes; the
        /// subrecord is consumed either way.
        bool load(Reader& reader);

        /// The same from bytes; \a adjust maps a stored FormId to the load
        /// order (the reader's adjustFormId). Used by load() and the tests.
        bool decode(std::span<const std::uint8_t> data, const std::function<ESM::FormId(std::uint32_t)>& adjust);
    };

    /// The six comparisons, with the original's rule that a code outside
    /// them holds.
    bool compareCondition(std::uint8_t comparison, float value, float against);

    /// What one item said: its value, and whether its failure was a
    /// disposition failure (the ones dialogue reports differently).
    struct ConditionItemResult
    {
        bool mValue = false;
        bool mDispositionFailure = false;
    };

    struct ConditionListResult
    {
        bool mValue = true;
        /// The list failed only because of disposition: no item failed for
        /// any other reason.
        bool mDispositionFailure = false;
        /// Items evaluated before the result was settled.
        std::size_t mEvaluated = 0;
    };

    /// Combine a condition list the way the game does: an item whose OR
    /// flag is set is OR-ed with the item after it, so `A or, B, C` is
    /// `(A || B) && C` -- OR binds tighter than AND. An OR group already true
    /// skips its remaining items, and the list stops at the first item or
    /// group that is false for a reason other than disposition. An empty
    /// list is true. \a skip (optional) marks items to treat as true without
    /// evaluating them.
    ConditionListResult combineConditions(std::span<const Condition> conditions,
        const std::function<ConditionItemResult(const Condition&)>& evaluate,
        const std::function<bool(const Condition&)>& skip = {});
    /// What evaluating one item needs from the world. \a Ref is the
    /// engine's handle on a placed reference; a default-constructed one is
    /// "none" and answers isEmpty().
    template <class Ref>
    class ConditionWorld
    {
    public:
        virtual ~ConditionWorld() = default;

        virtual Ref getCombatTarget(const Ref& actor) = 0;
        virtual Ref getLinkedReference(const Ref& ref) = 0;
        /// The placed reference a condition names (run on Reference).
        virtual Ref getReference(const ESM::FormId& id) = 0;
        /// A global's current value; nullopt when there is no such global.
        virtual std::optional<float> getGlobal(const ESM::FormId& id) = 0;
        /// Run the item's function on \a runOn. \a defaultParam is what
        /// stands in for an empty reference parameter. nullopt: the function
        /// cannot be evaluated (unknown to the engine, or it needs a
        /// reference and \a runOn is empty), which makes the item false.
        virtual std::optional<double> call(const Condition& condition, const Ref& runOn, const Ref& defaultParam) = 0;
    };

    /// The GetDisposition and HasFriendDisposition rule: when one of these
    /// fails, the failure is about disposition, which dialogue reports
    /// differently from an ordinary false.
    bool isDispositionFailure(const Condition& condition);

    struct ConditionItemTrace
    {
        std::optional<double> mFunctionValue;
        float mComparedWith = 0.f;
        bool mRunOnEmpty = false;
    };

    /// One item, as the game evaluates it: pick what the function runs on
    /// (\a subject is the one the conditions are asked about, \a target the
    /// other party, e.g. the player in dialogue), fill an empty reference
    /// parameter with the other party, call, and compare the value with the
    /// item's number or global.
    template <class Ref>
    ConditionItemResult evaluateConditionItem(const Condition& condition, const Ref& subject, const Ref& target,
        ConditionWorld<Ref>& world, ConditionItemTrace* trace = nullptr)
    {
        Ref runOn = subject;
        Ref other = target;
        switch (static_cast<ConditionRunOn>(condition.mRunOn))
        {
            case ConditionRunOn::Subject:
                break;
            case ConditionRunOn::Target:
                runOn = target;
                other = subject;
                break;
            case ConditionRunOn::Reference:
                runOn = condition.mReference.isSet() ? world.getReference(condition.mReference) : Ref();
                break;
            case ConditionRunOn::CombatTarget:
                runOn = subject.isEmpty() ? Ref() : world.getCombatTarget(subject);
                other = subject;
                break;
            case ConditionRunOn::LinkedReference:
                runOn = subject.isEmpty() ? Ref() : world.getLinkedReference(subject);
                other = Ref();
                break;
            default:
                // IsFacingUp and IsLeftUp keep an animation group here; they
                // run on the subject.
                break;
        }

        Ref defaultParam;
        if (condition.mParams[0] == 0)
            if (const ConditionFunctionInfo* info = findConditionFunction(condition.mFunction))
                if (isReferenceParam(info->mParams[0]))
                    defaultParam = other;

        ConditionItemResult result;
        const std::optional<double> value = world.call(condition, runOn, defaultParam);
        if (trace != nullptr)
        {
            trace->mFunctionValue = value;
            trace->mRunOnEmpty = runOn.isEmpty();
        }
        if (!value)
            return result;

        // A global that does not resolve compares as zero, which is what the
        // game's storage for it holds then.
        const float against
            = condition.usesGlobal() ? world.getGlobal(condition.mGlobal).value_or(0.f) : condition.mValue;
        if (trace != nullptr)
            trace->mComparedWith = against;
        result.mValue = compareCondition(condition.mComparison, static_cast<float>(*value), against);
        result.mDispositionFailure = !result.mValue && isDispositionFailure(condition);
        return result;
    }
}

#endif
