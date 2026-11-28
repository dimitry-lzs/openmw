#ifndef OPENMW_COMPONENTS_FALLOUTAI_SCHEDULE_H
#define OPENMW_COMPONENTS_FALLOUTAI_SCHEDULE_H

#include <cstdint>

namespace FalloutAI
{
    /// The game's clock as package schedules read it.
    struct Calendar
    {
        /// 0 (January) to 11, the GameMonth global.
        int mMonth = 7;
        /// 1-based, the GameDay global.
        int mDayOfMonth = 1;
        /// 0 (Sunday) to 6: the days passed modulo 7.
        int mDayOfWeek = 0;
        /// 0 to 24, the GameHour global.
        float mHour = 12.f;
        /// The length of the month before this one, for "yesterday" on the
        /// first of a month.
        int mDaysInPreviousMonth = 31;
    };

    /// A package's PSDT, with the game's reading of each byte: month, day of
    /// week and hour are signed (-1 any); a date of 0 is any; the duration is
    /// in whole hours.
    struct Schedule
    {
        int mMonth = -1;
        /// 0..6 a day (0 Sunday), 7 weekdays, 8 weekends, 9 Monday/Wednesday/
        /// Friday, 10 Tuesday/Thursday, -1 any.
        int mDayOfWeek = -1;
        int mDate = 0;
        int mHour = -1;
        int mDuration = 0;

        static Schedule fromRecord(
            std::uint8_t month, std::uint8_t dayOfWeek, std::uint8_t date, std::uint8_t hour, std::uint32_t duration);
    };

    /// Is \a hour (the game hour, truncated) inside a schedule that starts at
    /// \a start and lasts \a duration hours? The start hour itself always
    /// is, even for a zero duration; a span past 23 wraps into the next day.
    bool isHourInRange(int start, int duration, float hour);

    /// Does the schedule's day-of-week byte (\a scheduled) include
    /// \a dayOfWeek?
    bool isScheduledForDay(int scheduled, int dayOfWeek);

    /// Does \a schedule apply at \a calendar? A schedule whose hours run past
    /// midnight also matches on the day after the one its month, date and day
    /// of week name, so the night's second half belongs to it.
    bool matchesSchedule(const Schedule& schedule, const Calendar& calendar);
}

#endif
