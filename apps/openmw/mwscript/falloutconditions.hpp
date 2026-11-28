#ifndef GAME_SCRIPT_FALLOUTCONDITIONS_H
#define GAME_SCRIPT_FALLOUTCONDITIONS_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <components/esm4/condition.hpp>

#include "../mwworld/ptr.hpp"

namespace MWScript
{
    class FalloutScripts;

    /// Who answers a condition function in this engine.
    enum class ConditionAnswerer : std::uint8_t
    {
        /// Implemented here.
        Engine,
        /// Quest state: wired to the quests runtime at integration
        /// (falloutconditionsintegration.cpp).
        Quests,
        /// Actor values and level: wired to the actor values runtime at
        /// integration (falloutconditionsintegration.cpp).
        ActorValues,
        /// The notes the player knows (falloutconditionsmessages.cpp).
        Messages,
        /// Factions, reputation and crime: MWMechanics::FalloutFactions
        /// (falloutconditionsfactions.cpp).
        Factions,
        /// What actors and containers carry and wear (falloutconditionsinventory.cpp).
        Inventory,
        /// Topics and INFOs: the dialogue runtime
        /// (falloutconditionsdialogue.cpp).
        Dialogue,
        /// Perks and tag skills: MWMechanics::FalloutPerks
        /// (falloutconditionsperks.cpp).
        Perks,
        /// World and actor commands: controls, destroyed and open state,
        /// actor flags, last idle (falloutconditionscommands.cpp).
        Commands,
        /// AI packages and furniture use (falloutconditionspackages.cpp).
        Packages,
        /// The engine has nothing to answer it with yet.
        Nobody,
    };

    ConditionAnswerer getConditionAnswerer(std::uint16_t function);
    std::string_view toString(ConditionAnswerer answerer);

    /// Evaluates FNV condition lists (CTDA) against references in the world,
    /// with the game's combination rules (ESM4::combineConditions) and its
    /// per-item rules (ESM4::evaluateConditionItem).
    class FalloutConditions final : public ESM4::ConditionWorld<MWWorld::Ptr>
    {
    public:
        struct ItemReport
        {
            const ESM4::Condition* mCondition = nullptr;
            ESM4::ConditionItemTrace mTrace;
            ESM4::ConditionItemResult mResult;
            /// False when the list was settled before this item was reached,
            /// or an OR group it belongs to was already true.
            bool mEvaluated = false;
        };

        struct Stats
        {
            std::size_t mLists = 0;
            std::size_t mItems = 0;
            std::size_t mNanoseconds = 0;
        };

        explicit FalloutConditions(FalloutScripts& scripts);

        /// Are \a conditions true of \a subject (the one asked about: the
        /// speaker of an INFO, the actor choosing an idle or a package), with
        /// \a target as the other party (the player in dialogue)?
        ESM4::ConditionListResult evaluate(std::span<const ESM4::Condition> conditions, const MWWorld::Ptr& subject,
            const MWWorld::Ptr& target, std::vector<ItemReport>* report = nullptr);

        MWWorld::Ptr getCombatTarget(const MWWorld::Ptr& actor) override;
        MWWorld::Ptr getLinkedReference(const MWWorld::Ptr& ref) override;
        MWWorld::Ptr getReference(const ESM::FormId& id) override;
        std::optional<float> getGlobal(const ESM::FormId& id) override;
        std::optional<double> call(
            const ESM4::Condition& condition, const MWWorld::Ptr& runOn, const MWWorld::Ptr& defaultParam) override;

        /// Count a function call the engine could not answer, and log it
        /// the first time for each function and reason.
        void reportUnanswered(std::uint16_t function, std::string_view why);

        /// How often each function could not be answered, this session.
        const std::map<std::uint16_t, std::size_t>& getUnanswered() const { return mUnanswered; }
        const Stats& getStats() const { return mStats; }
        void logStats() const;

        FalloutScripts& getScripts() { return mScripts; }

    private:
        FalloutScripts& mScripts;
        std::map<std::uint16_t, std::size_t> mUnanswered;
        std::set<std::pair<std::uint16_t, std::string>> mLogged;
        Stats mStats;
    };
}

#endif
