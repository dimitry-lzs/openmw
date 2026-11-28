#include "selection.hpp"

namespace FalloutAI
{
    // Behaviour reproduced from the reference project's PackageList::
    // FindCurrentPackage (packagelist.cpp) and LowProcess::CheckForNewPackage
    // (lowprocess.cpp); see the packages report.

    namespace
    {
        constexpr int sTypeEat = 3;
        constexpr int sTypeSleep = 4;
        constexpr int sTypeWander = 5;
        constexpr int sTypeSandbox = 12;
    }

    bool isOpenEnded(int packageType)
    {
        return packageType == sTypeWander || packageType == sTypeSleep || packageType == sTypeEat
            || packageType == sTypeSandbox;
    }

    std::optional<std::size_t> selectPackage(std::span<const Candidate> packages, const Calendar& calendar,
        const std::function<bool(std::size_t)>& conditionsHold)
    {
        for (std::size_t i = 0; i < packages.size(); ++i)
        {
            const Candidate& candidate = packages[i];
            if (candidate.mMustReachLocation && candidate.mReachedToday)
                continue;
            if (!matchesSchedule(candidate.mSchedule, calendar))
                continue;
            if (conditionsHold(i))
                return i;
        }
        return std::nullopt;
    }

    HoldResult checkCurrentPackage(const CurrentPackage& current, float hour)
    {
        HoldResult result;
        const int now = static_cast<int>(hour);
        if (current.mMustComplete && current.mSchedule.mDuration != 0)
        {
            // Timed: once its procedure is through (or straight away for a
            // package that never ends of itself), it holds until its hours
            // are up.
            if (!current.mProcedureDone && !isOpenEnded(current.mPackageType))
                return result;
            const int start
                = current.mSchedule.mHour == -1 ? static_cast<int>(current.mStartHour) : current.mSchedule.mHour;
            const int end = start + current.mSchedule.mDuration;
            bool over = false;
            if (end > 23)
                over = now >= end - 24 && now < start;
            else
                over = now >= end || now < start;
            result.mMayChange = over;
            result.mScheduleEnded = over && isOpenEnded(current.mPackageType);
            result.mReachedLocation = over && current.mMustReachLocation;
            return result;
        }
        if (current.mMustComplete)
        {
            result.mMayChange = current.mProcedureDone;
            result.mReachedLocation = current.mProcedureDone && current.mMustReachLocation;
            return result;
        }
        if (current.mMustReachLocation && !current.mInCombat)
        {
            result.mMayChange = current.mAtLocation || current.mProcedureDone;
            result.mReachedLocation = result.mMayChange;
            return result;
        }
        result.mMayChange = true;
        return result;
    }
}
