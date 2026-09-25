#include "falloutinterpretercontext.hpp"

#include <components/compiler/locals.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm/formid.hpp>
#include <components/misc/strings/algorithm.hpp>

#include <set>

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"

#include "../mwworld/cell.hpp"
#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"

#include "falloutscripts.hpp"

namespace MWScript
{
    namespace
    {
        // Interpreter::Context is Morrowind's shape: two thirds of it asks
        // about the PC's rank, faction, race and class, none of which FNV
        // stores the way Morrowind does. Answering empty is right for now;
        // answering silently is not, so each unimplemented question names
        // itself once.
        std::string_view unavailable(const char* what)
        {
            static std::set<std::string> reported;
            if (reported.insert(what).second)
                Log(Debug::Warning) << "Fallout script asked for " << what << ", which this engine does not track yet";
            return {};
        }
    }

    FalloutInterpreterContext::FalloutInterpreterContext(
        FalloutScripts& scripts, FalloutInstance& instance, MWWorld::Ptr actionRef)
        : mScripts(scripts)
        , mInstance(instance)
        , mActionRef(std::move(actionRef))
    {
    }

    const MWWorld::Ptr& FalloutInterpreterContext::getTargetPtr() const
    {
        return mInstance.mTarget;
    }

    MWWorld::Ptr FalloutInterpreterContext::getExplicitTarget(int formId) const
    {
        if (formId == 0)
            return {};
        return mScripts.findReference(
            ESM::RefId::formIdRefId(ESM::FormId::fromUint32(static_cast<std::uint32_t>(formId))));
    }

    ESM::RefId FalloutInterpreterContext::getTarget() const
    {
        if (!mInstance.mQuest.empty())
            return mInstance.mQuest;
        return mScripts.getScriptIdOf(mInstance.mTarget);
    }

    int FalloutInterpreterContext::getLocalShort(int index) const
    {
        if (index < 0 || static_cast<std::size_t>(index) >= mInstance.mLocals.mShorts.size())
            return 0;
        return mInstance.mLocals.mShorts[index];
    }

    int FalloutInterpreterContext::getLocalLong(int index) const
    {
        if (index < 0 || static_cast<std::size_t>(index) >= mInstance.mLocals.mLongs.size())
            return 0;
        return mInstance.mLocals.mLongs[index];
    }

    float FalloutInterpreterContext::getLocalFloat(int index) const
    {
        if (index < 0 || static_cast<std::size_t>(index) >= mInstance.mLocals.mFloats.size())
            return 0.f;
        return mInstance.mLocals.mFloats[index];
    }

    void FalloutInterpreterContext::setLocalShort(int index, int value)
    {
        if (index >= 0 && static_cast<std::size_t>(index) < mInstance.mLocals.mShorts.size())
            mInstance.mLocals.mShorts[index] = static_cast<Interpreter::Type_Short>(value);
    }

    void FalloutInterpreterContext::setLocalLong(int index, int value)
    {
        if (index >= 0 && static_cast<std::size_t>(index) < mInstance.mLocals.mLongs.size())
            mInstance.mLocals.mLongs[index] = value;
    }

    void FalloutInterpreterContext::setLocalFloat(int index, float value)
    {
        if (index >= 0 && static_cast<std::size_t>(index) < mInstance.mLocals.mFloats.size())
            mInstance.mLocals.mFloats[index] = value;
    }

    void FalloutInterpreterContext::messageBox(std::string_view message, const std::vector<std::string>& buttons)
    {
        // ShowMessage is named by 787 of the base game's scripts and needs the
        // FNV HUD, which does not exist yet. The text goes to the log so a
        // scripted beat that fires is visible even with nothing on screen.
        Log(Debug::Info) << "Fallout script message: " << message;
    }

    void FalloutInterpreterContext::report(const std::string& message)
    {
        Log(Debug::Info) << "Fallout script: " << message;
    }

    int FalloutInterpreterContext::getGlobalShort(std::string_view name) const
    {
        return static_cast<int>(mScripts.getGlobal(name));
    }

    int FalloutInterpreterContext::getGlobalLong(std::string_view name) const
    {
        return static_cast<int>(mScripts.getGlobal(name));
    }

    float FalloutInterpreterContext::getGlobalFloat(std::string_view name) const
    {
        return mScripts.getGlobal(name);
    }

    void FalloutInterpreterContext::setGlobalShort(std::string_view name, int value)
    {
        mScripts.setGlobal(name, static_cast<float>(value));
    }

    void FalloutInterpreterContext::setGlobalLong(std::string_view name, int value)
    {
        mScripts.setGlobal(name, static_cast<float>(value));
    }

    void FalloutInterpreterContext::setGlobalFloat(std::string_view name, float value)
    {
        mScripts.setGlobal(name, value);
    }

    std::vector<std::string> FalloutInterpreterContext::getGlobals() const
    {
        return {};
    }

    char FalloutInterpreterContext::getGlobalType(std::string_view name) const
    {
        return mScripts.getGlobalType(name);
    }

    std::string FalloutInterpreterContext::getActionBinding(std::string_view action) const
    {
        return {};
    }

    std::string_view FalloutInterpreterContext::getActorName() const
    {
        if (mInstance.mTarget.isEmpty())
            return {};
        return mInstance.mTarget.getClass().getName(mInstance.mTarget);
    }

    std::string_view FalloutInterpreterContext::getNPCRace() const
    {
        return unavailable("an NPC's race");
    }

    std::string_view FalloutInterpreterContext::getNPCClass() const
    {
        return unavailable("an NPC's class");
    }

    std::string_view FalloutInterpreterContext::getNPCFaction() const
    {
        return unavailable("an NPC's faction");
    }

    std::string_view FalloutInterpreterContext::getNPCRank() const
    {
        return unavailable("an NPC's rank");
    }

    std::string_view FalloutInterpreterContext::getPCName() const
    {
        return unavailable("the player's name");
    }

    std::string_view FalloutInterpreterContext::getPCRace() const
    {
        return unavailable("the player's race");
    }

    std::string_view FalloutInterpreterContext::getPCClass() const
    {
        return unavailable("the player's class");
    }

    std::string_view FalloutInterpreterContext::getPCRank() const
    {
        return unavailable("the player's rank");
    }

    std::string_view FalloutInterpreterContext::getPCNextRank() const
    {
        return unavailable("the player's next rank");
    }

    int FalloutInterpreterContext::getPCBounty() const
    {
        unavailable("the player's bounty");
        return 0;
    }

    std::string_view FalloutInterpreterContext::getCurrentCellName() const
    {
        if (mInstance.mTarget.isEmpty())
            return {};
        return mInstance.mTarget.getCell()->getCell()->getNameId();
    }

    namespace
    {
        // A member access names the other script's record by editor id; which
        // instance holds the values depends on what that record is, not on the
        // compiler's global flag, so the flag is not consulted.
        FalloutInstance* resolveMember(FalloutScripts& scripts, ESM::RefId id)
        {
            const ESM::RefId record = scripts.resolveName(id.getRefIdString());
            if (record.empty())
                return nullptr;
            if (FalloutInstance* quest = scripts.getQuestInstance(record))
                return quest;
            return scripts.findInstance(record);
        }

        double readMember(FalloutScripts& scripts, ESM::RefId id, std::string_view name)
        {
            FalloutInstance* instance = resolveMember(scripts, id);
            if (instance == nullptr)
                return 0.0;
            const Compiler::Locals* declarations = scripts.getDeclarations(instance->mScript);
            if (declarations == nullptr)
                return 0.0;
            return instance->mLocals.get(*declarations, name);
        }

        void writeMember(FalloutScripts& scripts, ESM::RefId id, std::string_view name, double value)
        {
            FalloutInstance* instance = resolveMember(scripts, id);
            if (instance == nullptr)
                return;
            const Compiler::Locals* declarations = scripts.getDeclarations(instance->mScript);
            if (declarations == nullptr)
                return;
            instance->mLocals.set(*declarations, name, value);
        }
    }

    int FalloutInterpreterContext::getMemberShort(ESM::RefId id, std::string_view name, bool global) const
    {
        return static_cast<int>(readMember(mScripts, id, name));
    }

    int FalloutInterpreterContext::getMemberLong(ESM::RefId id, std::string_view name, bool global) const
    {
        return static_cast<int>(readMember(mScripts, id, name));
    }

    float FalloutInterpreterContext::getMemberFloat(ESM::RefId id, std::string_view name, bool global) const
    {
        return static_cast<float>(readMember(mScripts, id, name));
    }

    void FalloutInterpreterContext::setMemberShort(ESM::RefId id, std::string_view name, int value, bool global)
    {
        writeMember(mScripts, id, name, value);
    }

    void FalloutInterpreterContext::setMemberLong(ESM::RefId id, std::string_view name, int value, bool global)
    {
        writeMember(mScripts, id, name, value);
    }

    void FalloutInterpreterContext::setMemberFloat(ESM::RefId id, std::string_view name, float value, bool global)
    {
        writeMember(mScripts, id, name, value);
    }
}
