#ifndef GAME_SCRIPT_FALLOUTSCRIPTS_H
#define GAME_SCRIPT_FALLOUTSCRIPTS_H

#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <vector>

#include <components/compiler/context.hpp>
#include <components/compiler/extensions.hpp>
#include <components/compiler/falloutfileparser.hpp>
#include <components/compiler/falloutfragment.hpp>
#include <components/compiler/streamerrorhandler.hpp>
#include <components/esm/refid.hpp>
#include <components/interpreter/interpreter.hpp>
#include <components/interpreter/types.hpp>

#include "../mwworld/ptr.hpp"

#include "falloutmenumode.hpp"
#include "falloutquests.hpp"

namespace ESM4
{
    struct Quest;
    struct QuestLogEntry;
    struct ScriptDefinition;
}

namespace MWWorld
{
    class CellStore;
    class ESMStore;
}

namespace MWScript
{
    class FalloutCommandRuntime;
    class FalloutConditions;
    class FalloutMessageRuntime;
    class FalloutChargenRuntime;
    class FalloutDialogueRuntime;
    class FalloutPackageRuntime;
    class FalloutScripts;

    /// What an FNV script sees at compile time. Every bare name in the source
    /// is either an editor id the game files declare or a call, and only the
    /// store's name index can tell the two apart -- a context that answered
    /// "yes, an id" to everything read a quarter of the corpus.
    class FalloutCompilerContext : public Compiler::Context
    {
        FalloutScripts& mScripts;
        mutable std::map<std::string, int> mMissingFunctions;

    public:
        explicit FalloutCompilerContext(FalloutScripts& scripts);

        bool canDeclareLocals() const override { return true; }

        Compiler::Dialect getDialect() const override { return Compiler::Dialect::Fallout; }

        char getGlobalType(const std::string& name) const override;

        std::pair<char, bool> getMemberType(const std::string& name, const ESM::RefId& id) const override;

        bool isId(const ESM::RefId& name) const override;

        void reportMissingFunction(std::string_view name) const override;

        /// Every call the extensions table does not implement, with how many
        /// scripts named it. This is the roadmap's completeness number for
        /// this area, taken from the game's own sources.
        const std::map<std::string, int>& getMissingFunctions() const { return mMissingFunctions; }
    };

    /// The values of one script instance's locals. Mirrors Compiler::Locals'
    /// three index spaces; a Fallout `ref` local is a long holding a FormId in
    /// the 32-bit form the game writes.
    struct FalloutLocals
    {
        std::vector<Interpreter::Type_Short> mShorts;
        std::vector<Interpreter::Type_Integer> mLongs;
        std::vector<Interpreter::Type_Float> mFloats;

        void configure(const Compiler::Locals& declarations);

        double get(const Compiler::Locals& declarations, std::string_view name) const;
        bool set(const Compiler::Locals& declarations, std::string_view name, double value);
    };

    /// One script running on one thing: a placed reference, or a quest.
    struct FalloutInstance
    {
        ESM::RefId mScript;
        FalloutLocals mLocals;
        /// Empty for a quest script, which has no reference to run on.
        MWWorld::Ptr mTarget;
        /// The quest whose variables this instance holds, for a quest script.
        ESM::RefId mQuest;

        /// Has OnLoad run since the instance appeared?
        bool mLoaded = false;
        /// Was the player inside this reference's trigger volume last frame?
        bool mPlayerInside = false;
        /// MarkForDelete: the reference is gone and its blocks stop running.
        bool mDeleted = false;
        /// A block of this instance is on the stack right now.
        bool mRunning = false;
        /// What ran, for the log, when it is not a script record: a stage
        /// result script.
        std::string mOrigin;
    };

    /// Compiles, instantiates and dispatches Fallout 3/New Vegas scripts.
    ///
    /// Kept apart from the Morrowind machinery (ScriptManager, LocalScripts,
    /// RefData::getLocals) on purpose: a Morrowind script is one body run
    /// every frame against ESM3 locals, and an FNV script is several named
    /// blocks over an SLSD table, each run on a different occasion. Sharing
    /// the pipeline would mean a dialect flag inside every step of it.
    class FalloutScripts
    {
    public:
        struct Program
        {
            Compiler::FalloutScript mScript;
            /// False when the record has no source, or the source did not
            /// compile. The blocks that did compile still run.
            bool mUsable = false;
        };

        struct Stats
        {
            std::size_t mCompiled = 0;
            std::size_t mFailed = 0;
            std::size_t mInstances = 0;
            std::size_t mQuests = 0;
            std::size_t mBlocksRun = 0;
            /// Time spent in update(), which is the whole per-frame cost of
            /// this subsystem: reported rather than estimated.
            std::size_t mFrames = 0;
            std::size_t mMicroseconds = 0;
            /// The part of mMicroseconds spent deciding which quest scripts
            /// are due and running them.
            std::size_t mQuestMicroseconds = 0;
            std::size_t mQuestScriptsRun = 0;
            std::size_t mFragmentsCompiled = 0;
            std::size_t mFragmentsFailed = 0;
        };

        explicit FalloutScripts(const MWWorld::ESMStore& store, int warningsMode);
        ~FalloutScripts();

        const MWWorld::ESMStore& getStore() const { return mStore; }

        /// The condition (CTDA) evaluator, which reads this runtime's
        /// globals and script variables.
        FalloutConditions& getConditions();

        /// Messages, message boxes, notifications and notes.
        FalloutMessageRuntime& getMessages();

        /// World and actor commands: player controls, destroyed and open
        /// state, actor flags (falloutcommands.hpp).
        FalloutCommandRuntime& getCommands();
        /// The character creation and level-up menus, and the player's FNV
        /// race and sex.
        FalloutChargenRuntime& getChargen();

        void clear();

        /// Compiled on first ask, then kept. Null when the script record is
        /// missing or carries no source.
        const Program* getProgram(const ESM::RefId& scriptId);

        /// The locals a script declares, whether or not its blocks compiled.
        const Compiler::Locals* getDeclarations(const ESM::RefId& scriptId);

        /// The script the ESM4 record \a id runs: a quest's script, a base
        /// record's SCRI link, a placed reference's base script, or the SCPT
        /// record itself.
        ESM::RefId getScriptOf(const ESM::RefId& id) const;

        /// \return the record \a editorId names, or an empty id.
        ESM::RefId resolveName(std::string_view editorId) const;

        /// Every scripted reference in \a cell gets an instance, and its
        /// OnLoad block runs on the next update.
        void addCell(MWWorld::CellStore* cell);
        void removeCell(const MWWorld::CellStore* cell);

        /// One frame: OnLoad for new instances, GameMode for all of them, and
        /// OnTriggerEnter/OnTriggerLeave for those with a trigger volume the
        /// player crossed.
        void update(float duration);

        /// The player (or another actor) used something.
        void onActivate(const MWWorld::Ptr& target, const MWWorld::Ptr& actor);

        FalloutInstance* findInstance(const MWWorld::Ptr& ptr);
        FalloutInstance* findInstance(const ESM::RefId& recordId);
        /// A quest script's instance, created on first use. Null when the
        /// quest has no script.
        FalloutInstance* getQuestInstance(const ESM::RefId& questId);

        /// The reference an editor id or a FormId names, if it is loaded.
        MWWorld::Ptr findReference(const ESM::RefId& recordId);

        /// The FormId a script sees for \a ptr. The player is not a cell
        /// reference and has no FNV FormId of its own in this engine, so it
        /// answers as the game's PlayerRef -- which is what `GetActionRef`
        /// has to return for `if rUser == player` to hold.
        ESM::RefId getScriptIdOf(const MWWorld::Ptr& ptr);

        /// Does \a recordId name \a ptr? `player` and `PlayerRef` both name
        /// the player, as they do in the game.
        bool isReferenceTo(const MWWorld::Ptr& ptr, const ESM::RefId& recordId);

        /// \return is \a recordId one of the game's names for the player?
        bool isPlayerRecord(const ESM::RefId& recordId);

        float getGlobal(std::string_view name) const;
        /// nullopt when \a id is not a GLOB.
        std::optional<float> getGlobal(const ESM::RefId& id) const;
        void setGlobal(std::string_view name, float value);
        char getGlobalType(std::string_view name) const;

        /// Seconds since this instance's last block ran, for GetSecondsPassed.
        float getFrameDuration() const { return mFrameDuration; }
        /// GetSecondsPassed in a quest script: the time since that script last
        /// ran, 0 outside one or when not known.
        float getQuestScriptSeconds() const { return mQuestSeconds; }

        /// Every quest's state: stages, objectives, running. The query
        /// interface for the rest of the engine is FalloutQuests'.
        FalloutQuests& getQuests() { return mQuestStates; }
        /// The console's fnvsetstage before the quests have started (a
        /// scenario's console file runs at launch): carried out right after
        /// they start, in order.
        void queueConsoleSetStage(const ESM::RefId& quest, int stage, std::string label);
        const FalloutQuests& getQuests() const { return mQuestStates; }

        /// Run a quest stage's log entry result script now, as the game does:
        /// on the player, with no variables of its own.
        void runStageResultScript(
            const ESM4::Quest& quest, std::size_t stageIndex, std::size_t entryIndex, const ESM4::QuestLogEntry& entry);

        /// Run a result script that is not a quest stage's (a dialogue
        /// INFO's) on \a target, with no variables of its own. Compiled on
        /// first use and cached under \a key. \return did it compile?
        bool runResultFragment(
            std::uint64_t key, const std::string& name, const std::string& source, const MWWorld::Ptr& target);

        /// Topics, INFOs and the conversation (FalloutDialogueRuntime).
        FalloutDialogueRuntime& getDialogue();

        /// AI packages: which one each FNV actor runs (FalloutPackageRuntime).
        FalloutPackageRuntime& getPackages();

        const FalloutCompilerContext& getContext() const { return mContext; }

        /// The next start of the quests is a new game: seed the engine's
        /// clock from the game's calendar globals.
        void newGame() { mNewGame = true; }

        /// The script and reference (or stage) behind \a instance, for the log.
        std::string describe(const FalloutInstance& instance) const;
        const Stats& getStats() const { return mStats; }
        /// Written to the log at shutdown, and the report's follow-up list.
        void logCensus() const;

        /// Run one named block of \a instance now, if the script has it.
        /// \return did a block run?
        bool runBlock(FalloutInstance& instance, Compiler::FalloutBlockType type, const MWWorld::Ptr& actionRef = {},
            std::string_view parameter = {});

    private:
        struct Fragment
        {
            Compiler::FalloutFragment mFragment;
            bool mUsable = false;
        };

        void addReference(const MWWorld::Ptr& ptr);
        void startQuests();
        struct QueuedSetStage
        {
            ESM::RefId mQuest;
            int mStage = 0;
            std::string mLabel;
        };
        std::vector<QueuedSetStage> mQueuedSetStages;
        void runQuestScripts(float duration);
        void readPlayerRecords();
        void refreshTarget(FalloutInstance& instance) const;
        void runInstance(FalloutInstance& instance, float duration);
        void updateTrigger(FalloutInstance& instance, const MWWorld::Ptr& player);

        const MWWorld::ESMStore& mStore;
        Compiler::StreamErrorHandler mErrorHandler;
        Compiler::Extensions mExtensions;
        FalloutCompilerContext mContext;
        Interpreter::Interpreter mInterpreter;

        std::unordered_map<ESM::RefId, Program> mPrograms;
        /// Stage result scripts, compiled on first run: quest FormId, stage
        /// position, log entry position.
        std::map<std::tuple<std::uint32_t, std::size_t, std::size_t>, Fragment> mFragments;
        FalloutQuests mQuestStates;
        std::vector<const ESM4::Quest*> mDueQuests;
        /// Instances live in a list so a pointer to one survives the
        /// insertions a running block can cause (Enable on a reference in a
        /// cell that has not been visited yet).
        std::list<FalloutInstance> mInstances;
        /// The instances update() visits: those whose reference is in a cell
        /// the scene has loaded, plus every quest. An instance created for a
        /// reference in a cell nobody has walked into -- which happens as soon
        /// as one script reads another's variables -- keeps its locals in
        /// mInstances but is not dispatched, so the per-frame cost follows the
        /// loaded cells rather than everything the session has ever touched.
        std::vector<FalloutInstance*> mActive;
        std::unordered_map<const MWWorld::LiveCellRefBase*, FalloutInstance*> mByReference;
        std::unordered_map<ESM::RefId, FalloutInstance*> mByRecord;
        std::unordered_map<ESM::RefId, FalloutInstance*> mQuests;
        std::unordered_map<ESM::RefId, float> mGlobals;
        /// FNV's own names for the player -- the NPC_ record and its placed
        /// ACHR -- read out of the files rather than hardcoded. The player is
        /// not a cell reference the world model can hand back, so a script
        /// naming it has to be answered separately.
        std::vector<ESM::RefId> mPlayerRecords;
        bool mPlayerRecordsRead = false;

        std::unique_ptr<FalloutConditions> mConditions;
        std::unique_ptr<FalloutMessageRuntime> mMessages;
        std::unique_ptr<FalloutCommandRuntime> mCommands;
        std::unique_ptr<FalloutChargenRuntime> mChargen;
        std::unique_ptr<FalloutDialogueRuntime> mDialogue;
        std::unique_ptr<FalloutPackageRuntime> mPackages;
        std::unordered_map<std::uint64_t, Fragment> mResultFragments;
        /// Who is activating the reference whose OnActivate block runs.
        MWWorld::Ptr mActivator;

        float mFrameDuration = 0.f;
        float mQuestSeconds = 0.f;
        /// The original's id of the open menu, while one is open: scripts then
        /// run MenuMode blocks instead of GameMode.
        std::optional<int> mMenu;
        FalloutMenuMode mMenuMode;
        bool mNewGame = false;
        float mSinceCensus = 0.f;
        Stats mStats;
    };
}

#endif
