#ifndef GAME_SCRIPT_FALLOUTINTERPRETERCONTEXT_H
#define GAME_SCRIPT_FALLOUTINTERPRETERCONTEXT_H

#include <string>
#include <string_view>
#include <vector>

#include <components/esm/refid.hpp>
#include <components/interpreter/context.hpp>

#include "../mwworld/ptr.hpp"

namespace MWScript
{
    class FalloutScripts;
    struct FalloutInstance;

    /// What one running FNV script block sees. Deliberately not
    /// MWScript::InterpreterContext: that one resolves names through the ESM3
    /// stores and Morrowind's per-reference locals, and an FNV script has
    /// neither. The Morrowind-only half of Interpreter::Context (PC rank,
    /// faction, race) answers empty here and says so once in the log.
    class FalloutInterpreterContext : public Interpreter::Context
    {
        FalloutScripts& mScripts;
        FalloutInstance& mInstance;
        /// Who set the block off: the player for OnTriggerEnter, the
        /// activating actor for OnActivate. Empty otherwise.
        MWWorld::Ptr mActionRef;

    public:
        FalloutInterpreterContext(FalloutScripts& scripts, FalloutInstance& instance, MWWorld::Ptr actionRef = {});

        FalloutScripts& getScripts() const { return mScripts; }
        FalloutInstance& getInstance() const { return mInstance; }
        const MWWorld::Ptr& getActionRef() const { return mActionRef; }

        /// The reference the script is running on, empty for a quest script.
        const MWWorld::Ptr& getTargetPtr() const;

        /// The reference an explicit call named, taken off the stack as the
        /// FormId the compiler put there. Empty when nothing loaded matches.
        MWWorld::Ptr getExplicitTarget(int formId) const;

        ESM::RefId getTarget() const override;

        int getLocalShort(int index) const override;
        int getLocalLong(int index) const override;
        float getLocalFloat(int index) const override;
        void setLocalShort(int index, int value) override;
        void setLocalLong(int index, int value) override;
        void setLocalFloat(int index, float value) override;

        void messageBox(std::string_view message, const std::vector<std::string>& buttons) override;
        void report(const std::string& message) override;

        int getGlobalShort(std::string_view name) const override;
        int getGlobalLong(std::string_view name) const override;
        float getGlobalFloat(std::string_view name) const override;
        void setGlobalShort(std::string_view name, int value) override;
        void setGlobalLong(std::string_view name, int value) override;
        void setGlobalFloat(std::string_view name, float value) override;
        std::vector<std::string> getGlobals() const override;
        char getGlobalType(std::string_view name) const override;

        std::string getActionBinding(std::string_view action) const override;
        std::string_view getActorName() const override;
        std::string_view getNPCRace() const override;
        std::string_view getNPCClass() const override;
        std::string_view getNPCFaction() const override;
        std::string_view getNPCRank() const override;
        std::string_view getPCName() const override;
        std::string_view getPCRace() const override;
        std::string_view getPCClass() const override;
        std::string_view getPCRank() const override;
        std::string_view getPCNextRank() const override;
        int getPCBounty() const override;
        std::string_view getCurrentCellName() const override;

        int getMemberShort(ESM::RefId id, std::string_view name, bool global) const override;
        int getMemberLong(ESM::RefId id, std::string_view name, bool global) const override;
        float getMemberFloat(ESM::RefId id, std::string_view name, bool global) const override;
        void setMemberShort(ESM::RefId id, std::string_view name, int value, bool global) override;
        void setMemberLong(ESM::RefId id, std::string_view name, int value, bool global) override;
        void setMemberFloat(ESM::RefId id, std::string_view name, float value, bool global) override;
    };
}

#endif
