#include "falloutpackages.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <sstream>

#include <components/compiler/falloutfileparser.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadpack.hpp>
#include <components/falloutai/procedures.hpp>
#include <components/falloutai/selection.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/aiusefurniture.hpp"
#include "../mwmechanics/creaturestats.hpp"
#include "../mwmechanics/falloutaiprocedure.hpp"

#include "../mwworld/cell.hpp"
#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/worldmodel.hpp"

#include "falloutconditions.hpp"
#include "falloutqueries.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace
    {
        // HighProcess::EvaluatePackage in the reference project: the choice
        // is made again when this many seconds have passed, or the game hour
        // has changed, whichever comes first.
        constexpr float sEvaluationInterval = 20.f;
        constexpr std::uint32_t sPlayerRef = 0x14;

        enum Action
        {
            Begin = 0,
            End = 1,
            Change = 2,
        };

        bool isFalloutActor(const MWWorld::Ptr& ptr)
        {
            return !ptr.isEmpty()
                && (ptr.getType() == ESM4::Npc::sRecordId || ptr.getType() == ESM4::Creature::sRecordId);
        }

        bool isPlayer(const MWWorld::Ptr& ptr)
        {
            return !ptr.isEmpty() && ptr == MWBase::Environment::get().getWorld()->getPlayerPtr();
        }

        std::string nameOf(const MWWorld::Ptr& ptr)
        {
            if (ptr.isEmpty())
                return "nobody";
            if (isPlayer(ptr))
                return "player";
            return ptr.getCellRef().getRefId().toDebugString();
        }

        std::string nameOf(const ESM4::AIPackage* package)
        {
            if (package == nullptr)
                return "none";
            return package->mEditorId + " (" + std::string(FalloutAI::getPackageTypeName(package->mData.type)) + ")";
        }

        std::string describeSchedule(const FalloutAI::Schedule& schedule)
        {
            std::ostringstream text;
            static constexpr std::array<const char*, 11> days
                = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "weekdays", "weekends", "MWF", "TT" };
            if (schedule.mMonth != -1)
                text << "month " << schedule.mMonth << ' ';
            if (schedule.mDayOfWeek >= 0 && schedule.mDayOfWeek < static_cast<int>(days.size()))
                text << days[schedule.mDayOfWeek] << ' ';
            if (schedule.mDate != 0)
                text << "date " << schedule.mDate << ' ';
            if (schedule.mHour == -1)
                text << "any hour";
            else
                text << "from " << schedule.mHour << ":00";
            if (schedule.mDuration != 0)
                text << " for " << schedule.mDuration << "h";
            return text.str();
        }

        FalloutAI::Schedule scheduleOf(const ESM4::AIPackage& package)
        {
            if (!package.mHasSchedule)
                return {};
            const ESM4::AIPackage::PSDT& s = package.mSchedule;
            return FalloutAI::Schedule::fromRecord(s.month, s.dayOfWeek, s.date, s.time, s.duration);
        }

        /// The game hour as a whole number of hours since the start, for "the
        /// hour has changed" and "the day has changed".
        int gameDay()
        {
            return static_cast<int>(std::floor(FalloutQueries::readCalendarGlobal("GameDaysPassed").value_or(0.f)));
        }

        float gameHour()
        {
            return FalloutQueries::getCurrentTime();
        }

        bool inScene(const MWWorld::Ptr& ptr)
        {
            return !ptr.isEmpty() && ptr.isInCell() && ptr.getRefData().isEnabled()
                && ptr.getRefData().getBaseNode() != nullptr;
        }
    }

    struct FalloutPackageRuntime::ActorState
    {
        std::vector<const ESM4::AIPackage*> mPackages;
        const ESM4::AIPackage* mCurrent = nullptr;
        /// The package came from AddScriptPackage, not the list.
        bool mFromScript = false;
        std::unique_ptr<MWMechanics::FalloutAiProcedure> mProcedure;
        bool mProcedureStarted = false;
        /// The previous package's procedure, still letting go of the actor
        /// (standing it up off a seat).
        std::unique_ptr<MWMechanics::FalloutAiProcedure> mReleasing;
        bool mDoneHandled = false;
        float mStartHour = 0.f;
        float mEvaluationTimer = sEvaluationInterval;
        int mHourEvaluated = -1;
        /// Must-reach packages that got there, and the day they did.
        std::set<ESM::FormId> mReached;
        int mReachedDay = -1;
        bool mEvaluatePending = false;
        bool mResetPending = false;
        bool mRestrained = false;
        MWWorld::Ptr mLookTarget;
        bool mLookFace = false;
        bool mIsPlayer = false;
        bool mUsesFurniture = true;
    };

    FalloutPackageRuntime::FalloutPackageRuntime(FalloutScripts& scripts)
        : mScripts(scripts)
    {
    }

    FalloutPackageRuntime::~FalloutPackageRuntime() = default;

    void FalloutPackageRuntime::clear()
    {
        mActors.clear();
        mStats = {};
    }

    FalloutAI::Calendar FalloutPackageRuntime::readCalendar()
    {
        FalloutAI::Calendar calendar;
        calendar.mHour = gameHour();
        calendar.mMonth = static_cast<int>(FalloutQueries::readCalendarGlobal("GameMonth").value_or(7.f));
        calendar.mDayOfMonth = static_cast<int>(FalloutQueries::readCalendarGlobal("GameDay").value_or(1.f));
        calendar.mDayOfWeek = FalloutQueries::getDayOfWeek();
        // Not traced: the game's own month lengths are a table the
        // decompilation reads by address (GetShortFromTable); these are the
        // calendar's. Only the night after the last day of a month uses them.
        static constexpr std::array<int, 12> lengths = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        calendar.mDaysInPreviousMonth = lengths[(std::clamp(calendar.mMonth, 0, 11) + 11) % 12];
        return calendar;
    }

    ESM::FormId FalloutPackageRuntime::keyOf(const MWWorld::Ptr& actor)
    {
        if (isPlayer(actor))
            return ESM::FormId::fromUint32(sPlayerRef);
        return actor.getCellRef().getRefNum();
    }

    FalloutPackageRuntime::ActorState* FalloutPackageRuntime::find(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty())
            return nullptr;
        const auto found = mActors.find(keyOf(actor));
        return found == mActors.end() ? nullptr : found->second.get();
    }

    const FalloutPackageRuntime::ActorState* FalloutPackageRuntime::find(const MWWorld::Ptr& actor) const
    {
        if (actor.isEmpty())
            return nullptr;
        const auto found = mActors.find(keyOf(actor));
        return found == mActors.end() ? nullptr : found->second.get();
    }

    bool startFalloutActorPackages(
        const MWWorld::Ptr& actor, const std::vector<const ESM4::AIPackage*>& packages, bool usesFurniture)
    {
        MWBase::ScriptManager* scripts = MWBase::Environment::get().getScriptManager();
        if (scripts == nullptr)
            return false;
        scripts->getFalloutScripts().getPackages().startActor(actor, packages, usesFurniture);
        return true;
    }

    void FalloutPackageRuntime::startActor(
        const MWWorld::Ptr& actor, const std::vector<const ESM4::AIPackage*>& packages, bool usesFurniture)
    {
        auto& slot = mActors[keyOf(actor)];
        if (slot == nullptr)
        {
            slot = std::make_unique<ActorState>();
            ++mStats.mActors;
        }
        ActorState& state = *slot;
        state.mUsesFurniture = usesFurniture;
        state.mPackages.clear();
        for (const ESM4::AIPackage* package : packages)
            if (package != nullptr)
                state.mPackages.push_back(package);
        // A fresh start of the actor's AI (its custom data was rebuilt).
        state.mCurrent = nullptr;
        state.mFromScript = false;
        state.mProcedure.reset();
        state.mReleasing.reset();
        // Scripts and the other runtimes build actors' stats in cells nobody
        // is in (a quest script asking GetDead of a reference across the
        // map). Such an actor chooses when it comes into the scene, on its
        // first update: choosing now would run its packages' begin scripts
        // far from the player.
        if (!inScene(actor))
            return;
        evaluate(actor, state, true, false);
        if (state.mCurrent == nullptr)
            Log(Debug::Verbose) << "ESM4 AI: " << nameOf(actor) << " has no package that applies (of "
                                << state.mPackages.size() << ")";
    }

    void FalloutPackageRuntime::logStats() const
    {
        Log(Debug::Info) << "Fallout packages: " << mStats.mActors << " actors, " << mStats.mEvaluations
                         << " evaluations, " << mStats.mChanges << " package changes, " << mStats.mResultScripts
                         << " result scripts; " << (mStats.mFrames == 0 ? 0 : mStats.mMicroseconds / mStats.mFrames)
                         << " us/frame (worst " << mStats.mWorstMicroseconds << " us) over " << mStats.mFrames
                         << " frames";
    }

    void FalloutPackageRuntime::update(float duration)
    {
        const auto start = std::chrono::steady_clock::now();
        struct Measure
        {
            Stats& mStats;
            std::chrono::steady_clock::time_point mStart;
            ~Measure()
            {
                const std::size_t spent = static_cast<std::size_t>(
                    std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - mStart)
                        .count());
                ++mStats.mFrames;
                mStats.mMicroseconds += spent;
                mStats.mWorstMicroseconds = std::max(mStats.mWorstMicroseconds, spent);
            }
        } measure{ mStats, start };
        MWWorld::WorldModel& worldModel = *MWBase::Environment::get().getWorldModel();
        for (auto& [key, state] : mActors)
        {
            if (state->mIsPlayer)
                continue;
            const MWWorld::Ptr actor = worldModel.getPtr(key);
            if (!inScene(actor) || !isFalloutActor(actor))
                continue;
            if (actor.getClass().getCreatureStats(actor).isDead())
                continue;
            updateActor(actor, *state, duration);
        }
    }

    void FalloutPackageRuntime::updateActor(const MWWorld::Ptr& actor, ActorState& state, float duration)
    {
        // A new day: must-reach packages may run again.
        const int today = gameDay();
        if (state.mReachedDay != today)
        {
            state.mReached.clear();
            state.mReachedDay = today;
        }

        if (state.mReleasing != nullptr)
        {
            if (!state.mReleasing->release(actor, duration))
                return;
            state.mReleasing.reset();
        }

        if (state.mEvaluatePending)
        {
            const bool reset = state.mResetPending;
            state.mEvaluatePending = false;
            state.mResetPending = false;
            evaluate(actor, state, true, reset);
            if (state.mReleasing != nullptr)
                return;
        }

        if (state.mRestrained)
            return;

        if (state.mProcedure != nullptr)
        {
            if (!state.mProcedureStarted)
            {
                state.mProcedureStarted = true;
                state.mProcedure->start(actor);
            }
            if (state.mProcedure->update(actor, duration) && !state.mDoneHandled)
            {
                state.mDoneHandled = true;
                onProcedureDone(actor, state);
            }
        }

        state.mEvaluationTimer -= duration;
        const int hour = static_cast<int>(gameHour());
        if (state.mCurrent == nullptr || state.mEvaluationTimer <= 0.f || hour != state.mHourEvaluated)
            evaluate(actor, state, false, false);
    }

    bool FalloutPackageRuntime::conditionsHold(const MWWorld::Ptr& actor, const ESM4::AIPackage& package)
    {
        if (package.mConditions.empty())
            return true;
        return mScripts.getConditions().evaluate(package.mConditions, actor, findTarget(package)).mValue;
    }

    MWWorld::Ptr FalloutPackageRuntime::findTarget(const ESM4::AIPackage& package)
    {
        if (package.mTarget.type != ESM4::AIPackage::Target_Reference || package.mTarget.target == 0)
            return {};
        // PlayerRef is defined by the executable, not a file: whatever
        // content index the loader gave it, its own index is 0x14.
        const ESM::FormId target = ESM::FormId::fromUint32(package.mTarget.target);
        if (target.mIndex == sPlayerRef)
            return MWBase::Environment::get().getWorld()->getPlayerPtr();
        return mScripts.findReference(ESM::RefId::formIdRefId(target));
    }

    const ESM4::AIPackage* FalloutPackageRuntime::select(
        const MWWorld::Ptr& actor, ActorState& state, std::size_t* index)
    {
        std::vector<FalloutAI::Candidate> candidates;
        candidates.reserve(state.mPackages.size());
        for (const ESM4::AIPackage* package : state.mPackages)
        {
            FalloutAI::Candidate& candidate = candidates.emplace_back();
            candidate.mSchedule = scheduleOf(*package);
            candidate.mMustReachLocation = package->hasFlag(ESM4::AIPackage::Flag_MustReachLocation);
            candidate.mReachedToday = state.mReached.count(package->mId) != 0;
        }
        ++mStats.mEvaluations;
        const std::optional<std::size_t> chosen = FalloutAI::selectPackage(
            candidates, readCalendar(), [&](std::size_t i) { return conditionsHold(actor, *state.mPackages[i]); });
        if (!chosen.has_value())
            return nullptr;
        if (index != nullptr)
            *index = *chosen;
        return state.mPackages[*chosen];
    }

    void FalloutPackageRuntime::evaluate(const MWWorld::Ptr& actor, ActorState& state, bool force, bool reset)
    {
        state.mEvaluationTimer = sEvaluationInterval;
        state.mHourEvaluated = static_cast<int>(gameHour());

        // The game does not choose again while an actor is sitting down or
        // getting up (HighProcess::CanProcessActor: only the "normal" and
        // "sitting" states pass).
        if (!force && !reset)
            if (const MWMechanics::AiUseFurniture* furniture = MWMechanics::getFalloutFurniturePackage(actor))
                if (furniture->getSitState() == 2 || furniture->getSitState() == 5)
                    return;

        if (reset)
        {
            // ResetAI: the script package goes, and the actor is out of its
            // furniture at once (Actor::EvaluatePackage with abResetAI).
            if (state.mFromScript)
                Log(Debug::Info) << "Fallout packages: " << nameOf(actor) << " ResetAI drops script package "
                                 << nameOf(state.mCurrent);
            state.mFromScript = false;
            state.mReleasing.reset();
            if (state.mProcedure != nullptr && isFalloutActor(actor))
                MWMechanics::clearFalloutActorAi(actor);
            state.mProcedure.reset();
        }

        if (state.mFromScript)
        {
            // A script package stays until it is done, removed, or the AI is
            // reset (not traced: documented behaviour of AddScriptPackage).
            if (state.mProcedure == nullptr || !state.mProcedure->isDone()
                || FalloutAI::isOpenEnded(state.mCurrent->mData.type))
                return;
            Log(Debug::Info) << "Fallout packages: " << nameOf(actor) << " script package " << nameOf(state.mCurrent)
                             << " is done; back to its list";
            state.mFromScript = false;
            force = true;
        }

        const ESM4::AIPackage* current = reset ? nullptr : state.mCurrent;
        if (current != nullptr && !force)
        {
            FalloutAI::CurrentPackage held;
            held.mSchedule = scheduleOf(*current);
            held.mPackageType = current->mData.type;
            held.mMustComplete = current->hasFlag(ESM4::AIPackage::Flag_MustComplete);
            held.mMustReachLocation = current->hasFlag(ESM4::AIPackage::Flag_MustReachLocation);
            held.mStartHour = state.mStartHour;
            held.mProcedureDone = state.mProcedure != nullptr && state.mProcedure->isDone();
            held.mAtLocation = state.mProcedure != nullptr && state.mProcedure->isAtLocation(actor);
            const FalloutAI::HoldResult hold = FalloutAI::checkCurrentPackage(held, gameHour());
            if (hold.mReachedLocation)
                state.mReached.insert(current->mId);
            if (hold.mScheduleEnded)
                runBlocks(actor, *current, End);
            if (!hold.mMayChange)
                return;
        }

        std::size_t index = 0;
        const ESM4::AIPackage* chosen = select(actor, state, &index);
        if (chosen == nullptr)
        {
            if (reset && state.mCurrent != nullptr)
                switchTo(actor, state, state.mCurrent, false, true, "ResetAI, nothing else applies");
            return;
        }
        if (chosen == state.mCurrent && !reset)
            return;

        // "Continue if PC near": a package with the flag carries on while the
        // player is in the actor's cell (LowProcess::CheckForNewPackage).
        if (!force && state.mCurrent != nullptr && state.mCurrent->hasFlag(ESM4::AIPackage::Flag_ContinueIfPcNear))
        {
            const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
            if (!player.isEmpty() && player.getCell() == actor.getCell())
                return;
        }

        switchTo(actor, state, chosen, false, reset,
            (reset ? "ResetAI, list #" : (force ? "evaluation, list #" : "schedule, list #")) + std::to_string(index));
    }

    void FalloutPackageRuntime::switchTo(const MWWorld::Ptr& actor, ActorState& state, const ESM4::AIPackage* package,
        bool fromScript, bool restart, const std::string& why)
    {
        const ESM4::AIPackage* previous = state.mCurrent;
        if (previous == package && !restart && fromScript == state.mFromScript)
            return;
        ++mStats.mChanges;
        Log(Debug::Info) << "Fallout packages: " << nameOf(actor) << " picked " << nameOf(package) << " (" << why << ")"
                         << (previous != nullptr ? ", was " + nameOf(previous) : std::string());

        // The package left behind: its OnChange result script and the
        // actor's OnPackageChange blocks (PackageList::FindCurrentPackage,
        // LowProcess::ChangePackage).
        if (previous != nullptr && previous != package)
        {
            runBlocks(actor, *previous, Change);
            runAction(actor, *previous, Change);
        }

        state.mCurrent = package;
        state.mFromScript = fromScript;
        state.mStartHour = gameHour();
        state.mDoneHandled = false;
        state.mEvaluationTimer = sEvaluationInterval;
        state.mHourEvaluated = static_cast<int>(gameHour());

        if (state.mIsPlayer)
            return;

        // The old procedure lets go first: a seated actor stands up.
        if (state.mProcedure != nullptr)
        {
            if (state.mReleasing == nullptr)
                state.mReleasing = std::move(state.mProcedure);
            state.mProcedure.reset();
        }
        if (package != nullptr)
        {
            // The new one: the actor's OnPackageStart blocks and its OnBegin
            // result script (LowProcess::StartNewPackage).
            runBlocks(actor, *package, Begin);
            runAction(actor, *package, Begin);
            startProcedure(actor, state);
        }
    }

    void FalloutPackageRuntime::startProcedure(const MWWorld::Ptr& actor, ActorState& state)
    {
        MWMechanics::FalloutPackagePlan plan = makePlan(actor, *state.mCurrent);
        plan.mUsesFurniture = state.mUsesFurniture;
        state.mProcedure = MWMechanics::makeFalloutAiProcedure(plan);
        state.mProcedureStarted = false;
        // Wander and Sandbox start on the frame they were chosen, as the
        // engine's wander always did; the rest on the next update, once the
        // previous package has let go.
        if (state.mReleasing == nullptr && FalloutAI::isOpenEnded(state.mCurrent->mData.type)
            && state.mCurrent->mData.type != ESM4::AIPackage::Type_Eat
            && state.mCurrent->mData.type != ESM4::AIPackage::Type_Sleep && !state.mRestrained)
        {
            state.mProcedureStarted = true;
            state.mProcedure->start(actor);
        }
    }

    void FalloutPackageRuntime::onProcedureDone(const MWWorld::Ptr& actor, ActorState& state)
    {
        // The procedure's last step: the actor's OnPackageDone blocks and the
        // package's OnEnd result script (LowProcess::SetProcessTarget at the
        // "done" step, LowProcess::PackageDone).
        Log(Debug::Info) << "Fallout packages: " << nameOf(actor) << " is done with " << nameOf(state.mCurrent);
        if (state.mCurrent->hasFlag(ESM4::AIPackage::Flag_MustReachLocation))
            state.mReached.insert(state.mCurrent->mId);
        const ESM4::AIPackage& package = *state.mCurrent;
        runBlocks(actor, package, End);
        runAction(actor, package, End);
        // Done packages that hold nothing are free to change at once.
        state.mEvaluationTimer = 0.f;
    }

    MWMechanics::FalloutPackagePlan FalloutPackageRuntime::makePlan(
        const MWWorld::Ptr& actor, const ESM4::AIPackage& package)
    {
        using Plan = MWMechanics::FalloutPackagePlan;
        using P = ESM4::AIPackage;
        Plan plan;
        plan.mPackage = &package;
        plan.mProcedureType = FalloutAI::getProcedureType(
            package.mData.type, package.mTarget.type != P::Target_None, package.mLocation2.type != P::Location_None);
        plan.mRadius = static_cast<float>(std::max(0, package.mLocation.radius));
        plan.mTarget = findTarget(package);
        const ESM::FormId location = ESM::FormId::fromUint32(package.mLocation.location);
        switch (package.mLocation.type)
        {
            case P::Location_NearReference:
            {
                const MWWorld::Ptr ref = location.mIndex == sPlayerRef
                    ? MWBase::Environment::get().getWorld()->getPlayerPtr()
                    : mScripts.findReference(ESM::RefId::formIdRefId(location));
                if (ref.isEmpty() || !ref.isInCell())
                {
                    plan.mWhere = Plan::Where::Unresolved;
                    plan.mNote = "location " + ESM::RefId::formIdRefId(location).toDebugString() + " not found";
                    break;
                }
                plan.mLocationRef = ref;
                plan.mLocation = ref.getRefData().getPosition().asVec3();
                const bool sameCell = ref.getCell() == actor.getCell()
                    || (ref.getCell()->getCell()->isExterior() && actor.getCell()->getCell()->isExterior());
                plan.mWhere = sameCell ? Plan::Where::Point : Plan::Where::OtherCell;
                if (!sameCell)
                    plan.mNote = "location " + nameOf(ref) + " is in another cell";
                break;
            }
            case P::Location_InCell:
            {
                const bool here = actor.getCell()->getCell()->getId() == ESM::RefId::formIdRefId(location);
                plan.mWhere = here ? Plan::Where::Here : Plan::Where::OtherCell;
                if (!here)
                    plan.mNote = "location is cell " + ESM::RefId::formIdRefId(location).toDebugString();
                break;
            }
            case P::Location_NearEditorLocation:
                plan.mWhere = Plan::Where::Point;
                plan.mLocation = actor.getCellRef().getPosition().asVec3();
                break;
            case P::Location_ObjectId:
            case P::Location_ObjectType:
                plan.mWhere = Plan::Where::Unresolved;
                plan.mNote = "a location by object id or type is not supported yet";
                break;
            case P::Location_NearLinkedReference:
                plan.mWhere = Plan::Where::Unresolved;
                plan.mNote = "linked references (XLKR) are not loaded";
                break;
            default: // near the current location, or none
                plan.mWhere = Plan::Where::Here;
                plan.mLocation = actor.getRefData().getPosition().asVec3();
                break;
        }
        return plan;
    }

    void FalloutPackageRuntime::runAction(const MWWorld::Ptr& actor, const ESM4::AIPackage& package, int which)
    {
        const ESM4::AIPackage::Action& action
            = which == Begin ? package.mOnBegin : (which == End ? package.mOnEnd : package.mOnChange);
        // As for quest stages and INFOs: only a script the GECK compiled runs.
        if (!action.mHasCompiledScript || action.mScriptSource.empty())
            return;
        static constexpr std::array<const char*, 3> names = { "begin", "end", "change" };
        const std::uint64_t key = (std::uint64_t(1) << 48) | (std::uint64_t(package.mId.toUint32()) << 2)
            | static_cast<std::uint64_t>(which);
        const std::string name = "PACK " + package.mEditorId + " " + names[which] + " result script";
        Log(Debug::Info) << "Fallout packages: running " << name << " on " << nameOf(actor);
        ++mStats.mResultScripts;
        mScripts.runResultFragment(key, name, action.mScriptSource, actor);
    }

    void FalloutPackageRuntime::runBlocks(const MWWorld::Ptr& actor, const ESM4::AIPackage& package, int which)
    {
        FalloutInstance* instance = mScripts.findInstance(actor);
        if (instance == nullptr)
            return;
        const Compiler::FalloutBlockType type = which == Begin ? Compiler::FalloutBlockType::OnPackageStart
            : which == End                                     ? Compiler::FalloutBlockType::OnPackageDone
                                                               : Compiler::FalloutBlockType::OnPackageChange;
        mScripts.runBlock(*instance, type, {}, package.mEditorId);
    }

    void FalloutPackageRuntime::evaluatePackage(const MWWorld::Ptr& actor, bool resetAI)
    {
        // Actor::EvaluatePackage: unless asked for at once, the request is
        // only noted (and the actor's process made due); the next update
        // carries it out.
        ActorState* state = find(actor);
        if (state == nullptr)
        {
            if (!isFalloutActor(actor))
                return;
            // Its AI has not started yet: starting it makes the choice.
            actor.getClass().getCreatureStats(actor);
            state = find(actor);
            if (state == nullptr)
                return;
        }
        state->mEvaluatePending = true;
        state->mResetPending = state->mResetPending || resetAI;
    }

    void FalloutPackageRuntime::addScriptPackage(const MWWorld::Ptr& actor, const ESM4::AIPackage* package)
    {
        if (actor.isEmpty() || package == nullptr)
            return;
        if (isPlayer(actor))
        {
            auto& slot = mActors[keyOf(actor)];
            if (slot == nullptr)
                slot = std::make_unique<ActorState>();
            slot->mIsPlayer = true;
            Log(Debug::Info) << "Fallout packages: player AddScriptPackage " << nameOf(package)
                             << ": recorded (GetIsCurrentPackage answers it); the engine does not move the player "
                                "or its camera by package";
            switchTo(actor, *slot, package, true, true, "AddScriptPackage");
            return;
        }
        if (!isFalloutActor(actor))
            return;
        actor.getClass().getCreatureStats(actor);
        ActorState* state = find(actor);
        if (state == nullptr)
            return;
        // Cmd_AddScriptPackage: the package becomes the actor's at once.
        switchTo(actor, *state, package, true, true, "AddScriptPackage");
    }

    void FalloutPackageRuntime::removeScriptPackage(const MWWorld::Ptr& actor)
    {
        ActorState* state = find(actor);
        if (state == nullptr || !state->mFromScript)
            return;
        Log(Debug::Info) << "Fallout packages: " << nameOf(actor) << " RemoveScriptPackage " << nameOf(state->mCurrent);
        // Cmd_RemoveScriptPackage: the package ends (its OnPackageDone
        // blocks run) and the actor goes back to its list.
        if (state->mCurrent != nullptr)
            runBlocks(actor, *state->mCurrent, End);
        state->mFromScript = false;
        // The process lets go of the package before choosing again
        // (Cmd_RemoveScriptPackage): with nothing in the list applying, the
        // actor is left with none rather than keeping the removed one.
        state->mCurrent = nullptr;
        if (state->mIsPlayer)
            return;
        if (state->mProcedure != nullptr && state->mReleasing == nullptr)
            state->mReleasing = std::move(state->mProcedure);
        state->mProcedure.reset();
        evaluate(actor, *state, true, false);
    }

    void FalloutPackageRuntime::setRestrained(const MWWorld::Ptr& actor, bool restrained)
    {
        if (!isFalloutActor(actor))
            return;
        actor.getClass().getCreatureStats(actor);
        ActorState* state = find(actor);
        if (state == nullptr || state->mRestrained == restrained)
            return;
        state->mRestrained = restrained;
        Log(Debug::Info) << "Fallout packages: " << nameOf(actor) << (restrained ? " restrained" : " released");
        if (restrained)
        {
            // Cmd_SetRestrained: the actor stops where it is.
            MWMechanics::clearFalloutActorAi(actor);
            state->mProcedure.reset();
            state->mReleasing.reset();
        }
        else if (state->mCurrent != nullptr)
            startProcedure(actor, *state);
    }

    bool FalloutPackageRuntime::isRestrained(const MWWorld::Ptr& actor) const
    {
        const ActorState* state = find(actor);
        return state != nullptr && state->mRestrained;
    }

    void FalloutPackageRuntime::look(const MWWorld::Ptr& actor, const MWWorld::Ptr& target, bool face)
    {
        if (!isFalloutActor(actor) || target.isEmpty())
            return;
        actor.getClass().getCreatureStats(actor);
        ActorState* state = find(actor);
        if (state == nullptr)
            return;
        state->mLookTarget = target;
        state->mLookFace = face;
        if (!face)
        {
            Log(Debug::Verbose) << "Fallout packages: " << nameOf(actor) << " looks at " << nameOf(target)
                                << " (head tracking: recorded, no head animation yet)";
            return;
        }
        // Cmd_Look with its flag set: the body turns to the target.
        const osg::Vec3f delta = target.getRefData().getPosition().asVec3() - actor.getRefData().getPosition().asVec3();
        const float heading = std::atan2(delta.x(), delta.y());
        const osg::Vec3f rotation = actor.getRefData().getPosition().asRotationVec3();
        MWBase::Environment::get().getWorld()->rotateObject(
            actor, osg::Vec3f(rotation.x(), rotation.y(), heading), MWBase::RotationFlag_none);
        Log(Debug::Info) << "Fallout packages: " << nameOf(actor) << " turns to face " << nameOf(target);
    }

    void FalloutPackageRuntime::stopLook(const MWWorld::Ptr& actor)
    {
        if (ActorState* state = find(actor))
        {
            state->mLookTarget = MWWorld::Ptr();
            state->mLookFace = false;
        }
    }

    const ESM4::AIPackage* FalloutPackageRuntime::getCurrentPackage(const MWWorld::Ptr& actor) const
    {
        const ActorState* state = find(actor);
        return state == nullptr ? nullptr : state->mCurrent;
    }

    int FalloutPackageRuntime::getCurrentStep(const MWWorld::Ptr& actor) const
    {
        const ActorState* state = find(actor);
        if (state == nullptr || state->mProcedure == nullptr)
            return -1;
        return state->mProcedure->getStep();
    }

    std::string FalloutPackageRuntime::describe(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty())
            return "no such reference";
        if (isFalloutActor(actor))
            actor.getClass().getCreatureStats(actor);
        ActorState* state = find(actor);
        if (state == nullptr)
            return nameOf(actor) + ": no FNV package state";
        const FalloutAI::Calendar calendar = readCalendar();
        std::ostringstream text;
        text << nameOf(actor) << " at " << calendar.mHour << "h day " << calendar.mDayOfMonth << " month "
             << calendar.mMonth << " weekday " << calendar.mDayOfWeek << ": current " << nameOf(state->mCurrent)
             << (state->mFromScript ? " [script package]" : "") << (state->mRestrained ? " [restrained]" : "");
        if (state->mProcedure != nullptr)
            text << ", " << state->mProcedure->describe();
        if (state->mReleasing != nullptr)
            text << ", previous package still letting go";
        for (std::size_t i = 0; i < state->mPackages.size(); ++i)
        {
            const ESM4::AIPackage& package = *state->mPackages[i];
            const FalloutAI::Schedule schedule = scheduleOf(package);
            const bool scheduled = FalloutAI::matchesSchedule(schedule, calendar);
            const bool held = package.mConditions.empty() || conditionsHold(actor, package);
            const bool reached = state->mReached.count(package.mId) != 0;
            text << "\n  " << i << ' ' << nameOf(&package) << " [" << describeSchedule(schedule) << "] schedule "
                 << (scheduled ? "applies" : "does not apply") << ", conditions (" << package.mConditions.size() << ") "
                 << (held ? "hold" : "fail") << (reached ? ", reached today" : "")
                 << (&package == state->mCurrent ? "  <-- current" : "");
        }
        return text.str();
    }

    std::string FalloutPackageRuntime::evaluateNow(const MWWorld::Ptr& actor, bool resetAI)
    {
        if (!isFalloutActor(actor))
            return nameOf(actor) + " is not an FNV actor";
        actor.getClass().getCreatureStats(actor);
        ActorState* state = find(actor);
        if (state == nullptr)
            return nameOf(actor) + ": no FNV package state";
        evaluate(actor, *state, true, resetAI);
        return nameOf(actor) + " runs " + nameOf(state->mCurrent);
    }
}
