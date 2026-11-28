#ifndef GAME_SCRIPT_FALLOUTPACKAGES_H
#define GAME_SCRIPT_FALLOUTPACKAGES_H

#include <cstddef>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <components/esm/formid.hpp>
#include <components/falloutai/schedule.hpp>

#include "../mwworld/ptr.hpp"

namespace ESM4
{
    struct AIPackage;
}

namespace MWMechanics
{
    class FalloutAiProcedure;
    struct FalloutPackagePlan;
}

namespace MWScript
{
    class FalloutScripts;

    /// \brief Fallout: New Vegas AI packages for the session: which package
    /// each FNV actor runs, when that is decided again, the script package a
    /// script gave it, and the procedure running the package on the engine's
    /// AI (MWMechanics::FalloutAiProcedure).
    ///
    /// The choice follows the original game (see the packages report): the
    /// actor's list in order, the first package whose schedule applies and
    /// whose conditions hold of the actor (with the package's target as the
    /// other party); a package that must complete or must reach its location
    /// holds the actor until it has; the choice is made again every 20
    /// seconds, whenever the game hour changes, and on EvaluatePackage or
    /// ResetAI. When nothing applies the actor keeps the package it has.
    ///
    /// One object with a clear reset (FalloutScripts::clear, on a new game or
    /// a load); nothing is saved yet. Actors are keyed by their reference's
    /// FormId; the player by a key of its own.
    class FalloutPackageRuntime
    {
    public:
        struct Stats
        {
            std::size_t mActors = 0;
            std::size_t mEvaluations = 0;
            std::size_t mChanges = 0;
            std::size_t mResultScripts = 0;
            /// update()'s own cost, measured: the whole per-frame cost of
            /// this runtime (selection, conditions, procedures).
            std::size_t mFrames = 0;
            std::size_t mMicroseconds = 0;
            std::size_t mWorstMicroseconds = 0;
        };

        explicit FalloutPackageRuntime(FalloutScripts& scripts);
        ~FalloutPackageRuntime();

        void clear();

        /// An FNV actor's AI starts (the ESM4 NPC and creature classes, the
        /// first time its stats are asked for): its package list, templates
        /// followed. The first choice is made now, so a Sandbox actor's wander
        /// starts on the same frame it always did.
        /// \a usesFurniture: false for creatures, which never sit.
        void startActor(
            const MWWorld::Ptr& actor, const std::vector<const ESM4::AIPackage*>& packages, bool usesFurniture);

        /// One frame: procedures, buffered evaluations, the periodic one.
        void update(float duration);

        // ---- script functions
        /// EvaluatePackage (\a resetAI false) and ResetAI: buffered, as the
        /// game does, and carried out on the next update.
        void evaluatePackage(const MWWorld::Ptr& actor, bool resetAI);
        void addScriptPackage(const MWWorld::Ptr& actor, const ESM4::AIPackage* package);
        void removeScriptPackage(const MWWorld::Ptr& actor);
        void setRestrained(const MWWorld::Ptr& actor, bool restrained);
        bool isRestrained(const MWWorld::Ptr& actor) const;
        /// Look: \a face turns the body to the target; otherwise the head
        /// would track it (no head tracking exists yet: recorded only).
        void look(const MWWorld::Ptr& actor, const MWWorld::Ptr& target, bool face);
        void stopLook(const MWWorld::Ptr& actor);

        // ---- queries
        /// The package \a actor runs, or null.
        const ESM4::AIPackage* getCurrentPackage(const MWWorld::Ptr& actor) const;
        /// The game's step code of its procedure, or -1 when it runs none.
        int getCurrentStep(const MWWorld::Ptr& actor) const;

        /// The console listing: every package of the actor's list with its
        /// schedule, whether that applies now, its conditions' result, and
        /// which one runs.
        std::string describe(const MWWorld::Ptr& actor);
        /// Make the choice again now, as EvaluatePackage would on its next
        /// update. \return what was chosen, for the console.
        std::string evaluateNow(const MWWorld::Ptr& actor, bool resetAI);

        const Stats& getStats() const { return mStats; }
        void logStats() const;

        /// The calendar package schedules read, from the game's globals.
        static FalloutAI::Calendar readCalendar();

    private:
        struct ActorState;

        ActorState* find(const MWWorld::Ptr& actor);
        const ActorState* find(const MWWorld::Ptr& actor) const;
        static ESM::FormId keyOf(const MWWorld::Ptr& actor);

        void updateActor(const MWWorld::Ptr& actor, ActorState& state, float duration);
        /// \a force: EvaluatePackage, past the hold rules.
        void evaluate(const MWWorld::Ptr& actor, ActorState& state, bool force, bool reset);
        const ESM4::AIPackage* select(const MWWorld::Ptr& actor, ActorState& state, std::size_t* index);
        bool conditionsHold(const MWWorld::Ptr& actor, const ESM4::AIPackage& package);
        void switchTo(const MWWorld::Ptr& actor, ActorState& state, const ESM4::AIPackage* package, bool fromScript,
            bool restart, const std::string& why);
        void startProcedure(const MWWorld::Ptr& actor, ActorState& state);
        void onProcedureDone(const MWWorld::Ptr& actor, ActorState& state);
        MWMechanics::FalloutPackagePlan makePlan(const MWWorld::Ptr& actor, const ESM4::AIPackage& package);
        MWWorld::Ptr findTarget(const ESM4::AIPackage& package);

        /// OnBegin/OnEnd/OnChange result scripts, on the actor.
        void runAction(const MWWorld::Ptr& actor, const ESM4::AIPackage& package, int which);
        /// The actor's own script's OnPackageStart/Done/Change blocks.
        void runBlocks(const MWWorld::Ptr& actor, const ESM4::AIPackage& package, int which);

        FalloutScripts& mScripts;
        std::map<ESM::FormId, std::unique_ptr<ActorState>> mActors;
        Stats mStats;
    };
}

namespace MWScript
{
    /// The hook the ESM4 NPC and creature classes call when an actor's AI
    /// starts. \return false when there is no Fallout script runtime to hand
    /// the actor to (no script manager: a test harness), so the caller keeps
    /// its own default.
    bool startFalloutActorPackages(
        const MWWorld::Ptr& actor, const std::vector<const ESM4::AIPackage*>& packages, bool usesFurniture);
}

#endif
