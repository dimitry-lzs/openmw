#include "reputation.hpp"

#include <algorithm>

namespace FalloutFaction
{
    Side toSide(int value)
    {
        return value == 1 ? Side::Fame : Side::Infamy;
    }

    float Reputation::getFraction(Side side) const
    {
        if (mMaximum == 0.f)
            return 0.f;
        return getValue(side) / mMaximum;
    }

    int Reputation::getLevel(Side side, const ReputationSettings& settings) const
    {
        const float fraction = getFraction(side);
        if (fraction >= settings.mThresholds[2])
            return 3;
        if (fraction >= settings.mThresholds[1])
            return 2;
        if (fraction >= settings.mThresholds[0])
            return 1;
        return 0;
    }

    int thresholdCode(int mode, int fame, int infamy)
    {
        if (fame == 0 && infamy == 0)
            return 1;
        // The codes, as the game hands them to dialogue conditions. Mode 0
        // only answers when both sides are known; modes 1 and 2 read the leading
        // side's level against at most one level of the other.
        switch (mode)
        {
            case 0:
                if (fame == 1 && infamy == 1)
                    return 3;
                if ((fame == 3 && infamy == 2) || (fame == 2 && infamy == 3))
                    return 2;
                if (fame == 3 && infamy == 3)
                    return 5;
                if (fame == 2 && infamy == 2)
                    return 4;
                return 0;
            case 1:
            case 2:
            {
                const int lead = mode == 1 ? fame : infamy;
                const int other = mode == 1 ? infamy : fame;
                if (other == 0)
                {
                    if (lead == 1)
                        return 4;
                    if (lead == 2)
                        return 5;
                    if (lead == 3)
                        return 6;
                }
                else if (other == 1)
                {
                    if (lead == 2)
                        return 2;
                    if (lead == 3)
                        return 3;
                }
                return 0;
            }
            default:
                return 0;
        }
    }

    int Reputation::getThreshold(int mode, const ReputationSettings& settings) const
    {
        return thresholdCode(mode, getLevel(Side::Fame, settings), getLevel(Side::Infamy, settings));
    }

    template <class Apply>
    ReputationChange Reputation::change(Side side, const ReputationSettings& settings, Apply apply)
    {
        ReputationChange result;
        result.mApplied = true;
        result.mBefore = getValue(side);
        result.mLevelBefore = getLevel(side, settings);
        float& stored = value(side);
        stored = apply(stored);
        result.mAfter = stored;
        result.mLevelAfter = getLevel(side, settings);
        return result;
    }

    ReputationChange Reputation::addBump(Side side, int size, const ReputationSettings& settings)
    {
        if (size < 1 || size > 5)
            return {};
        const float bump = settings.mBumps[static_cast<std::size_t>(size - 1)];
        return change(side, settings, [&](float current) { return std::min(current + bump, mMaximum); });
    }

    ReputationChange Reputation::removeBump(Side side, int size, const ReputationSettings& settings)
    {
        if (size < 1 || size > 5)
            return {};
        const float bump = settings.mBumps[static_cast<std::size_t>(size - 1)];
        return change(side, settings, [&](float current) { return std::max(current - bump, 0.f); });
    }

    ReputationChange Reputation::addExact(Side side, float amount, const ReputationSettings& settings)
    {
        return change(side, settings, [&](float current) { return std::min(current + amount, mMaximum); });
    }

    ReputationChange Reputation::removeExact(Side side, float amount, const ReputationSettings& settings)
    {
        return change(side, settings, [&](float current) { return std::max(current - amount, 0.f); });
    }

    ReputationChange Reputation::set(Side side, float newValue, const ReputationSettings& settings)
    {
        return change(side, settings, [&](float) { return newValue; });
    }
}
