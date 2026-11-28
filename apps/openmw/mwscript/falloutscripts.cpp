#include "falloutscripts.hpp"

#include "falloutconditions.hpp"
#include "falloutdialogueruntime.hpp"

#include <algorithm>
#include <chrono>
#include <sstream>

#include <components/compiler/exception.hpp>
#include <components/compiler/falloutextensions.hpp>
#include <components/compiler/locals.hpp>
#include <components/compiler/scanner.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm4/loadachr.hpp>
#include <components/esm4/loadglob.hpp>
#include <components/esm4/loadqust.hpp>
#include <components/esm4/loadrefr.hpp>
#include <components/esm4/loadscpt.hpp>
#include <components/interpreter/installopcodes.hpp>
#include <components/misc/convert.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/falloutfactions.hpp"
#include "../mwmechanics/falloutinventory.hpp"
#include "../mwmechanics/falloutperks.hpp"

#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/scene.hpp"
#include "../mwworld/worldmodel.hpp"

#include "falloutchargen.hpp"
#include "falloutcommands.hpp"
#include "falloutextensions.hpp"
#include "falloutinterpretercontext.hpp"
#include "falloutmessages.hpp"
#include "falloutnotification.hpp"
#include "falloutpackages.hpp"
#include "falloutqueries.hpp"

namespace MWScript
{
    namespace
    {
        // The block parameter is the actor or object the block filters on:
        // `begin OnTriggerEnter player` fires for the player and nothing else.
        // Only the player is tested in this milestone, so a parameter naming
        // anything else means the block does not run rather than that it runs
        // for the wrong actor.
        bool parameterMatchesPlayer(std::string_view parameter)
        {
            return parameter.empty() || Misc::StringUtils::ciEqual(parameter, "player")
                || Misc::StringUtils::ciEqual(parameter, "playerref");
        }

        // The game's menu mode: while a menu is open, scripts run their
        // MenuMode blocks instead of GameMode -- every MenuMode block with no
        // menu number, and those naming the open menu. The numbers are the
        // original's menu ids (include/Interface.h of the reference: 1001 the
        // message menu, 1009 the dialogue menu); a window of this engine with
        // no FNV counterpart yet answers 0, which only the blocks without a
        // number take. The console is the original's overlay rather than a
        // menu, and scripts keep their GameMode under it.
        std::optional<int> currentMenu(std::optional<int> chargenMenu)
        {
            const MWBase::WindowManager* windows = MWBase::Environment::get().getWindowManager();
            if (windows == nullptr)
                return std::nullopt;
            if (windows->isInteractiveMessageBoxActive())
                return 1001;
            // A character creation or level-up menu (falloutchargen.hpp).
            if (chargenMenu)
                return chargenMenu;
            switch (windows->getMode())
            {
                case MWGui::GM_None:
                    return std::nullopt;
                case MWGui::GM_Dialogue:
                    return 1009;
                default:
                    return 0;
            }
        }
    }

    FalloutCompilerContext::FalloutCompilerContext(FalloutScripts& scripts)
        : mScripts(scripts)
    {
    }

    char FalloutCompilerContext::getGlobalType(const std::string& name) const
    {
        return mScripts.getGlobalType(name);
    }

    std::pair<char, bool> FalloutCompilerContext::getMemberType(const std::string& name, const ESM::RefId& id) const
    {
        // Read straight out of the SLSD table rather than by compiling the
        // other script: script A's members are asked about while A itself may
        // be mid-compile, and the file already carries the answer. The table
        // separates integers from floats, which is the only distinction the
        // generated code needs -- short and long differ in the opcode, not in
        // where the value is kept, and members are read back by name.
        const ESM::RefId record = mScripts.resolveName(id.getRefIdString());
        if (record.empty())
            return { ' ', false };

        const ESM::RefId scriptId = mScripts.getScriptOf(record);
        if (scriptId.empty())
            return { ' ', false };

        const ESM4::Script* script = mScripts.getStore().get<ESM4::Script>().search(scriptId);
        if (script == nullptr)
            return { ' ', false };

        // second: "script of a reference" -- false for a quest, whose script
        // has one instance for the whole game.
        const bool isReference = mScripts.getStore().get<ESM4::Quest>().search(record) == nullptr;

        for (const ESM4::ScriptLocalVariableData& local : script->mScript.localVarData)
        {
            if (!Misc::StringUtils::ciEqual(local.variableName, name))
                continue;
            const char type = script->mScript.getVariableType(local) == ESM4::ScriptVariableType::Float ? 'f' : 'l';
            return { type, isReference };
        }

        return { ' ', isReference };
    }

    bool FalloutCompilerContext::isId(const ESM::RefId& name) const
    {
        return !mScripts.resolveName(name.getRefIdString()).empty();
    }

    void FalloutCompilerContext::reportMissingFunction(std::string_view name) const
    {
        ++mMissingFunctions[Misc::StringUtils::lowerCase(name)];
    }

    void FalloutLocals::configure(const Compiler::Locals& declarations)
    {
        mShorts.clear();
        mShorts.resize(declarations.get('s').size(), 0);
        mLongs.clear();
        mLongs.resize(declarations.get('l').size(), 0);
        mFloats.clear();
        mFloats.resize(declarations.get('f').size(), 0.f);
    }

    double FalloutLocals::get(const Compiler::Locals& declarations, std::string_view name) const
    {
        const std::string lowered = Misc::StringUtils::lowerCase(name);
        int index = declarations.searchIndex('s', lowered);
        if (index >= 0 && static_cast<std::size_t>(index) < mShorts.size())
            return mShorts[index];
        index = declarations.searchIndex('l', lowered);
        if (index >= 0 && static_cast<std::size_t>(index) < mLongs.size())
            return mLongs[index];
        index = declarations.searchIndex('f', lowered);
        if (index >= 0 && static_cast<std::size_t>(index) < mFloats.size())
            return mFloats[index];
        return 0.0;
    }

    bool FalloutLocals::set(const Compiler::Locals& declarations, std::string_view name, double value)
    {
        const std::string lowered = Misc::StringUtils::lowerCase(name);
        int index = declarations.searchIndex('s', lowered);
        if (index >= 0 && static_cast<std::size_t>(index) < mShorts.size())
        {
            mShorts[index] = static_cast<Interpreter::Type_Short>(value);
            return true;
        }
        index = declarations.searchIndex('l', lowered);
        if (index >= 0 && static_cast<std::size_t>(index) < mLongs.size())
        {
            mLongs[index] = static_cast<Interpreter::Type_Integer>(value);
            return true;
        }
        index = declarations.searchIndex('f', lowered);
        if (index >= 0 && static_cast<std::size_t>(index) < mFloats.size())
        {
            mFloats[index] = static_cast<Interpreter::Type_Float>(value);
            return true;
        }
        return false;
    }

    FalloutScripts::FalloutScripts(const MWWorld::ESMStore& store, int warningsMode)
        : mStore(store)
        , mContext(*this)
    {
        Compiler::registerFalloutExtensions(mExtensions);
        mContext.setExtensions(&mExtensions);
        mErrorHandler.setWarningsMode(warningsMode);
        // The core instructions -- push, jump, the arithmetic, locals,
        // members, globals -- and then the Fallout function set on top.
        Interpreter::installOpcodes(mInterpreter);
        installFalloutOpcodes(mInterpreter);
    }

    FalloutScripts::~FalloutScripts() = default;

    FalloutDialogueRuntime& FalloutScripts::getDialogue()
    {
        if (mDialogue == nullptr)
            mDialogue = std::make_unique<FalloutDialogueRuntime>(*this);
        return *mDialogue;
    }

    FalloutPackageRuntime& FalloutScripts::getPackages()
    {
        if (mPackages == nullptr)
            mPackages = std::make_unique<FalloutPackageRuntime>(*this);
        return *mPackages;
    }

    bool FalloutScripts::runResultFragment(
        std::uint64_t key, const std::string& name, const std::string& source, const MWWorld::Ptr& target)
    {
        auto found = mResultFragments.find(key);
        if (found == mResultFragments.end())
        {
            found = mResultFragments.emplace(key, Fragment{}).first;
            Fragment& fragment = found->second;
            const Compiler::ContextOverride override(mErrorHandler, name);
            mErrorHandler.reset();
            try
            {
                fragment.mUsable = Compiler::compileFalloutFragment(source, mErrorHandler, mContext, fragment.mFragment)
                    && mErrorHandler.isGood();
            }
            catch (const std::exception& error)
            {
                Log(Debug::Error) << "Fallout " << name << " threw while compiling: " << error.what();
                fragment.mUsable = false;
            }
            if (fragment.mUsable)
                ++mStats.mFragmentsCompiled;
            else
            {
                ++mStats.mFragmentsFailed;
                Log(Debug::Warning) << "Fallout " << name << " did not compile; it will not run";
            }
        }

        const Fragment& fragment = found->second;
        if (!fragment.mUsable)
            return false;
        if (fragment.mFragment.mProgram.mInstructions.empty())
            return true;

        FalloutInstance instance;
        instance.mOrigin = name;
        instance.mTarget = target;
        instance.mLocals.configure(fragment.mFragment.mLocals);
        FalloutInterpreterContext context(*this, instance);
        try
        {
            mInterpreter.run(fragment.mFragment.mProgram, context);
            ++mStats.mBlocksRun;
        }
        catch (const std::exception& error)
        {
            Log(Debug::Error) << "Fallout " << name << " failed: " << error.what();
        }
        return true;
    }

    FalloutConditions& FalloutScripts::getConditions()
    {
        if (mConditions == nullptr)
            mConditions = std::make_unique<FalloutConditions>(*this);
        return *mConditions;
    }

    FalloutChargenRuntime& FalloutScripts::getChargen()
    {
        if (mChargen == nullptr)
            mChargen = std::make_unique<FalloutChargenRuntime>(*this);
        return *mChargen;
    }

    FalloutMessageRuntime& FalloutScripts::getMessages()
    {
        if (mMessages == nullptr)
            mMessages = std::make_unique<FalloutMessageRuntime>(*this);
        return *mMessages;
    }

    FalloutCommandRuntime& FalloutScripts::getCommands()
    {
        if (mCommands == nullptr)
            mCommands = std::make_unique<FalloutCommandRuntime>();
        return *mCommands;
    }

    void FalloutScripts::clear()
    {
        mInstances.clear();
        mActive.clear();
        mByReference.clear();
        mByRecord.clear();
        mQuests.clear();
        mGlobals.clear();
        // A new game or a loaded one: quests start over on the next update.
        // Save games carry no script state yet, so both begin from the files.
        mQuestStates.clear();
        if (mMessages != nullptr)
            mMessages->clear();
        if (mChargen != nullptr)
            mChargen->clear();
        MWMechanics::FalloutFactions::get().reset();
        // Inventories are built again from the records as references ask.
        MWMechanics::FalloutInventory::reset();
        // Perks, tag skills and pending level-ups start again from the files.
        MWMechanics::FalloutPerks::get().reset();
        if (mDialogue != nullptr)
            mDialogue->clear();
        if (mCommands != nullptr)
            mCommands->clear();
        if (mPackages != nullptr)
            mPackages->clear();
        mStats.mInstances = 0;
        mStats.mQuests = 0;
    }

    const FalloutScripts::Program* FalloutScripts::getProgram(const ESM::RefId& scriptId)
    {
        if (scriptId.empty())
            return nullptr;

        const auto cached = mPrograms.find(scriptId);
        if (cached != mPrograms.end())
            return &cached->second;

        const ESM4::Script* record = mStore.get<ESM4::Script>().search(scriptId);
        if (record == nullptr)
            return nullptr;

        // Insert before compiling: the compiler asks this class about other
        // scripts, and a script that names itself must not start a second
        // compile of itself.
        Program& program = mPrograms.emplace(scriptId, Program{}).first->second;

        if (record->mScript.scriptSource.empty())
        {
            // Every SCPT record in the base game and in all four tested DLCs
            // carries source. A record without it needs the SCDA decompiler
            // that milestone A decided against, so say so rather than
            // silently running nothing.
            Log(Debug::Warning) << "Fallout script " << record->mEditorId
                                << " has compiled bytecode but no source; it cannot run";
            ++mStats.mFailed;
            return &program;
        }

        const Compiler::ContextOverride override(mErrorHandler, record->mEditorId);
        mErrorHandler.reset();

        try
        {
            Compiler::FalloutFileParser parser(mErrorHandler, mContext);
            std::istringstream input(record->mScript.scriptSource);
            Compiler::Scanner scanner(mErrorHandler, input, mContext.getExtensions());
            scanner.scan(parser);
            program.mScript = parser.getScript();
            program.mUsable = mErrorHandler.isGood();
        }
        catch (const Compiler::SourceException&)
        {
            // Already reported through the error handler.
            program.mUsable = false;
        }
        catch (const std::exception& error)
        {
            Log(Debug::Error) << "Fallout script " << record->mEditorId << " threw while compiling: " << error.what();
            program.mUsable = false;
        }

        if (program.mUsable)
            ++mStats.mCompiled;
        else
        {
            ++mStats.mFailed;
            Log(Debug::Warning) << "Fallout script " << record->mEditorId << " did not compile; it will not run";
        }

        return &program;
    }

    const Compiler::Locals* FalloutScripts::getDeclarations(const ESM::RefId& scriptId)
    {
        const Program* program = getProgram(scriptId);
        if (program == nullptr)
            return nullptr;
        return &program->mScript.mLocals;
    }

    ESM::RefId FalloutScripts::getScriptOf(const ESM::RefId& id) const
    {
        if (id.empty())
            return {};

        // A base record's SCRI link, or a quest's script.
        if (const ESM::RefId script = mStore.searchScriptOf(id); !script.empty())
            return script;

        // The script record itself, named directly.
        if (mStore.get<ESM4::Script>().search(id) != nullptr)
            return id;

        // A placed reference runs its base record's script: no REFR in the
        // base game carries a SCRI of its own.
        const ESM::FormId* formId = id.getIf<ESM::FormId>();
        if (formId == nullptr)
            return {};
        if (const ESM4::Reference* reference = mStore.get<ESM4::Reference>().searchStatic(*formId))
            return mStore.searchScriptOf(ESM::RefId::formIdRefId(reference->mBaseObj));
        if (const ESM4::ActorCharacter* actor = mStore.get<ESM4::ActorCharacter>().searchStatic(*formId))
            return mStore.searchScriptOf(ESM::RefId::formIdRefId(actor->mBaseObj));
        // A placed creature (ACRE) -- Victor, the bighorners -- is an actor
        // reference of its own record type.
        if (const ESM4::ActorCreature* creature = mStore.get<ESM4::ActorCreature>().searchStatic(*formId))
            return mStore.searchScriptOf(ESM::RefId::formIdRefId(creature->mBaseObj));

        return {};
    }

    ESM::RefId FalloutScripts::resolveName(std::string_view editorId) const
    {
        ESM::RefId id = mStore.searchByEditorId(editorId);
        // PlayerREF is no record in the files: the game reserves FormId 0x14
        // for the player's reference and its compiler knows the name (47 call
        // sites in FalloutNV.esm, VHDKimballSpeechSCRIPT among them). Without
        // it the name compiled as an unknown call yielding 0.
        if (id.empty() && Misc::StringUtils::ciEqual(editorId, "playerref"))
            id = ESM::RefId::formIdRefId(ESM::FormId::fromUint32(0x14));
        return id;
    }

    void FalloutScripts::readPlayerRecords()
    {
        if (mPlayerRecordsRead)
            return;
        mPlayerRecordsRead = true;
        // PlayerRef first: it is the reference, and getScriptIdOf answers it.
        for (const char* name : { "playerref", "player" })
            if (const ESM::RefId id = resolveName(name); !id.empty())
                mPlayerRecords.push_back(id);
    }

    bool FalloutScripts::isPlayerRecord(const ESM::RefId& recordId)
    {
        readPlayerRecords();
        return std::find(mPlayerRecords.begin(), mPlayerRecords.end(), recordId) != mPlayerRecords.end();
    }

    ESM::RefId FalloutScripts::getScriptIdOf(const MWWorld::Ptr& ptr)
    {
        if (ptr.isEmpty())
            return {};
        if (ptr == MWBase::Environment::get().getWorld()->getPlayerPtr())
        {
            readPlayerRecords();
            return mPlayerRecords.empty() ? ESM::RefId() : mPlayerRecords.front();
        }
        return ESM::RefId::formIdRefId(ptr.getCellRef().getRefNum());
    }

    bool FalloutScripts::isReferenceTo(const MWWorld::Ptr& ptr, const ESM::RefId& recordId)
    {
        if (ptr.isEmpty() || recordId.empty())
            return false;
        if (ptr == MWBase::Environment::get().getWorld()->getPlayerPtr())
            return isPlayerRecord(recordId);
        return ESM::RefId::formIdRefId(ptr.getCellRef().getRefNum()) == recordId;
    }

    MWWorld::Ptr FalloutScripts::findReference(const ESM::RefId& recordId)
    {
        if (isPlayerRecord(recordId))
            return MWBase::Environment::get().getWorld()->getPlayerPtr();

        const ESM::FormId* formIdPtr = recordId.getIf<ESM::FormId>();
        if (formIdPtr == nullptr)
            return {};
        const ESM::FormId formId = *formIdPtr;
        MWWorld::WorldModel& worldModel = *MWBase::Environment::get().getWorldModel();

        // A reference PlaceAtMe created: the game's 0xFF prefix over the
        // engine's own counter (FalloutCommandRuntime::createdReferenceId).
        if (formId.mContentFile == 0xff)
            return worldModel.getPtr(ESM::RefNum{ formId.mIndex, -1 });

        if (MWWorld::Ptr ptr = worldModel.getPtr(formId); !ptr.isEmpty())
            return ptr;

        // The reference is real but its cell has never been visited. Scripts
        // routinely reach into cells the player is nowhere near -- the saloon
        // trigger enables two actors inside a building the player is standing
        // outside -- so load the cell's references (not its scene) and ask
        // again.
        ESM::RefId cell;
        if (const ESM4::Reference* reference = mStore.get<ESM4::Reference>().searchStatic(formId))
            cell = reference->mParent;
        else if (const ESM4::ActorCharacter* actor = mStore.get<ESM4::ActorCharacter>().searchStatic(formId))
            cell = actor->mParent;
        else if (const ESM4::ActorCreature* creature = mStore.get<ESM4::ActorCreature>().searchStatic(formId))
            cell = creature->mParent; // ACRE: Cheyenne, Rex, ...
        if (cell.empty())
        {
            Log(Debug::Warning) << "Fallout script: " << recordId << " is not a placed reference the store knows";
            return {};
        }

        MWWorld::CellStore* cellStore = nullptr;
        try
        {
            cellStore = &worldModel.getCell(cell, /*forceLoad=*/true);
        }
        catch (const std::exception& error)
        {
            Log(Debug::Warning) << "Fallout script could not load cell " << cell << " for " << recordId << ": "
                                << error.what();
            return {};
        }

        // Loading a cell's references does not put them in the registry that
        // getPtr reads, so a cell nobody has walked into answered "no such
        // reference" here every time. Find it in the cell itself and register
        // it, which also makes the next lookup of it cheap.
        MWWorld::Ptr found;
        cellStore->forEach([&](const MWWorld::Ptr& ptr) {
            if (ptr.getCellRef().getRefNum() != formId)
                return true;
            found = ptr;
            return false;
        });
        if (found.isEmpty())
        {
            Log(Debug::Warning) << "Fallout script: " << recordId << " is not in cell " << cell << " after loading it";
            return {};
        }
        worldModel.registerPtr(found);
        return found;
    }

    FalloutInstance* FalloutScripts::findInstance(const MWWorld::Ptr& ptr)
    {
        if (ptr.isEmpty())
            return nullptr;
        const auto found = mByReference.find(ptr.mRef);
        if (found != mByReference.end())
            return found->second;
        return nullptr;
    }

    FalloutInstance* FalloutScripts::findInstance(const ESM::RefId& recordId)
    {
        const auto found = mByRecord.find(recordId);
        if (found != mByRecord.end())
            return found->second;

        // Not instantiated yet: a script is reading another reference's
        // variables before that reference's cell has been walked into.
        const MWWorld::Ptr ptr = findReference(recordId);
        if (ptr.isEmpty())
            return nullptr;
        addReference(ptr);
        const auto created = mByRecord.find(recordId);
        return created == mByRecord.end() ? nullptr : created->second;
    }

    FalloutInstance* FalloutScripts::getQuestInstance(const ESM::RefId& questId)
    {
        const auto found = mQuests.find(questId);
        if (found != mQuests.end())
            return found->second;

        // Only a QUST has a quest instance. Without this check a reference's
        // editor id would get one too, and its variables would live in two
        // places at once.
        if (mStore.get<ESM4::Quest>().search(questId) == nullptr)
            return nullptr;

        const ESM::RefId scriptId = getScriptOf(questId);
        if (scriptId.empty())
            return nullptr;

        const Compiler::Locals* declarations = getDeclarations(scriptId);
        if (declarations == nullptr)
            return nullptr;

        FalloutInstance& instance = mInstances.emplace_back();
        instance.mScript = scriptId;
        instance.mQuest = questId;
        instance.mLocals.configure(*declarations);
        mQuests.emplace(questId, &instance);
        // Not in mActive: a quest script runs only while its quest runs, at
        // its quest's delay, which runQuestScripts decides.
        ++mStats.mQuests;
        return &instance;
    }

    void FalloutScripts::addCell(MWWorld::CellStore* cell)
    {
        if (cell == nullptr)
            return;
        cell->forEach([this](const MWWorld::Ptr& ptr) {
            addReference(ptr);
            if (FalloutInstance* instance = findInstance(ptr))
                if (std::find(mActive.begin(), mActive.end(), instance) == mActive.end())
                    mActive.push_back(instance);
            return true;
        });
    }

    void FalloutScripts::addReference(const MWWorld::Ptr& ptr)
    {
        if (ptr.isEmpty() || ptr.mRef->isDeleted() || mByReference.contains(ptr.mRef))
            return;

        const ESM::RefNum refNum = ptr.getCellRef().getRefNum();
        if (!refNum.isSet())
            return;
        const ESM::RefId recordId = ESM::RefId::formIdRefId(refNum);

        const ESM::RefId scriptId = getScriptOf(recordId);
        if (scriptId.empty())
            return;

        const Compiler::Locals* declarations = getDeclarations(scriptId);
        if (declarations == nullptr)
            return;

        FalloutInstance& instance = mInstances.emplace_back();
        instance.mScript = scriptId;
        instance.mTarget = ptr;
        instance.mLocals.configure(*declarations);
        mByReference.emplace(ptr.mRef, &instance);
        mByRecord.emplace(recordId, &instance);
        ++mStats.mInstances;

        const ESM4::Reference* reference = mStore.get<ESM4::Reference>().searchStatic(refNum);
        Log(Debug::Verbose) << "Fallout script instance: " << recordId << " runs " << scriptId
                            << (reference != nullptr && reference->mPrimitive ? " (trigger volume)" : "");
    }

    void FalloutScripts::refreshTarget(FalloutInstance& instance) const
    {
        if (instance.mTarget.isEmpty())
            return;
        const MWWorld::Ptr current
            = MWBase::Environment::get().getWorldModel()->getPtr(instance.mTarget.getCellRef().getRefNum());
        if (!current.isEmpty() && current.mRef == instance.mTarget.mRef)
            instance.mTarget = current;
    }

    void FalloutScripts::removeCell(const MWWorld::CellStore* cell)
    {
        for (FalloutInstance* instance : mActive)
            refreshTarget(*instance);

        // Instances outlive the cell being unloaded from the scene: a quest
        // script can still read the variables of a reference nobody is
        // standing next to, and dropping them would reset every DoOnce in the
        // game each time the player walked away. What stops is dispatch.
        mActive.erase(std::remove_if(mActive.begin(), mActive.end(),
                          [cell](const FalloutInstance* instance) {
                              return instance->mQuest.empty() && !instance->mTarget.isEmpty()
                                  && instance->mTarget.getCell() == cell;
                          }),
            mActive.end());
    }

    bool FalloutScripts::runBlock(FalloutInstance& instance, Compiler::FalloutBlockType type,
        const MWWorld::Ptr& actionRef, std::string_view parameter)
    {
        if (instance.mDeleted)
            return false;

        if (instance.mRunning)
        {
            // `Activate` written inside an OnActivate block means "now do the
            // default thing" in the game -- open the door, take the item --
            // not "run this block again". Default activation belongs to the
            // activation milestone; without this guard the first script in
            // Goodsprings that uses the idiom recurses until the stack ends,
            // which is exactly what it did.
            Log(Debug::Verbose) << "Fallout script " << instance.mScript << " re-entered "
                                << Compiler::getFalloutBlockTypeName(type) << "; not run again";
            return false;
        }

        const Program* program = getProgram(instance.mScript);
        if (program == nullptr || !program->mUsable)
            return false;

        struct RunningGuard
        {
            FalloutInstance& mInstance;
            explicit RunningGuard(FalloutInstance& instance)
                : mInstance(instance)
            {
                mInstance.mRunning = true;
            }
            ~RunningGuard() { mInstance.mRunning = false; }
        } guard(instance);

        bool ran = false;
        for (const Compiler::FalloutBlock& block : program->mScript.mBlocks)
        {
            if (block.mType != type)
                continue;
            // `begin SayToDone <topic>` only fires for that topic, and `begin
            // OnTriggerEnter player` only for the player.
            if (type == Compiler::FalloutBlockType::SayToDone)
            {
                if (!block.mParameter.empty() && !Misc::StringUtils::ciEqual(block.mParameter, parameter))
                    continue;
            }
            else if (type == Compiler::FalloutBlockType::MenuMode)
            {
                // `begin MenuMode 1001` only while the message menu is open.
                if (!mMenu || !FalloutMenuMode::blockRuns(block.mParameter, *mMenu))
                    continue;
            }
            else if (type == Compiler::FalloutBlockType::OnPackageStart
                || type == Compiler::FalloutBlockType::OnPackageDone
                || type == Compiler::FalloutBlockType::OnPackageChange
                || type == Compiler::FalloutBlockType::OnPackageEnd)
            {
                // `begin OnPackageStart VCG01DocMitchellTravelToExit` only
                // fires for that package.
                if (!block.mParameter.empty() && !Misc::StringUtils::ciEqual(block.mParameter, parameter))
                    continue;
            }
            else if (!parameter.empty() && !parameterMatchesPlayer(block.mParameter))
                continue;
            if (block.mProgram.mInstructions.empty())
                continue;

            FalloutInterpreterContext context(*this, instance, actionRef);
            try
            {
                mInterpreter.run(block.mProgram, context);
                ran = true;
                ++mStats.mBlocksRun;
            }
            catch (const std::exception& error)
            {
                Log(Debug::Error) << "Fallout script " << program->mScript.mName << " block "
                                  << Compiler::getFalloutBlockTypeName(block.mType)
                                  << " failed and will not run again: " << error.what();
                // One bad block stops that script rather than the frame.
                instance.mDeleted = true;
                return ran;
            }
        }
        return ran;
    }

    void FalloutScripts::onActivate(const MWWorld::Ptr& target, const MWWorld::Ptr& actor)
    {
        FalloutInstance* instance = findInstance(target);
        if (instance == nullptr)
        {
            addReference(target);
            instance = findInstance(target);
        }

        // The default action of an actor the player activates is to talk. A
        // script's OnActivate block takes the activation instead, unless it
        // calls Activate itself (the game's "now do the default thing"), which
        // arrives here while the block is still running.
        const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
        if (instance != nullptr && instance->mRunning)
        {
            if (mActivator == player && target.getClass().isActor())
                getDialogue().onPlayerActivate(target);
            return;
        }
        bool ran = false;
        if (instance != nullptr)
        {
            const MWWorld::Ptr previous = mActivator;
            mActivator = actor;
            ran = runBlock(*instance, Compiler::FalloutBlockType::OnActivate, actor);
            mActivator = previous;
        }
        if (!ran && actor == player && target != player && target.getClass().isActor())
            getDialogue().onPlayerActivate(target);
    }

    void FalloutScripts::update(float duration)
    {
        const auto frameStart = std::chrono::steady_clock::now();
        mFrameDuration = duration;

        // A run that does nothing should say what it was doing, so the census
        // lands in the log without anyone having to open the console.
        mSinceCensus += duration;
        if (mSinceCensus >= 15.f)
        {
            mSinceCensus = 0.f;
            logCensus();
        }

        if (!mQuestStates.isStarted())
        {
            startQuests();
            for (const QueuedSetStage& queued : mQueuedSetStages)
            {
                const bool found = mQuestStates.setStage(queued.mQuest, queued.mStage);
                Log(Debug::Info) << "fnvsetstage (queued at launch): " << queued.mLabel << " " << queued.mStage
                                 << (found ? "" : " (no such stage)") << " -> " << mQuestStates.describe(queued.mQuest);
            }
            mQueuedSetStages.clear();
        }

        // A box answered since the last update records its button before any
        // script runs, so the scripts of this frame can read it.
        getMessages().update(duration);
        // The player's input to an open chargen menu, or the next menu.
        getChargen().update();

        // On the frame a menu closes, scripts still see it: that is where a
        // `begin MenuMode 1001` block reads the button that closed the box
        // (GSChemistrySetScript, the VMS52 radios, ...).
        const std::optional<int> menu = mMenuMode.update(currentMenu(getChargen().getOpenMenuId()));
        if (menu != mMenu)
            Log(Debug::Verbose) << "Fallout scripts: "
                                << (menu ? "menu mode (menu " + std::to_string(*menu) + ")" : std::string("game mode"));
        mMenu = menu;

        // The game runs the scripts of the running quests first, then those
        // of the references in the loaded cells.
        runQuestScripts(duration);
        if (mDialogue != nullptr)
            mDialogue->update(duration);

        // A running block can create instances (Enable on a reference in an
        // unvisited cell), so the size
        // is taken first: this frame's work is what was active when it
        // started, and the rest waits for the next frame.
        const std::size_t count = mActive.size();
        for (std::size_t i = 0; i < count && i < mActive.size(); ++i)
            runInstance(*mActive[i], duration);

        // AI packages after the scripts, which may have asked for an
        // evaluation (EvaluatePackage is carried out on the next update).
        if (mPackages != nullptr)
            mPackages->update(duration);

        ++mStats.mFrames;
        mStats.mMicroseconds += static_cast<std::size_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - frameStart)
                .count());
    }

    void FalloutScripts::runInstance(FalloutInstance& instance, float /*duration*/)
    {
        if (instance.mDeleted)
            return;

        // Quest scripts are dispatched by runQuestScripts, never from here.
        if (!instance.mQuest.empty())
            return;

        if (instance.mTarget.isEmpty() || instance.mTarget.mRef->isDeleted())
            return;

        // A Ptr carries its cell, and a reference that moves -- MoveTo, or an
        // actor walking into the next exterior cell -- gets a new Ptr while
        // the instance keeps the old one. The registry holds the current one.
        refreshTarget(instance);

        if (!MWBase::Environment::get().getWorldScene()->isCellActive(*instance.mTarget.getCell()))
            return;

        // A disabled reference is not in the world, and neither are its
        // blocks. Without this the trigger volume of a reference the game has
        // not enabled yet still fires when the player walks through where it
        // would be -- and 1567 objects in the base game start disabled.
        if (!instance.mTarget.getRefData().isEnabled())
        {
            instance.mPlayerInside = false;
            return;
        }

        if (!instance.mLoaded)
        {
            instance.mLoaded = true;
            runBlock(instance, Compiler::FalloutBlockType::OnLoad);
        }

        if (mMenu)
        {
            // The world stands still under a menu: no trigger volume changes.
            runBlock(instance, Compiler::FalloutBlockType::MenuMode);
            return;
        }
        runBlock(instance, Compiler::FalloutBlockType::GameMode);
        updateTrigger(instance, MWBase::Environment::get().getWorld()->getPlayerPtr());
    }

    void FalloutScripts::queueConsoleSetStage(const ESM::RefId& quest, int stage, std::string label)
    {
        mQueuedSetStages.push_back({ quest, stage, std::move(label) });
    }

    void FalloutScripts::startQuests()
    {
        // The store's order is a hash map's; the game runs quests in load
        // order, which FormIds follow.
        std::vector<const ESM4::Quest*> quests;
        for (const ESM4::Quest& quest : mStore.get<ESM4::Quest>())
            quests.push_back(&quest);
        std::sort(quests.begin(), quests.end(),
            [](const ESM4::Quest* left, const ESM4::Quest* right) { return left->mId < right->mId; });

        mQuestStates.setResultScriptRunner(
            [this](const ESM4::Quest& quest, std::size_t stageIndex, std::size_t entryIndex,
                const ESM4::QuestLogEntry& entry) { runStageResultScript(quest, stageIndex, entryIndex, entry); });
        // The game tests a stage entry's conditions with the player as the
        // subject and no target.
        mQuestStates.setConditionEvaluator([this](const ESM4::Quest&, const std::vector<ESM4::Condition>& conditions) {
            const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
            return getConditions().evaluate(conditions, player, MWWorld::Ptr()).mValue;
        });
        mQuestStates.setNotifier([](QuestNotice notice, const ESM4::Quest& quest, std::string_view text) {
            // The HUD's corner notification, as the original announces them.
            std::string line;
            switch (notice)
            {
                case QuestNotice::QuestStarted:
                    line = "Quest: " + std::string(text);
                    break;
                case QuestNotice::QuestCompleted:
                    line = "Quest completed: " + std::string(text);
                    break;
                case QuestNotice::QuestFailed:
                    line = "Quest failed: " + std::string(text);
                    break;
                case QuestNotice::ObjectiveDisplayed:
                    line = "New objective: " + std::string(text);
                    break;
                case QuestNotice::ObjectiveCompleted:
                    line = "Objective completed: " + std::string(text);
                    break;
                case QuestNotice::LogEntryAdded:
                    return; // the journal is read, not announced
            }
            showFalloutNotification(line);
        });
        // A reputation change: the reputation's name over the line, with the
        // icon the game setting names.
        MWMechanics::FalloutFactions::get().setNotifier(
            [](const std::string& text, const std::string& icon) { showFalloutNotification(text, icon); });
        mQuestStates.start(quests);

        if (mNewGame)
        {
            // A new game starts at the date and hour the game's own calendar
            // globals give (FalloutNV.esm: 12:00, day 18 of month 9, 2281,
            // 5 days passed, time scale 30), not at the engine template's.
            mNewGame = false;
            std::ostringstream seeded;
            for (const char* name : { "GameYear", "GameMonth", "GameDay", "GameDaysPassed", "GameHour", "TimeScale" })
            {
                const ESM::RefId id = mStore.searchByEditorId(name);
                const ESM4::GlobalVariable* global
                    = id.empty() ? nullptr : mStore.get<ESM4::GlobalVariable>().search(id);
                if (global == nullptr)
                    continue;
                FalloutQueries::writeCalendarGlobal(name, global->mValue);
                seeded << ' ' << name << '=' << global->mValue;
            }
            Log(Debug::Info) << "Fallout calendar for a new game:" << seeded.str();
        }
    }

    std::string FalloutScripts::describe(const FalloutInstance& instance) const
    {
        if (!instance.mOrigin.empty())
            return instance.mOrigin;
        const ESM4::Script* script = mStore.get<ESM4::Script>().search(instance.mScript);
        std::string name = script != nullptr ? script->mEditorId : instance.mScript.toDebugString();
        if (!instance.mTarget.isEmpty() && instance.mQuest.empty())
            name += " on " + ESM::RefId::formIdRefId(instance.mTarget.getCellRef().getRefNum()).toDebugString();
        return name;
    }

    void FalloutScripts::runQuestScripts(float duration)
    {
        const auto start = std::chrono::steady_clock::now();
        mQuestStates.collectDueScripts(duration, mDueQuests);
        for (const ESM4::Quest* quest : mDueQuests)
        {
            const ESM::RefId id = ESM::RefId::formIdRefId(quest->mId);
            // An earlier quest's script this frame may have stopped this one.
            if (!mQuestStates.isRunning(id))
                continue;
            FalloutInstance* instance = getQuestInstance(id);
            if (instance != nullptr)
            {
                // GetSecondsPassed in the block answers the time since the
                // script last ran.
                mQuestSeconds = mQuestStates.getSecondsSinceScriptRan(id);
                const bool ran = mMenu ? runBlock(*instance, Compiler::FalloutBlockType::MenuMode)
                                       : runBlock(*instance, Compiler::FalloutBlockType::GameMode);
                if (ran)
                    ++mStats.mQuestScriptsRun;
                mQuestSeconds = 0.f;
            }
            // After the run, as the game does: a SetQuestDelay in the script
            // already sets the interval to the next run.
            mQuestStates.scriptRan(id);
        }
        mStats.mQuestMicroseconds += static_cast<std::size_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count());
    }

    void FalloutScripts::runStageResultScript(
        const ESM4::Quest& quest, std::size_t stageIndex, std::size_t entryIndex, const ESM4::QuestLogEntry& entry)
    {
        const auto key = std::make_tuple(quest.mId.toUint32(), stageIndex, entryIndex);
        auto found = mFragments.find(key);
        if (found == mFragments.end())
        {
            found = mFragments.emplace(key, Fragment{}).first;
            Fragment& fragment = found->second;
            const std::string name
                = quest.mEditorId + " stage " + std::to_string(quest.mStages[stageIndex].mIndex) + " result script";
            const Compiler::ContextOverride override(mErrorHandler, name);
            mErrorHandler.reset();
            try
            {
                fragment.mUsable = Compiler::compileFalloutFragment(
                                       entry.mScript.scriptSource, mErrorHandler, mContext, fragment.mFragment)
                    && mErrorHandler.isGood();
            }
            catch (const std::exception& error)
            {
                Log(Debug::Error) << "Fallout " << name << " threw while compiling: " << error.what();
                fragment.mUsable = false;
            }
            if (fragment.mUsable)
                ++mStats.mFragmentsCompiled;
            else
            {
                ++mStats.mFragmentsFailed;
                Log(Debug::Warning) << "Fallout " << name << " did not compile; it will not run";
            }
        }

        const Fragment& fragment = found->second;
        if (!fragment.mUsable || fragment.mFragment.mProgram.mInstructions.empty())
            return;

        // The game runs a stage's result script on the player, with no
        // variables of its own: `RewardXP 500` rewards the player, and quest
        // variables are named through the quest (`set VMQ01.bDone to 1`).
        FalloutInstance instance;
        instance.mOrigin = quest.mEditorId + " stage " + std::to_string(quest.mStages[stageIndex].mIndex) + " result";
        instance.mTarget = MWBase::Environment::get().getWorld()->getPlayerPtr();
        instance.mLocals.configure(fragment.mFragment.mLocals);
        FalloutInterpreterContext context(*this, instance);
        try
        {
            mInterpreter.run(fragment.mFragment.mProgram, context);
            ++mStats.mBlocksRun;
        }
        catch (const std::exception& error)
        {
            Log(Debug::Error) << "Fallout " << quest.mEditorId << " stage " << quest.mStages[stageIndex].mIndex
                              << " result script failed: " << error.what();
        }
    }

    void FalloutScripts::updateTrigger(FalloutInstance& instance, const MWWorld::Ptr& player)
    {
        if (instance.mDeleted || instance.mTarget.isEmpty() || player.isEmpty())
            return;

        const ESM4::Reference* reference
            = mStore.get<ESM4::Reference>().searchStatic(instance.mTarget.getCellRef().getRefNum());
        if (reference == nullptr || !reference->mPrimitive)
            return;

        // The game tests an actor's body against the volume, not a point at
        // its feet. The saloon's own exit trigger starts 2 units above the
        // ground and reaches 122 units up, so a feet-only test misses a
        // player standing squarely in it. Every trigger primitive in the base
        // game is turned about Z alone, so the volume's world Z range does not
        // depend on its rotation and the actor's vertical segment can be
        // sampled at the volume's own height.
        const MWWorld::RefData& refData = instance.mTarget.getRefData();
        const osg::Vec3f origin = refData.getPosition().asVec3();
        const osg::Vec3f feet = player.getRefData().getPosition().asVec3();
        const float height = MWBase::Environment::get().getWorld()->getHalfExtents(player).z() * 2.f;
        const osg::Vec3f point(feet.x(), feet.y(), std::clamp(origin.z(), feet.z(), feet.z() + height));

        const bool inside = ESM4::primitiveContains(
            *reference->mPrimitive, origin, Misc::Convert::makeOsgQuat(refData.getPosition()), point);
        if (inside == instance.mPlayerInside)
            return;

        instance.mPlayerInside = inside;
        Log(Debug::Verbose) << "Fallout trigger " << ESM::RefId::formIdRefId(instance.mTarget.getCellRef().getRefNum())
                            << ": player " << (inside ? "entered" : "left") << " at " << point.x() << ", " << point.y()
                            << ", " << point.z();
        runBlock(instance,
            inside ? Compiler::FalloutBlockType::OnTriggerEnter : Compiler::FalloutBlockType::OnTriggerLeave, player,
            "player");
    }

    float FalloutScripts::getGlobal(std::string_view name) const
    {
        // The calendar is the engine's clock, which the sky follows.
        if (const std::optional<float> calendar = FalloutQueries::readCalendarGlobal(name))
            return *calendar;
        const ESM::RefId id = mStore.searchByEditorId(name);
        if (id.empty())
            return 0.f;
        const auto found = mGlobals.find(id);
        if (found != mGlobals.end())
            return found->second;
        if (const ESM4::GlobalVariable* global = mStore.get<ESM4::GlobalVariable>().search(id))
            return global->mValue;
        return 0.f;
    }

    std::optional<float> FalloutScripts::getGlobal(const ESM::RefId& id) const
    {
        const auto found = mGlobals.find(id);
        if (found != mGlobals.end())
            return found->second;
        if (const ESM4::GlobalVariable* global = mStore.get<ESM4::GlobalVariable>().search(id))
            return global->mValue;
        return std::nullopt;
    }

    void FalloutScripts::setGlobal(std::string_view name, float value)
    {
        if (FalloutQueries::writeCalendarGlobal(name, value))
            return;
        const ESM::RefId id = mStore.searchByEditorId(name);
        if (id.empty())
            return;
        mGlobals[id] = value;
    }

    char FalloutScripts::getGlobalType(std::string_view name) const
    {
        const ESM::RefId id = mStore.searchByEditorId(name);
        if (id.empty())
            return ' ';
        const ESM4::GlobalVariable* global = mStore.get<ESM4::GlobalVariable>().search(id);
        if (global == nullptr)
            return ' ';
        switch (global->mType)
        {
            case 's':
                return 's';
            case 'l':
                return 'l';
            case 'f':
                return 'f';
            default:
                return 'f';
        }
    }

    void FalloutScripts::logCensus() const
    {
        if (mStats.mCompiled == 0 && mStats.mFailed == 0)
            return;

        Log(Debug::Info) << "Fallout scripts: " << mStats.mCompiled << " compiled, " << mStats.mFailed << " failed, "
                         << mStats.mInstances << " reference instances, " << mStats.mQuests << " quest instances, "
                         << mStats.mBlocksRun << " blocks run, " << mStats.mQuestScriptsRun << " quest script runs ("
                         << (mStats.mFrames == 0 ? 0 : mStats.mQuestMicroseconds / mStats.mFrames) << " us/frame), "
                         << mStats.mFragmentsCompiled << " result scripts compiled, "
                         << (mStats.mFrames == 0 ? 0 : mStats.mMicroseconds / mStats.mFrames) << " us/frame over "
                         << mStats.mFrames << " frames";
        if (mPackages != nullptr)
            mPackages->logStats();

        const auto& missing = mContext.getMissingFunctions();
        if (missing.empty())
            return;

        std::vector<std::pair<std::string, int>> ranked(missing.begin(), missing.end());
        std::sort(ranked.begin(), ranked.end(), [](const auto& left, const auto& right) {
            return left.second > right.second || (left.second == right.second && left.first < right.first);
        });

        std::ostringstream out;
        for (std::size_t i = 0; i < ranked.size() && i < 20; ++i)
            out << (i ? ", " : "") << ranked[i].first << ' ' << ranked[i].second;
        Log(Debug::Info) << "Fallout calls with no implementation (" << ranked.size()
                         << " distinct), most used: " << out.str();
    }
}
