#include "condition.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

#include <components/misc/strings/lower.hpp>

#include "reader.hpp"

namespace ESM4
{
    namespace
    {
        // GetVATSValue's second parameter is a record for these first
        // parameters (weapon, weapon list, target, target list, critical
        // effect, critical effect list) and a number for the rest.
        constexpr std::uint16_t sGetVatsValue = 408;

        bool isVatsValueForm(std::uint32_t function)
        {
            switch (function)
            {
                case 0:
                case 1:
                case 2:
                case 3:
                case 9:
                case 10:
                    return true;
                default:
                    return false;
            }
        }

        std::uint32_t readU32(std::span<const std::uint8_t> data, std::size_t offset)
        {
            std::uint32_t value = 0;
            std::memcpy(&value, data.data() + offset, sizeof(value));
            return value;
        }
    }

    bool isFormParam(ConditionParam param)
    {
        return param >= ConditionParam::Form;
    }

    bool isReferenceParam(ConditionParam param)
    {
        return param == ConditionParam::Reference || param == ConditionParam::Actor;
    }

    const ConditionFunctionInfo* findConditionFunction(std::uint16_t index)
    {
        const std::span<const ConditionFunctionInfo> table = getConditionFunctions();
        const auto found = std::lower_bound(table.begin(), table.end(), index,
            [](const ConditionFunctionInfo& info, std::uint16_t value) { return info.mIndex < value; });
        if (found == table.end() || found->mIndex != index)
            return nullptr;
        return &*found;
    }

    const ConditionFunctionInfo* findConditionFunction(std::string_view name)
    {
        const std::string lowered = Misc::StringUtils::lowerCase(name);
        for (const ConditionFunctionInfo& info : getConditionFunctions())
            if (Misc::StringUtils::lowerCase(info.mName) == lowered)
                return &info;
        return nullptr;
    }

    float Condition::getFloat(std::size_t i) const
    {
        float value = 0.f;
        std::memcpy(&value, &mParams[i], sizeof(value));
        return value;
    }

    bool Condition::isForm(std::size_t i) const
    {
        if (i == 1 && mFunction == sGetVatsValue)
            return isVatsValueForm(mParams[0]);
        const ConditionFunctionInfo* info = findConditionFunction(mFunction);
        return info != nullptr && isFormParam(info->mParams[i]);
    }

    bool Condition::decode(std::span<const std::uint8_t> data, const std::function<ESM::FormId(std::uint32_t)>& adjust)
    {
        *this = Condition();
        if (data.size() < 20)
            return false;

        const std::uint8_t type = data[0];
        mComparison = type >> 5;
        mFlags = type & 0x1f;

        const std::uint32_t value = readU32(data, 4);
        std::memcpy(&mValue, &value, sizeof(mValue));
        mFunction = static_cast<std::uint16_t>(readU32(data, 8) & 0xffff);
        mParams = { readU32(data, 12), readU32(data, 16) };
        if (data.size() >= 24)
            mRunOn = readU32(data, 20);
        const std::uint32_t reference = data.size() >= 28 ? readU32(data, 24) : 0;

        // Files older than the run-on field said "run on target" and "run on
        // reference" in the type byte; the game folds them into the field.
        if (mFlags & sFlagRunOnTarget)
        {
            mRunOn = static_cast<std::uint32_t>(ConditionRunOn::Target);
            mFlags &= ~sFlagRunOnTarget;
        }
        if (mFlags & sFlagRunOnReference)
        {
            mRunOn = static_cast<std::uint32_t>(ConditionRunOn::Reference);
            mFlags &= ~sFlagRunOnReference;
        }

        if (usesGlobal() && value != 0)
            mGlobal = adjust(value);
        for (std::size_t i = 0; i < 2; ++i)
            if (mParams[i] != 0 && isForm(i))
                mForms[i] = adjust(mParams[i]);
        if (reference != 0)
            mReference = adjust(reference);
        return true;
    }

    bool Condition::load(Reader& reader)
    {
        const std::size_t size = reader.subRecordHeader().dataSize;
        std::vector<std::uint8_t> data(size);
        if (size > 0)
            reader.get(data.data(), size);
        return decode(data, [&reader](std::uint32_t raw) {
            ESM::FormId id = ESM::FormId::fromUint32(raw);
            reader.adjustFormId(id);
            return id;
        });
    }

    bool compareCondition(std::uint8_t comparison, float value, float against)
    {
        switch (static_cast<ConditionComparison>(comparison))
        {
            case ConditionComparison::Equal:
                return value == against;
            case ConditionComparison::NotEqual:
                return value != against;
            case ConditionComparison::Greater:
                return value > against;
            case ConditionComparison::GreaterOrEqual:
                return value >= against;
            case ConditionComparison::Less:
                return value < against;
            case ConditionComparison::LessOrEqual:
                return value <= against;
        }
        return true;
    }

    bool isDispositionFailure(const Condition& condition)
    {
        constexpr std::uint16_t getDisposition = 76;
        constexpr std::uint16_t hasFriendDisposition = 403;
        if (condition.mFunction == hasFriendDisposition)
            return true;
        if (condition.mFunction != getDisposition)
            return false;
        const auto comparison = static_cast<ConditionComparison>(condition.mComparison);
        return comparison == ConditionComparison::Greater || comparison == ConditionComparison::GreaterOrEqual;
    }

    ConditionListResult combineConditions(std::span<const Condition> conditions,
        const std::function<ConditionItemResult(const Condition&)>& evaluate,
        const std::function<bool(const Condition&)>& skip)
    {
        ConditionListResult result;
        bool sawDisposition = false;
        bool sawDefiniteFalse = false;

        std::size_t i = 0;
        while (i < conditions.size())
        {
            // One group: a run of items with the OR flag and the item that
            // ends it. A single item without the flag is a group of one.
            bool groupValue = false;
            bool groupDisposition = false;
            bool groupDefiniteFalse = false;
            std::size_t last = i;
            for (;; ++last)
            {
                const Condition& condition = conditions[last];
                if (!groupValue)
                {
                    ConditionItemResult item;
                    if (skip && skip(condition))
                        item.mValue = true;
                    else
                    {
                        item = evaluate(condition);
                        ++result.mEvaluated;
                    }
                    groupValue = item.mValue;
                    if (!item.mValue)
                    {
                        if (item.mDispositionFailure)
                            groupDisposition = true;
                        else
                            groupDefiniteFalse = true;
                    }
                }
                if (!condition.isOr() || last + 1 == conditions.size())
                    break;
            }
            i = last + 1;

            if (!groupValue)
            {
                result.mValue = false;
                if (groupDisposition && !groupDefiniteFalse)
                    sawDisposition = true;
                else
                    sawDefiniteFalse = true;
            }
            // A disposition failure keeps going: a later definite failure
            // overrides it, and only that is worth stopping for.
            if (!result.mValue && !sawDisposition)
                break;
            if (sawDefiniteFalse)
                break;
        }

        result.mDispositionFailure = !result.mValue && sawDisposition && !sawDefiniteFalse;
        return result;
    }
}
