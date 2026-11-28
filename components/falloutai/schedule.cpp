#include "schedule.hpp"

namespace FalloutAI
{
    // Behaviour reproduced from the reference project's PackageList::
    // FindCurrentPackage, IsHourInRange (packagelist.cpp) and TESPackage::
    // IsScheduledForDay (package.cpp); see the packages report for the
    // divergences.

    Schedule Schedule::fromRecord(
        std::uint8_t month, std::uint8_t dayOfWeek, std::uint8_t date, std::uint8_t hour, std::uint32_t duration)
    {
        Schedule schedule;
        schedule.mMonth = static_cast<std::int8_t>(month);
        schedule.mDayOfWeek = static_cast<std::int8_t>(dayOfWeek);
        schedule.mDate = date;
        schedule.mHour = static_cast<std::int8_t>(hour);
        schedule.mDuration = static_cast<std::int32_t>(duration);
        return schedule;
    }

    bool isHourInRange(int start, int duration, float hour)
    {
        const int current = static_cast<int>(hour);
        if (current == start)
            return true;
        const int end = start + duration;
        if (end > 23)
            return current > start || current < end - 24;
        return current > start && current < end;
    }

    bool isScheduledForDay(int scheduled, int dayOfWeek)
    {
        constexpr int sunday = 0;
        constexpr int saturday = 6;
        switch (scheduled)
        {
            case 7: // weekdays
                return dayOfWeek != sunday && dayOfWeek != saturday;
            case 8: // weekends
                return dayOfWeek == sunday || dayOfWeek == saturday;
            case 9:
                return dayOfWeek == 1 || dayOfWeek == 3 || dayOfWeek == 5;
            case 10:
                return dayOfWeek == 2 || dayOfWeek == 4;
            default:
                return scheduled >= 0 && scheduled <= 6 && scheduled == dayOfWeek;
        }
    }

    bool matchesSchedule(const Schedule& schedule, const Calendar& calendar)
    {
        // A span that runs past midnight started yesterday: the month, date
        // and day of week may name yesterday's.
        bool yesterdayMonth = false;
        bool yesterdayDate = false;
        bool yesterdayDay = false;
        if (schedule.mHour + schedule.mDuration > 24)
        {
            const int previousDay = (calendar.mDayOfWeek + 6) % 7;
            yesterdayDay = isScheduledForDay(schedule.mDayOfWeek, previousDay);
            const bool firstOfMonth = calendar.mDayOfMonth <= 1;
            const int previousDate = firstOfMonth ? calendar.mDaysInPreviousMonth : calendar.mDayOfMonth - 1;
            yesterdayDate = schedule.mDate == previousDate;
            const int previousMonth = firstOfMonth ? (calendar.mMonth + 11) % 12 : calendar.mMonth;
            yesterdayMonth = schedule.mMonth == previousMonth;
        }

        if (schedule.mMonth != -1 && schedule.mMonth != calendar.mMonth && !yesterdayMonth)
            return false;
        if (schedule.mDate != 0 && schedule.mDate != calendar.mDayOfMonth && !yesterdayDate)
            return false;
        if (schedule.mDayOfWeek != -1 && !isScheduledForDay(schedule.mDayOfWeek, calendar.mDayOfWeek) && !yesterdayDay)
            return false;
        if (schedule.mHour != -1 && !isHourInRange(schedule.mHour, schedule.mDuration, calendar.mHour))
            return false;
        return true;
    }
}
