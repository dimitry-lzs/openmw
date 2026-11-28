#ifndef OPENMW_COMPONENTS_FALLOUTAI_SELECTION_H
#define OPENMW_COMPONENTS_FALLOUTAI_SELECTION_H

#include <cstddef>
#include <functional>
#include <optional>
#include <span>

#include "schedule.hpp"

namespace FalloutAI
{
    /// What selection needs to know of one package in an actor's list.
    struct Candidate
    {
        Schedule mSchedule;
        /// The package's "must reach location" flag.
        bool mMustReachLocation = false;
        /// The actor reached this package's location today: a must-reach
        /// package then stays out of the running until the day changes.
        bool mReachedToday = false;
    };

    /// The package an actor runs now: the first in list order whose schedule
    /// applies at \a calendar and whose conditions hold (\a conditionsHold,
    /// asked only of packages whose schedule applies, in list order, and not
    /// past the first that holds). nullopt when none does: the caller keeps
    /// the package it has.
    std::optional<std::size_t> selectPackage(std::span<const Candidate> packages, const Calendar& calendar,
        const std::function<bool(std::size_t)>& conditionsHold);

    /// The package an actor runs, for the rules deciding whether a periodic
    /// evaluation may replace it.
    struct CurrentPackage
    {
        Schedule mSchedule;
        int mPackageType = -1;
        bool mMustComplete = false;
        bool mMustReachLocation = false;
        /// The game hour the package began, for a schedule with no start hour.
        float mStartHour = 0.f;
        /// Its procedure has run to the end (a Travel arrived, say).
        bool mProcedureDone = false;
        /// The actor is within the package's location radius.
        bool mAtLocation = false;
        bool mInCombat = false;
    };

    struct HoldResult
    {
        /// May the evaluation pick another package?
        bool mMayChange = false;
        /// A must-reach package got there: it is done for today.
        bool mReachedLocation = false;
        /// A scheduled package that has no end of its own (Wander, Sleep,
        /// Eat, Sandbox) ran out of time: its OnPackageDone blocks run.
        bool mScheduleEnded = false;
    };

    /// Whether the package an actor runs holds it at game hour \a hour: one
    /// that must complete holds until its procedure is done (or, with a
    /// duration, until its hours are up); one that must reach its location
    /// holds until the actor is there. Anything else may be replaced at every
    /// evaluation.
    HoldResult checkCurrentPackage(const CurrentPackage& current, float hour);

    /// Wander, Sleep, Eat and Sandbox: packages whose procedure never ends of
    /// its own accord.
    bool isOpenEnded(int packageType);
}

#endif
