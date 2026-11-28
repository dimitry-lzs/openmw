#include <components/falloutai/procedures.hpp>
#include <components/falloutai/schedule.hpp>
#include <components/falloutai/selection.hpp>

#include <gtest/gtest.h>

#include <vector>

namespace
{
    using namespace FalloutAI;

    Calendar at(float hour, int dayOfWeek = 1, int dayOfMonth = 10, int month = 7)
    {
        Calendar calendar;
        calendar.mHour = hour;
        calendar.mDayOfWeek = dayOfWeek;
        calendar.mDayOfMonth = dayOfMonth;
        calendar.mMonth = month;
        return calendar;
    }

    Schedule hours(int start, int duration)
    {
        Schedule schedule;
        schedule.mHour = start;
        schedule.mDuration = duration;
        return schedule;
    }

    TEST(FalloutAIScheduleTest, record_bytes_are_signed_as_the_game_reads_them)
    {
        const Schedule any = Schedule::fromRecord(0xff, 0xff, 0, 0xff, 0);
        EXPECT_EQ(any.mMonth, -1);
        EXPECT_EQ(any.mDayOfWeek, -1);
        EXPECT_EQ(any.mDate, 0);
        EXPECT_EQ(any.mHour, -1);
        const Schedule set = Schedule::fromRecord(3, 8, 17, 22, 10);
        EXPECT_EQ(set.mMonth, 3);
        EXPECT_EQ(set.mDayOfWeek, 8);
        EXPECT_EQ(set.mDate, 17);
        EXPECT_EQ(set.mHour, 22);
        EXPECT_EQ(set.mDuration, 10);
    }

    TEST(FalloutAIScheduleTest, hour_range_within_a_day)
    {
        EXPECT_TRUE(isHourInRange(8, 4, 8.f));
        EXPECT_TRUE(isHourInRange(8, 4, 8.99f));
        EXPECT_TRUE(isHourInRange(8, 4, 11.5f));
        EXPECT_FALSE(isHourInRange(8, 4, 12.f));
        EXPECT_FALSE(isHourInRange(8, 4, 7.99f));
    }

    TEST(FalloutAIScheduleTest, zero_duration_is_the_start_hour_only)
    {
        EXPECT_TRUE(isHourInRange(14, 0, 14.5f));
        EXPECT_FALSE(isHourInRange(14, 0, 15.f));
        EXPECT_FALSE(isHourInRange(14, 0, 13.f));
    }

    TEST(FalloutAIScheduleTest, hour_range_across_midnight)
    {
        // GSRingoSleepPackage22x8: 22:00 to 06:00.
        EXPECT_TRUE(isHourInRange(22, 8, 22.f));
        EXPECT_TRUE(isHourInRange(22, 8, 23.9f));
        EXPECT_TRUE(isHourInRange(22, 8, 0.f));
        EXPECT_TRUE(isHourInRange(22, 8, 5.9f));
        EXPECT_FALSE(isHourInRange(22, 8, 6.f));
        EXPECT_FALSE(isHourInRange(22, 8, 21.9f));
        // GSJoeCobbSleepPackage0x8 starts at midnight and does not wrap.
        EXPECT_TRUE(isHourInRange(0, 8, 7.5f));
        EXPECT_FALSE(isHourInRange(0, 8, 8.f));
    }

    TEST(FalloutAIScheduleTest, day_sets)
    {
        EXPECT_TRUE(isScheduledForDay(7, 1)); // weekdays
        EXPECT_TRUE(isScheduledForDay(7, 5));
        EXPECT_FALSE(isScheduledForDay(7, 0));
        EXPECT_FALSE(isScheduledForDay(7, 6));
        EXPECT_TRUE(isScheduledForDay(8, 0)); // weekends
        EXPECT_TRUE(isScheduledForDay(8, 6));
        EXPECT_FALSE(isScheduledForDay(8, 3));
        EXPECT_TRUE(isScheduledForDay(9, 3)); // Monday, Wednesday, Friday
        EXPECT_FALSE(isScheduledForDay(9, 2));
        EXPECT_TRUE(isScheduledForDay(10, 4)); // Tuesday, Thursday
        EXPECT_FALSE(isScheduledForDay(10, 5));
        EXPECT_TRUE(isScheduledForDay(3, 3));
        EXPECT_FALSE(isScheduledForDay(3, 4));
        EXPECT_FALSE(isScheduledForDay(11, 4));
    }

    TEST(FalloutAIScheduleTest, any_schedule_always_matches)
    {
        EXPECT_TRUE(matchesSchedule(Schedule{}, at(3.f)));
        EXPECT_TRUE(matchesSchedule(Schedule{}, at(23.5f, 6, 31, 11)));
    }

    TEST(FalloutAIScheduleTest, month_date_and_day_must_match)
    {
        Schedule schedule;
        schedule.mMonth = 7;
        EXPECT_TRUE(matchesSchedule(schedule, at(10.f, 1, 10, 7)));
        EXPECT_FALSE(matchesSchedule(schedule, at(10.f, 1, 10, 8)));
        schedule = Schedule{};
        schedule.mDate = 10;
        EXPECT_TRUE(matchesSchedule(schedule, at(10.f, 1, 10)));
        EXPECT_FALSE(matchesSchedule(schedule, at(10.f, 1, 11)));
        schedule = Schedule{};
        schedule.mDayOfWeek = 8;
        EXPECT_TRUE(matchesSchedule(schedule, at(10.f, 0)));
        EXPECT_FALSE(matchesSchedule(schedule, at(10.f, 2)));
    }

    TEST(FalloutAIScheduleTest, night_after_a_scheduled_day_belongs_to_it)
    {
        // Monday 22:00 for eight hours: Tuesday 03:00 is still Monday's night.
        Schedule schedule = hours(22, 8);
        schedule.mDayOfWeek = 1;
        EXPECT_TRUE(matchesSchedule(schedule, at(23.f, 1)));
        EXPECT_TRUE(matchesSchedule(schedule, at(3.f, 2)));
        EXPECT_FALSE(matchesSchedule(schedule, at(3.f, 4)));
        // As in the game, the day test does not look at the hour: Tuesday
        // 22:00 passes too (yesterday was Monday and 22:00 is in the span).
        EXPECT_TRUE(matchesSchedule(schedule, at(22.f, 2)));
    }

    TEST(FalloutAIScheduleTest, night_after_the_last_day_of_a_month)
    {
        Schedule schedule = hours(22, 8);
        schedule.mDate = 31;
        schedule.mMonth = 6;
        Calendar calendar = at(2.f, 3, 1, 7);
        calendar.mDaysInPreviousMonth = 31;
        EXPECT_TRUE(matchesSchedule(schedule, calendar));
        calendar.mDaysInPreviousMonth = 30;
        EXPECT_FALSE(matchesSchedule(schedule, calendar));
        // The night of 31 December runs into January.
        schedule.mMonth = 11;
        calendar = at(2.f, 3, 1, 0);
        calendar.mDaysInPreviousMonth = 31;
        EXPECT_TRUE(matchesSchedule(schedule, calendar));
    }

    TEST(FalloutAIScheduleTest, a_wrapping_schedule_does_not_reach_back_a_month_mid_month)
    {
        // The game takes "last month" on every day of the month; only the
        // first of a month has yesterday in the previous one.
        Schedule schedule = hours(22, 8);
        schedule.mMonth = 6;
        EXPECT_FALSE(matchesSchedule(schedule, at(2.f, 3, 15, 7)));
    }

    TEST(FalloutAISelectionTest, empty_list_selects_nothing)
    {
        const std::vector<Candidate> none;
        EXPECT_FALSE(selectPackage(none, at(10.f), [](std::size_t) { return true; }).has_value());
    }

    TEST(FalloutAISelectionTest, first_package_whose_schedule_and_conditions_hold)
    {
        std::vector<Candidate> list(3);
        list[0].mSchedule = hours(22, 10); // sleep
        list[1].mSchedule = hours(8, 12); // at the bar
        list[2].mSchedule = Schedule{}; // fallback
        auto all = [](std::size_t) { return true; };
        EXPECT_EQ(selectPackage(list, at(23.f), all), 0u);
        EXPECT_EQ(selectPackage(list, at(7.f), all), 0u);
        EXPECT_EQ(selectPackage(list, at(9.f), all), 1u);
        EXPECT_EQ(selectPackage(list, at(20.f), all), 2u);
    }

    TEST(FalloutAISelectionTest, failing_condition_passes_to_the_next_package)
    {
        std::vector<Candidate> list(3);
        std::vector<std::size_t> asked;
        auto onlyLast = [&](std::size_t i) {
            asked.push_back(i);
            return i == 2;
        };
        EXPECT_EQ(selectPackage(list, at(10.f), onlyLast), 2u);
        EXPECT_EQ(asked, (std::vector<std::size_t>{ 0, 1, 2 }));
    }

    TEST(FalloutAISelectionTest, conditions_are_not_asked_outside_the_schedule)
    {
        std::vector<Candidate> list(2);
        list[0].mSchedule = hours(8, 4);
        std::vector<std::size_t> asked;
        auto record = [&](std::size_t i) {
            asked.push_back(i);
            return true;
        };
        EXPECT_EQ(selectPackage(list, at(15.f), record), 1u);
        EXPECT_EQ(asked, (std::vector<std::size_t>{ 1 }));
    }

    TEST(FalloutAISelectionTest, nothing_applies)
    {
        std::vector<Candidate> list(2);
        list[0].mSchedule = hours(8, 4);
        list[1].mSchedule = hours(20, 2);
        EXPECT_FALSE(selectPackage(list, at(15.f), [](std::size_t) { return true; }).has_value());
        EXPECT_FALSE(selectPackage(list, at(9.f), [](std::size_t) { return false; }).has_value());
    }

    TEST(FalloutAISelectionTest, reached_must_reach_package_sits_out_the_day)
    {
        std::vector<Candidate> list(2);
        list[0].mMustReachLocation = true;
        list[0].mReachedToday = true;
        auto all = [](std::size_t) { return true; };
        EXPECT_EQ(selectPackage(list, at(10.f), all), 1u);
        list[0].mReachedToday = false;
        EXPECT_EQ(selectPackage(list, at(10.f), all), 0u);
        // Reached, but not a must-reach package: still eligible.
        list[0].mMustReachLocation = false;
        list[0].mReachedToday = true;
        EXPECT_EQ(selectPackage(list, at(10.f), all), 0u);
    }

    TEST(FalloutAIHoldTest, ordinary_package_may_always_change)
    {
        CurrentPackage current;
        current.mPackageType = 12;
        EXPECT_TRUE(checkCurrentPackage(current, 10.f).mMayChange);
    }

    TEST(FalloutAIHoldTest, must_complete_holds_until_its_procedure_is_done)
    {
        CurrentPackage current;
        current.mPackageType = 6;
        current.mMustComplete = true;
        EXPECT_FALSE(checkCurrentPackage(current, 10.f).mMayChange);
        current.mProcedureDone = true;
        const HoldResult done = checkCurrentPackage(current, 10.f);
        EXPECT_TRUE(done.mMayChange);
        EXPECT_FALSE(done.mReachedLocation);
        current.mMustReachLocation = true;
        EXPECT_TRUE(checkCurrentPackage(current, 10.f).mReachedLocation);
    }

    TEST(FalloutAIHoldTest, must_reach_location_holds_until_there)
    {
        CurrentPackage current;
        current.mPackageType = 6;
        current.mMustReachLocation = true;
        EXPECT_FALSE(checkCurrentPackage(current, 10.f).mMayChange);
        current.mAtLocation = true;
        const HoldResult there = checkCurrentPackage(current, 10.f);
        EXPECT_TRUE(there.mMayChange);
        EXPECT_TRUE(there.mReachedLocation);
        // In combat it does not hold.
        current.mAtLocation = false;
        current.mInCombat = true;
        EXPECT_TRUE(checkCurrentPackage(current, 10.f).mMayChange);
    }

    TEST(FalloutAIHoldTest, timed_must_complete_holds_for_its_hours)
    {
        CurrentPackage current;
        current.mPackageType = 12; // a sandbox never ends of itself
        current.mMustComplete = true;
        current.mSchedule = hours(8, 4);
        EXPECT_FALSE(checkCurrentPackage(current, 10.f).mMayChange);
        const HoldResult over = checkCurrentPackage(current, 12.f);
        EXPECT_TRUE(over.mMayChange);
        EXPECT_TRUE(over.mScheduleEnded);
        // A travel must have arrived before its time can be up.
        current.mPackageType = 6;
        EXPECT_FALSE(checkCurrentPackage(current, 12.f).mMayChange);
        current.mProcedureDone = true;
        EXPECT_TRUE(checkCurrentPackage(current, 12.f).mMayChange);
        EXPECT_FALSE(checkCurrentPackage(current, 12.f).mScheduleEnded);
    }

    TEST(FalloutAIHoldTest, timed_must_complete_across_midnight)
    {
        CurrentPackage current;
        current.mPackageType = 4; // sleep, 22:00 for eight hours
        current.mMustComplete = true;
        current.mSchedule = hours(22, 8);
        EXPECT_FALSE(checkCurrentPackage(current, 23.f).mMayChange);
        EXPECT_FALSE(checkCurrentPackage(current, 3.f).mMayChange);
        EXPECT_TRUE(checkCurrentPackage(current, 6.f).mMayChange);
        EXPECT_TRUE(checkCurrentPackage(current, 12.f).mMayChange);
    }

    TEST(FalloutAIHoldTest, timed_without_a_start_hour_counts_from_its_start)
    {
        CurrentPackage current;
        current.mPackageType = 5;
        current.mMustComplete = true;
        current.mSchedule.mDuration = 2;
        current.mStartHour = 13.5f;
        EXPECT_FALSE(checkCurrentPackage(current, 14.f).mMayChange);
        EXPECT_TRUE(checkCurrentPackage(current, 15.f).mMayChange);
    }

    TEST(FalloutAIProceduresTest, procedure_rows_from_the_game_table)
    {
        const std::span<const int> travel = getProcedureSteps(getProcedureType(6, false, false));
        EXPECT_EQ(std::vector<int>(travel.begin(), travel.end()), (std::vector<int>{ sStepTravel, sStepDone }));
        const std::span<const int> sandbox = getProcedureSteps(getProcedureType(12, false, false));
        EXPECT_EQ(std::vector<int>(sandbox.begin(), sandbox.end()),
            (std::vector<int>{ sStepTravel, sStepSandbox, sStepDone }));
        const std::span<const int> sleep = getProcedureSteps(getProcedureType(4, false, false));
        EXPECT_EQ(std::vector<int>(sleep.begin(), sleep.end()),
            (std::vector<int>{ sStepTravel, sStepSleep, sStepWander, sStepDone }));
        EXPECT_EQ(getProcedureType(1, false, false), -1);
        EXPECT_EQ(getProcedureType(1, true, false), 45);
        EXPECT_TRUE(getProcedureSteps(-1).empty());
        EXPECT_TRUE(getProcedureSteps(49).empty());
    }

    TEST(FalloutAIProceduresTest, script_values)
    {
        EXPECT_EQ(getCurrentAIPackageValue(6), 14); // Travel
        EXPECT_EQ(getCurrentAIPackageValue(12), 36); // Sandbox
        EXPECT_EQ(getCurrentAIPackageValue(3), 3); // Eat
        EXPECT_EQ(getCurrentAIPackageValue(99), -1);
        EXPECT_EQ(getCurrentAIProcedureValue(sStepTravel), 0);
        EXPECT_EQ(getCurrentAIProcedureValue(sStepDone), 17);
        EXPECT_EQ(getCurrentAIProcedureValue(sStepSandbox), 45);
        EXPECT_EQ(getCurrentAIProcedureValue(30), 30);
        EXPECT_EQ(getCurrentAIProcedureValue(26), -1);
        EXPECT_EQ(getPackageTypeName(12), "Sandbox");
        EXPECT_EQ(getPackageTypeName(17), "Unknown");
    }
}
