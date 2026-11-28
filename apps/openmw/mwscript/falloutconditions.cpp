#include "falloutconditions.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>

#include <components/debug/debuglog.hpp>
#include <components/esm/refid.hpp>
#include <components/esm3/loadnpc.hpp>
#include <components/esm4/loadcont.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loadflst.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadrace.hpp>
#include <components/esm4/loadscpt.hpp>
#include <components/esm4/loadtact.hpp>
#include <components/falloutfaction/factions.hpp>
#include <components/misc/rng.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwclass/esm4npc.hpp"

#include "../mwmechanics/aisequence.hpp"
#include "../mwmechanics/creaturestats.hpp"

#include "../mwworld/cell.hpp"
#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"

#include "falloutconditionschargen.hpp"
#include "falloutconditionscommands.hpp"
#include "falloutconditionsdialogue.hpp"
#include "falloutconditionsfactions.hpp"
#include "falloutconditionsintegration.hpp"
#include "falloutconditionsinventory.hpp"
#include "falloutconditionsmessages.hpp"
#include "falloutconditionspackages.hpp"
#include "falloutconditionsperks.hpp"
#include "falloutqueries.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace
    {
        /// PlayerRef, 0x14: one of the forms below 0x800 the game's
        /// executable defines rather than any file, so no store holds it.
        bool isPlayerRefId(const ESM::FormId& id)
        {
            constexpr std::uint32_t playerRef = 0x14;
            return id.mIndex == playerRef;
        }

        MWWorld::Ptr findPlacedReference(FalloutScripts& scripts, const ESM::FormId& id)
        {
            if (isPlayerRefId(id))
                return MWBase::Environment::get().getWorld()->getPlayerPtr();
            return scripts.findReference(ESM::RefId::formIdRefId(id));
        }

        struct Call
        {
            FalloutConditions& mSelf;
            const ESM4::Condition& mCondition;
            const MWWorld::Ptr& mRunOn;
            const MWWorld::Ptr& mDefaultParam;

            FalloutScripts& scripts() const { return mSelf.getScripts(); }
            const MWWorld::ESMStore& store() const { return scripts().getStore(); }
            int intParam(std::size_t i) const { return mCondition.getInt(i); }

            /// A record parameter as the engine's id; empty when the record
            /// left it empty.
            ESM::RefId form(std::size_t i) const
            {
                if (!mCondition.mForms[i].isSet())
                    return {};
                return ESM::RefId::formIdRefId(mCondition.mForms[i]);
            }

            /// A reference parameter, or the other party standing in for an
            /// empty one.
            MWWorld::Ptr reference(std::size_t i) const
            {
                if (mCondition.mForms[i].isSet())
                    return findPlacedReference(scripts(), mCondition.mForms[i]);
                return i == 0 ? mDefaultParam : MWWorld::Ptr();
            }

            std::optional<double> unanswered(std::string_view why) const
            {
                mSelf.reportUnanswered(mCondition.mFunction, why);
                return std::nullopt;
            }
        };

        using Function = std::optional<double> (*)(const Call& call);

        struct Entry
        {
            std::uint16_t mIndex;
            ConditionAnswerer mAnswerer;
            /// Without a reference to run on, the item is false (the
            /// original's rule for functions that need one).
            bool mNeedsReference;
            Function mFunction;
        };

        double boolean(bool value)
        {
            return value ? 1.0 : 0.0;
        }

        bool isPlayer(const MWWorld::Ptr& ptr)
        {
            return !ptr.isEmpty() && ptr == MWBase::Environment::get().getWorld()->getPlayerPtr();
        }

        /// The FNV NPC_ record the game's player is: the engine's player is
        /// a Morrowind-shaped NPC, so the record is looked up by the name the
        /// game files give it.
        const ESM4::Npc* playerRecord(const Call& call)
        {
            return call.store().get<ESM4::Npc>().search(call.scripts().resolveName("player"));
        }

        /// The base record a reference was placed from.
        ESM::RefId baseOf(const Call& call, const MWWorld::Ptr& ptr)
        {
            if (isPlayer(ptr))
                return call.scripts().resolveName("player");
            return ptr.getCellRef().getRefId();
        }

        bool isEsm4Npc(const MWWorld::Ptr& ptr)
        {
            return ptr.getType() == ESM4::Npc::sRecordId;
        }

        bool isEsm4Creature(const MWWorld::Ptr& ptr)
        {
            return ptr.getType() == ESM4::Creature::sRecordId;
        }

        /// The NPC record whose traits (race, sex, class, voice) apply.
        const ESM4::Npc* traitsOf(const Call& call, const MWWorld::Ptr& ptr)
        {
            if (isPlayer(ptr))
                return playerRecord(call);
            if (isEsm4Npc(ptr))
                return MWClass::ESM4Npc::getTraitsRecord(ptr);
            return nullptr;
        }

        /// A script local by its SLSD index, which is what the conditions
        /// store in place of a name.
        std::optional<double> scriptLocal(const Call& call, const FalloutInstance& instance, int index)
        {
            const ESM4::Script* script = call.store().get<ESM4::Script>().search(instance.mScript);
            const Compiler::Locals* declarations = call.scripts().getDeclarations(instance.mScript);
            if (script == nullptr || declarations == nullptr)
                return 0.0;
            for (const ESM4::ScriptLocalVariableData& local : script->mScript.localVarData)
                if (static_cast<int>(local.index) == index)
                    return instance.mLocals.get(*declarations, local.variableName);
            return 0.0;
        }

        // GetScriptVariable and GetQuestVariable share one body in the
        // original: the record names a reference or a quest, and a record
        // without script locals answers 0.
        std::optional<double> variableOf(const Call& call)
        {
            const ESM::RefId record = call.form(0);
            if (record.empty())
                return 0.0;
            FalloutInstance* instance = call.scripts().getQuestInstance(record);
            if (instance == nullptr)
                instance = call.scripts().findInstance(record);
            if (instance == nullptr)
                return 0.0;
            return scriptLocal(call, *instance, call.intParam(1));
        }

        const MWWorld::Cell* cellOf(const MWWorld::Ptr& ptr)
        {
            if (ptr.isEmpty() || ptr.getCell() == nullptr)
                return nullptr;
            return ptr.getCell()->getCell();
        }

        std::optional<double> fnGetDistance(const Call& call)
        {
            // Without the other reference the original leaves the value at 0.
            const MWWorld::Ptr other = call.reference(0);
            if (other.isEmpty())
                return 0.0;
            return (call.mRunOn.getRefData().getPosition().asVec3() - other.getRefData().getPosition().asVec3())
                .length();
        }

        std::optional<double> fnGetLocked(const Call& call)
        {
            return boolean(call.mRunOn.getCellRef().isLocked());
        }

        std::optional<double> fnGetPos(const Call& call)
        {
            const osg::Vec3f position = call.mRunOn.getRefData().getPosition().asVec3();
            switch (call.intParam(0))
            {
                case 'X':
                    return position.x();
                case 'Y':
                    return position.y();
                case 'Z':
                    return position.z();
            }
            return 0.0;
        }

        std::optional<double> fnGetCurrentTime(const Call&)
        {
            return FalloutQueries::getCurrentTime();
        }

        std::optional<double> fnGetDayOfWeek(const Call&)
        {
            return FalloutQueries::getDayOfWeek();
        }

        std::optional<double> fnGetScale(const Call& call)
        {
            return call.mRunOn.getCellRef().getScale();
        }

        std::optional<double> fnGetInSameCell(const Call& call)
        {
            return boolean(FalloutQueries::isInSameCell(call.mRunOn, call.reference(0)));
        }

        std::optional<double> fnGetDisabled(const Call& call)
        {
            return boolean(!call.mRunOn.getRefData().isEnabled());
        }

        std::optional<double> fnGetDead(const Call& call)
        {
            if (!call.mRunOn.getClass().isActor())
                return 0.0;
            return boolean(call.mRunOn.getClass().getCreatureStats(call.mRunOn).isDead());
        }

        std::optional<double> fnGetScriptVariable(const Call& call)
        {
            return variableOf(call);
        }

        std::optional<double> fnGetIsCreature(const Call& call)
        {
            return boolean(isEsm4Creature(call.mRunOn));
        }

        std::optional<double> fnGetInCell(const Call& call)
        {
            const MWWorld::Cell* cell = cellOf(call.mRunOn);
            const ESM::RefId wanted = call.form(0);
            return boolean(cell != nullptr && !wanted.empty() && cell->getId() == wanted);
        }

        std::optional<double> fnGetIsClass(const Call& call)
        {
            if (isPlayer(call.mRunOn))
                return call.unanswered("the player has no FNV class");
            const ESM4::Npc* traits = traitsOf(call, call.mRunOn);
            return boolean(traits != nullptr && ESM::RefId::formIdRefId(traits->mClass) == call.form(0));
        }

        std::optional<double> fnGetIsRace(const Call& call)
        {
            if (isPlayer(call.mRunOn))
            {
                // The race the player chose (falloutconditionschargen.hpp).
                const ESM::RefId race = ConditionChargen::getPlayerRace();
                if (race.empty())
                    return call.unanswered("the player has no FNV race");
                return boolean(race == call.form(0));
            }
            const ESM4::Npc* traits = traitsOf(call, call.mRunOn);
            return boolean(traits != nullptr && ESM::RefId::formIdRefId(traits->mRace) == call.form(0));
        }

        /// 0 male, 1 female; nullopt for something without a sex.
        std::optional<int> sexOf(const MWWorld::Ptr& ptr)
        {
            // The sex the player chose (falloutconditionschargen.hpp), not
            // that of the engine's stand-in player record.
            if (isPlayer(ptr))
                return ConditionChargen::getPlayerSex();
            if (isEsm4Npc(ptr))
                return MWClass::ESM4Npc::isFemale(ptr) ? 1 : 0;
            return std::nullopt;
        }

        std::optional<double> fnGetIsSex(const Call& call)
        {
            // Only an NPC has a sex; a creature answers 0 whatever is asked.
            const std::optional<int> sex = sexOf(call.mRunOn);
            return boolean(sex && *sex == call.intParam(0));
        }

        std::optional<double> fnGetPCIsSex(const Call& call)
        {
            const std::optional<int> sex = sexOf(MWBase::Environment::get().getWorld()->getPlayerPtr());
            return boolean(sex && *sex == call.intParam(0));
        }

        // Factions and reputation: falloutconditionsfactions.cpp.
        namespace CF = ConditionFactions;

        std::optional<double> fnGetInFaction(const Call& call)
        {
            return CF::getInFaction(call.mRunOn, call.form(0));
        }

        std::optional<double> fnGetFactionRank(const Call& call)
        {
            return CF::getFactionRank(call.mRunOn, call.form(0));
        }

        std::optional<double> fnSameFaction(const Call& call)
        {
            return CF::sameFaction(call.mRunOn, call.reference(0));
        }

        std::optional<double> fnGetFactionRankDifference(const Call& call)
        {
            return CF::getFactionRankDifference(call.mRunOn, call.form(0), call.reference(1));
        }

        std::optional<double> fnGetPCInFaction(const Call& call)
        {
            return CF::getPCInFaction(call.form(0));
        }

        std::optional<double> fnSameFactionAsPC(const Call& call)
        {
            return CF::sameFactionAsPC(call.mRunOn);
        }

        template <std::uint32_t flag>
        std::optional<double> fnGetPlayerFlag(const Call& call)
        {
            return CF::getPlayerFlag(call.form(0), flag);
        }

        std::optional<double> fnGetFactionCombatReaction(const Call& call)
        {
            return CF::getFactionCombatReaction(call.form(0), call.form(1));
        }

        std::optional<double> fnGetFactionRelation(const Call& call)
        {
            return CF::getFactionRelation(call.mRunOn, call.reference(0));
        }

        std::optional<double> fnGetActorFactionPlayerEnemy(const Call& call)
        {
            return CF::getActorFactionPlayerEnemy(call.mRunOn);
        }

        template <bool major>
        std::optional<double> fnGetCrimeCount(const Call& call)
        {
            return CF::getCrimeCount(call.mRunOn, major);
        }

        std::optional<double> fnGetReputation(const Call& call)
        {
            return CF::getReputation(call.form(0), call.intParam(1));
        }

        std::optional<double> fnGetReputationPct(const Call& call)
        {
            return CF::getReputationPct(call.form(0), call.intParam(1));
        }

        std::optional<double> fnGetReputationThreshold(const Call& call)
        {
            return CF::getReputationThreshold(call.form(0), call.intParam(1));
        }

        std::optional<double> fnGetIsId(const Call& call)
        {
            const ESM::RefId wanted = call.form(0);
            return boolean(!wanted.empty() && baseOf(call, call.mRunOn) == wanted);
        }

        std::optional<double> fnGetGlobalValue(const Call& call)
        {
            // Not a global: the original answers -1.
            return call.scripts().getGlobal(call.form(0)).value_or(-1.f);
        }

        std::optional<double> fnGetRandomPercent(const Call&)
        {
            return Misc::Rng::rollDice(100);
        }

        std::optional<double> fnGetQuestVariable(const Call& call)
        {
            return variableOf(call);
        }

        std::optional<double> fnGetIsReference(const Call& call)
        {
            if (call.mCondition.mForms[0].isSet() && isPlayerRefId(call.mCondition.mForms[0]))
                return boolean(isPlayer(call.mRunOn));
            if (call.mCondition.mForms[0].isSet())
                return boolean(call.scripts().isReferenceTo(call.mRunOn, call.form(0)));
            return boolean(!call.mDefaultParam.isEmpty() && call.mDefaultParam == call.mRunOn);
        }

        std::optional<double> fnIsSneaking(const Call& call)
        {
            if (!call.mRunOn.getClass().isActor())
                return 0.0;
            return boolean(call.mRunOn.getClass()
                               .getCreatureStats(call.mRunOn)
                               .getStance(MWMechanics::CreatureStats::Stance_Sneak));
        }

        std::optional<double> fnIsRunning(const Call& call)
        {
            if (!call.mRunOn.getClass().isActor())
                return 0.0;
            return boolean(
                call.mRunOn.getClass().getCreatureStats(call.mRunOn).getStance(MWMechanics::CreatureStats::Stance_Run));
        }

        std::optional<double> fnIsInCombat(const Call& call)
        {
            // The player has no AI sequence to ask: whether anyone fights it.
            return boolean(FalloutQueries::isInCombat(call.mRunOn));
        }

        std::optional<double> fnIsInInterior(const Call& call)
        {
            return boolean(FalloutQueries::isInInterior(call.mRunOn));
        }

        // The engine is the PC game, and has no Hardcore mode: these four
        // are facts about it, not guesses.
        std::optional<double> fnFalse(const Call&)
        {
            return 0.0;
        }

        std::optional<double> fnTrue(const Call&)
        {
            return 1.0;
        }

        std::optional<double> fnGetInWorldspace(const Call& call)
        {
            return boolean(FalloutQueries::isInWorldspace(call.mRunOn, call.form(0)));
        }

        std::optional<double> fnIsActor(const Call& call)
        {
            return boolean(call.mRunOn.getClass().isActor());
        }

        std::optional<double> fnIsEssential(const Call& call)
        {
            if (isEsm4Npc(call.mRunOn))
            {
                const ESM4::Npc* base = MWClass::ESM4Npc::getBaseDataRecord(call.mRunOn);
                return boolean(base != nullptr && (base->mBaseConfig.fo3.flags & ESM4::Npc::FO3_Essential));
            }
            if (isEsm4Creature(call.mRunOn))
                return boolean(
                    call.mRunOn.get<ESM4::Creature>()->mBase->mBaseConfig.fo3.flags & ESM4::Creature::FO3_Essential);
            return 0.0;
        }

        std::optional<double> fnIsChild(const Call& call)
        {
            // FO3/FNV race DATA flag 0x04 is Child.
            constexpr std::uint32_t childFlag = 0x04;
            const ESM4::Npc* traits = traitsOf(call, call.mRunOn);
            if (traits == nullptr)
                return 0.0;
            const ESM4::Race* race = call.store().get<ESM4::Race>().search(traits->mRace);
            return boolean(race != nullptr && (race->mRaceFlags & childFlag));
        }

        std::optional<double> fnIsInList(const Call& call)
        {
            const ESM4::FormIdList* list = call.store().get<ESM4::FormIdList>().search(call.form(0));
            if (list == nullptr)
                return 0.0;
            const ESM::RefId base = baseOf(call, call.mRunOn);
            for (const ESM::FormId& entry : list->mObjects)
                if (ESM::RefId::formIdRefId(entry) == base)
                    return 1.0;
            return 0.0;
        }

        std::optional<double> fnIsPC1stPerson(const Call&)
        {
            return boolean(MWBase::Environment::get().getWorld()->isFirstPerson());
        }

        std::optional<double> fnGetIsVoiceType(const Call& call)
        {
            ESM::FormId voice;
            if (const ESM4::Npc* traits = traitsOf(call, call.mRunOn))
                voice = traits->mVoiceType;
            else if (isEsm4Creature(call.mRunOn))
                voice = call.mRunOn.get<ESM4::Creature>()->mBase->mVoiceType;
            else if (call.mRunOn.getType() == ESM4::TalkingActivator::sRecordId)
                voice = call.mRunOn.get<ESM4::TalkingActivator>()->mBase->mVoiceType;
            return boolean(voice.isSet() && ESM::RefId::formIdRefId(voice) == call.form(0));
        }

        // --- answered by the inventories (falloutconditionsinventory.cpp) ---

        std::optional<double> fnGetItemCount(const Call& call)
        {
            return ConditionInventory::getItemCount(call.mRunOn, call.form(0));
        }

        std::optional<double> fnGetWeaponAnimType(const Call& call)
        {
            return ConditionInventory::getWeaponAnimType(call.mRunOn);
        }

        std::optional<double> fnGetWeaponHealthPerc(const Call& call)
        {
            return ConditionInventory::getWeaponHealthPerc(call.mRunOn);
        }

        std::optional<double> fnGetEquipped(const Call& call)
        {
            return ConditionInventory::getEquipped(call.mRunOn, call.form(0));
        }

        std::optional<double> fnGetDeadCount(const Call& call)
        {
            // Deaths are counted by base record as actors die in this engine.
            const ESM::RefId base = call.form(0);
            if (base.empty())
                return 0.0;
            return MWBase::Environment::get().getMechanicsManager()->countDeaths(base);
        }

        std::optional<double> fnGetLockLevel(const Call& call)
        {
            return call.mRunOn.getCellRef().getLockLevel();
        }

        // --- answered by the other runtimes at integration ---------------

        std::optional<double> fnGetStage(const Call& call)
        {
            if (auto value = ConditionIntegration::getStage(call.scripts(), call.form(0)))
                return value;
            return call.unanswered("awaits the quests runtime");
        }

        std::optional<double> fnGetStageDone(const Call& call)
        {
            if (auto value = ConditionIntegration::getStageDone(call.scripts(), call.form(0), call.intParam(1)))
                return value;
            return call.unanswered("awaits the quests runtime");
        }

        std::optional<double> fnGetQuestRunning(const Call& call)
        {
            if (auto value = ConditionIntegration::getQuestRunning(call.scripts(), call.form(0)))
                return value;
            return call.unanswered("awaits the quests runtime");
        }

        std::optional<double> fnGetQuestCompleted(const Call& call)
        {
            if (auto value = ConditionIntegration::getQuestCompleted(call.scripts(), call.form(0)))
                return value;
            return call.unanswered("awaits the quests runtime");
        }

        std::optional<double> fnGetObjectiveDisplayed(const Call& call)
        {
            if (auto value
                = ConditionIntegration::getObjectiveDisplayed(call.scripts(), call.form(0), call.intParam(1)))
                return value;
            return call.unanswered("awaits the quests runtime");
        }

        std::optional<double> fnGetObjectiveCompleted(const Call& call)
        {
            if (auto value
                = ConditionIntegration::getObjectiveCompleted(call.scripts(), call.form(0), call.intParam(1)))
                return value;
            return call.unanswered("awaits the quests runtime");
        }

        std::optional<double> fnGetActorValue(const Call& call)
        {
            if (auto value = ConditionIntegration::getActorValue(call.mRunOn, call.intParam(0)))
                return value;
            return call.unanswered("awaits the actor values runtime");
        }

        std::optional<double> fnGetBaseActorValue(const Call& call)
        {
            if (auto value = ConditionIntegration::getBaseActorValue(call.mRunOn, call.intParam(0)))
                return value;
            return call.unanswered("awaits the actor values runtime");
        }

        std::optional<double> fnGetPermanentActorValue(const Call& call)
        {
            if (auto value = ConditionIntegration::getPermanentActorValue(call.mRunOn, call.intParam(0)))
                return value;
            return call.unanswered("awaits the actor values runtime");
        }

        std::optional<double> fnGetLevel(const Call& call)
        {
            if (auto value = ConditionIntegration::getLevel(call.mRunOn))
                return value;
            return call.unanswered("awaits the actor values runtime");
        }

        std::optional<double> fnGetHealthPercentage(const Call& call)
        {
            if (auto value = ConditionIntegration::getHealthPercentage(call.mRunOn))
                return value;
            return call.unanswered("awaits the actor values runtime");
        }

        /// The player's notes whoever the item runs on, as the original asks.
        std::optional<double> fnGetHasNote(const Call& call)
        {
            return ConditionMessages::getHasNote(call.scripts(), call.form(0));
        }

        std::optional<double> fnGetTalkedToPC(const Call& call)
        {
            return DialogueConditions::getTalkedToPC(call.scripts(), call.mRunOn);
        }

        std::optional<double> fnIsTalking(const Call& call)
        {
            return DialogueConditions::isTalking(call.scripts(), call.mRunOn);
        }

        std::optional<double> fnHasPerk(const Call& call)
        {
            return ConditionPerks::hasPerk(call.mRunOn, call.form(0), call.intParam(1));
        }

        std::optional<double> fnIsPlayerTagSkill(const Call& call)
        {
            return ConditionPerks::isPlayerTagSkill(call.mRunOn, call.intParam(0));
        }

        std::optional<double> fnGetPlayerControlsDisabled(const Call& call)
        {
            return ConditionCommands::getPlayerControlsDisabled(call.scripts(), call.intParam(0));
        }

        std::optional<double> fnGetOpenState(const Call& call)
        {
            return ConditionCommands::getOpenState(call.scripts(), call.mRunOn);
        }

        std::optional<double> fnGetDestroyed(const Call& call)
        {
            return ConditionCommands::getDestroyed(call.scripts(), call.mRunOn);
        }

        std::optional<double> fnGetIsGhost(const Call& call)
        {
            return ConditionCommands::getIsGhost(call.scripts(), call.mRunOn);
        }

        std::optional<double> fnGetUnconscious(const Call& call)
        {
            return ConditionCommands::getUnconscious(call.scripts(), call.mRunOn);
        }

        std::optional<double> fnIsLastIdlePlayed(const Call& call)
        {
            return ConditionCommands::isLastIdlePlayed(call.scripts(), call.mRunOn, call.form(0));
        }

        std::optional<double> fnGetPlayerTeammate(const Call& call)
        {
            return ConditionCommands::getPlayerTeammate(call.scripts(), call.mRunOn);
        }

        std::optional<double> fnGetPlayerTeammateCount(const Call& call)
        {
            return ConditionCommands::getPlayerTeammateCount(call.scripts());
        }

        std::optional<double> fnGetIsCurrentPackage(const Call& call)
        {
            return ConditionPackages::getIsCurrentPackage(call.scripts(), call.mRunOn, call.form(0));
        }

        std::optional<double> fnGetCurrentAIPackage(const Call& call)
        {
            return ConditionPackages::getCurrentAIPackage(call.scripts(), call.mRunOn);
        }

        std::optional<double> fnGetCurrentAIProcedure(const Call& call)
        {
            return ConditionPackages::getCurrentAIProcedure(call.scripts(), call.mRunOn);
        }

        std::optional<double> fnGetRestrained(const Call& call)
        {
            return ConditionPackages::getRestrained(call.scripts(), call.mRunOn);
        }

        std::optional<double> fnGetSitting(const Call& call)
        {
            return ConditionPackages::getSitting(call.mRunOn);
        }

        std::optional<double> fnGetSleeping(const Call& call)
        {
            return ConditionPackages::getSleeping(call.mRunOn);
        }

        std::optional<double> fnGetFurnitureMarkerID(const Call& call)
        {
            return ConditionPackages::getFurnitureMarkerId(call.mRunOn);
        }

        std::optional<double> fnIsCurrentFurnitureRef(const Call& call)
        {
            return ConditionPackages::isCurrentFurnitureRef(call.mRunOn, call.reference(0));
        }

        std::optional<double> fnIsCurrentFurnitureObj(const Call& call)
        {
            return ConditionPackages::isCurrentFurnitureObj(call.scripts(), call.mRunOn, call.form(0));
        }

        using A = ConditionAnswerer;

        // Sorted by index. Indices and names: ESM4::getConditionFunctions().
        constexpr Entry sEntries[] = {
            { 1, A::Engine, true, fnGetDistance }, // GetDistance
            { 5, A::Engine, true, fnGetLocked }, // GetLocked
            { 6, A::Engine, true, fnGetPos }, // GetPos
            { 14, A::ActorValues, true, fnGetActorValue }, // GetActorValue
            { 18, A::Engine, false, fnGetCurrentTime }, // GetCurrentTime
            { 24, A::Engine, true, fnGetScale }, // GetScale
            { 32, A::Engine, true, fnGetInSameCell }, // GetInSameCell
            { 35, A::Engine, true, fnGetDisabled }, // GetDisabled
            { 42, A::Factions, true, fnSameFaction }, // SameFaction
            { 46, A::Engine, true, fnGetDead }, // GetDead
            { 47, A::Inventory, true, fnGetItemCount }, // GetItemCount
            { 49, A::Packages, true, fnGetSleeping }, // GetSleeping
            { 50, A::Dialogue, true, fnGetTalkedToPC }, // GetTalkedToPC
            { 53, A::Engine, false, fnGetScriptVariable }, // GetScriptVariable
            { 56, A::Quests, false, fnGetQuestRunning }, // GetQuestRunning
            { 58, A::Quests, false, fnGetStage }, // GetStage
            { 59, A::Quests, false, fnGetStageDone }, // GetStageDone
            { 60, A::Factions, true, fnGetFactionRankDifference }, // GetFactionRankDifference
            { 64, A::Engine, true, fnGetIsCreature }, // GetIsCreature
            { 65, A::Engine, true, fnGetLockLevel }, // GetLockLevel
            { 67, A::Engine, true, fnGetInCell }, // GetInCell
            { 68, A::Engine, true, fnGetIsClass }, // GetIsClass
            { 69, A::Engine, true, fnGetIsRace }, // GetIsRace
            { 70, A::Engine, true, fnGetIsSex }, // GetIsSex
            { 71, A::Factions, true, fnGetInFaction }, // GetInFaction
            { 72, A::Engine, true, fnGetIsId }, // GetIsID
            { 73, A::Factions, true, fnGetFactionRank }, // GetFactionRank
            { 74, A::Engine, false, fnGetGlobalValue }, // GetGlobalValue
            { 77, A::Engine, false, fnGetRandomPercent }, // GetRandomPercent
            { 79, A::Engine, false, fnGetQuestVariable }, // GetQuestVariable
            { 80, A::ActorValues, true, fnGetLevel }, // GetLevel
            { 84, A::Engine, false, fnGetDeadCount }, // GetDeadCount
            { 98, A::Commands, false, fnGetPlayerControlsDisabled }, // GetPlayerControlsDisabled
            { 108, A::Inventory, true, fnGetWeaponAnimType }, // GetWeaponAnimType
            { 110, A::Packages, true, fnGetCurrentAIPackage }, // GetCurrentAIPackage
            { 116, A::Factions, true, fnGetCrimeCount<false> }, // GetMinorCrimeCount
            { 117, A::Factions, true, fnGetCrimeCount<true> }, // GetMajorCrimeCount
            { 131, A::Engine, false, fnGetPCIsSex }, // GetPCIsSex
            { 132, A::Factions, false, fnGetPCInFaction }, // GetPCInFaction
            { 133, A::Factions, true, fnSameFactionAsPC }, // SameFactionAsPC
            { 136, A::Engine, true, fnGetIsReference }, // GetIsReference
            { 141, A::Dialogue, true, fnIsTalking }, // IsTalking
            { 143, A::Packages, true, fnGetCurrentAIProcedure }, // GetCurrentAIProcedure
            { 157, A::Commands, true, fnGetOpenState }, // GetOpenState
            { 159, A::Packages, true, fnGetSitting }, // GetSitting
            { 160, A::Packages, true, fnGetFurnitureMarkerID }, // GetFurnitureMarkerID
            { 161, A::Packages, true, fnGetIsCurrentPackage }, // GetIsCurrentPackage
            { 162, A::Packages, true, fnIsCurrentFurnitureRef }, // IsCurrentFurnitureRef
            { 163, A::Packages, true, fnIsCurrentFurnitureObj }, // IsCurrentFurnitureObj
            { 170, A::Engine, false, fnGetDayOfWeek }, // GetDayOfWeek
            { 182, A::Inventory, true, fnGetEquipped }, // GetEquipped
            { 193, A::Factions, false, fnGetPlayerFlag<FalloutFaction::Flag::PCExpelled> }, // GetPCExpelled
            { 195, A::Factions, false, fnGetPlayerFlag<FalloutFaction::Flag::PCMurder> }, // GetPCFactionMurder
            { 197, A::Factions, false, fnGetPlayerFlag<FalloutFaction::Flag::PCEnemy> }, // GetPCEnemyofFaction
            { 199, A::Factions, false, fnGetPlayerFlag<FalloutFaction::Flag::PCAttacked> }, // GetPCFactionAttack
            { 203, A::Commands, true, fnGetDestroyed }, // GetDestroyed
            { 237, A::Commands, true, fnGetIsGhost }, // GetIsGhost
            { 242, A::Commands, true, fnGetUnconscious }, // GetUnconscious
            { 244, A::Packages, true, fnGetRestrained }, // GetRestrained
            { 277, A::ActorValues, true, fnGetBaseActorValue }, // GetBaseActorValue
            { 286, A::Engine, true, fnIsSneaking }, // IsSneaking
            { 287, A::Engine, true, fnIsRunning }, // IsRunning
            { 289, A::Engine, true, fnIsInCombat }, // IsInCombat
            { 300, A::Engine, true, fnIsInInterior }, // IsInInterior
            { 309, A::Engine, false, fnFalse }, // IsXBox
            { 310, A::Engine, true, fnGetInWorldspace }, // GetInWorldspace
            { 353, A::Engine, true, fnIsActor }, // IsActor
            { 354, A::Engine, true, fnIsEssential }, // IsEssential
            { 365, A::Engine, true, fnIsChild }, // IsChild
            { 372, A::Engine, true, fnIsInList }, // IsInList
            { 382, A::Messages, false, fnGetHasNote }, // GetHasNote
            { 392, A::Engine, false, fnIsPC1stPerson }, // IsPC1stPerson
            { 411, A::Factions, false, fnGetFactionCombatReaction }, // GetFactionCombatReaction
            { 420, A::Quests, false, fnGetObjectiveCompleted }, // GetObjectiveCompleted
            { 421, A::Quests, false, fnGetObjectiveDisplayed }, // GetObjectiveDisplayed
            { 427, A::Engine, true, fnGetIsVoiceType }, // GetIsVoiceType
            { 431, A::ActorValues, true, fnGetHealthPercentage }, // GetHealthPercentage
            { 449, A::Perks, true, fnHasPerk }, // HasPerk
            { 450, A::Factions, true, fnGetFactionRelation }, // GetFactionRelation
            { 451, A::Commands, true, fnIsLastIdlePlayed }, // IsLastIdlePlayed
            { 454, A::Commands, true, fnGetPlayerTeammate }, // GetPlayerTeammate
            { 455, A::Commands, false, fnGetPlayerTeammateCount }, // GetPlayerTeammateCount
            { 460, A::Factions, true, fnGetActorFactionPlayerEnemy }, // GetActorFactionPlayerEnemy
            { 462, A::Perks, true, fnIsPlayerTagSkill }, // IsPlayerTagSkill
            { 495, A::ActorValues, true, fnGetPermanentActorValue }, // GetPermanentActorValue
            { 500, A::Inventory, true, fnGetWeaponHealthPerc }, // GetWeaponHealthPerc
            { 523, A::Engine, false, fnFalse }, // IsPS3
            { 524, A::Engine, false, fnTrue }, // IsWin32
            { 546, A::Quests, false, fnGetQuestCompleted }, // GetQuestCompleted
            { 573, A::Factions, false, fnGetReputation }, // GetReputation
            { 574, A::Factions, false, fnGetReputationPct }, // GetReputationPct
            { 575, A::Factions, false, fnGetReputationThreshold }, // GetReputationThreshold
            { 586, A::Engine, false, fnFalse }, // IsHardcore
            { 619, A::Engine, false, fnFalse }, // IsAlwaysHardcore
        };

        const Entry* findEntry(std::uint16_t index)
        {
            const auto found = std::lower_bound(std::begin(sEntries), std::end(sEntries), index,
                [](const Entry& entry, std::uint16_t value) { return entry.mIndex < value; });
            if (found == std::end(sEntries) || found->mIndex != index)
                return nullptr;
            return found;
        }

        std::string describe(std::uint16_t function)
        {
            const ESM4::ConditionFunctionInfo* info = ESM4::findConditionFunction(function);
            return (info == nullptr ? std::string("unknown") : std::string(info->mName)) + " ("
                + std::to_string(function) + ")";
        }
    }

    ConditionAnswerer getConditionAnswerer(std::uint16_t function)
    {
        const Entry* entry = findEntry(function);
        return entry == nullptr ? ConditionAnswerer::Nobody : entry->mAnswerer;
    }

    std::string_view toString(ConditionAnswerer answerer)
    {
        switch (answerer)
        {
            case ConditionAnswerer::Engine:
                return "engine";
            case ConditionAnswerer::Quests:
                return "quests (integration)";
            case ConditionAnswerer::ActorValues:
                return "actor values (integration)";
            case ConditionAnswerer::Inventory:
                return "inventory";
            case ConditionAnswerer::Messages:
                return "messages and notes";
            case ConditionAnswerer::Factions:
                return "factions";
            case ConditionAnswerer::Dialogue:
                return "dialogue";
            case ConditionAnswerer::Perks:
                return "perks";
            case ConditionAnswerer::Commands:
                return "world and actor commands";
            case ConditionAnswerer::Packages:
                return "AI packages";
            case ConditionAnswerer::Nobody:
                return "nobody yet";
        }
        return {};
    }

    FalloutConditions::FalloutConditions(FalloutScripts& scripts)
        : mScripts(scripts)
    {
    }

    ESM4::ConditionListResult FalloutConditions::evaluate(std::span<const ESM4::Condition> conditions,
        const MWWorld::Ptr& subject, const MWWorld::Ptr& target, std::vector<ItemReport>* report)
    {
        const auto start = std::chrono::steady_clock::now();
        if (report != nullptr)
        {
            report->clear();
            for (const ESM4::Condition& condition : conditions)
            {
                ItemReport& item = report->emplace_back();
                item.mCondition = &condition;
            }
        }

        const ESM4::ConditionListResult result
            = ESM4::combineConditions(conditions, [&](const ESM4::Condition& condition) {
                  ESM4::ConditionItemTrace trace;
                  const ESM4::ConditionItemResult item
                      = ESM4::evaluateConditionItem(condition, subject, target, *this, &trace);
                  if (report != nullptr)
                  {
                      ItemReport& entry = (*report)[static_cast<std::size_t>(&condition - conditions.data())];
                      entry.mTrace = trace;
                      entry.mResult = item;
                      entry.mEvaluated = true;
                  }
                  return item;
              });

        ++mStats.mLists;
        mStats.mItems += result.mEvaluated;
        mStats.mNanoseconds += static_cast<std::size_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
        return result;
    }

    MWWorld::Ptr FalloutConditions::getCombatTarget(const MWWorld::Ptr& actor)
    {
        MWWorld::Ptr target;
        if (actor.getClass().isActor())
            actor.getClass().getCreatureStats(actor).getAiSequence().getCombatTarget(target);
        return target;
    }

    MWWorld::Ptr FalloutConditions::getLinkedReference(const MWWorld::Ptr& /*ref*/)
    {
        // No loader reads XLKR yet, so no reference has a link.
        reportUnanswered(0xffff, "linked references (XLKR) are not loaded");
        return {};
    }

    MWWorld::Ptr FalloutConditions::getReference(const ESM::FormId& id)
    {
        return findPlacedReference(mScripts, id);
    }

    std::optional<float> FalloutConditions::getGlobal(const ESM::FormId& id)
    {
        return mScripts.getGlobal(ESM::RefId::formIdRefId(id));
    }

    std::optional<double> FalloutConditions::call(
        const ESM4::Condition& condition, const MWWorld::Ptr& runOn, const MWWorld::Ptr& defaultParam)
    {
        const Entry* entry = findEntry(condition.mFunction);
        if (entry == nullptr)
        {
            reportUnanswered(condition.mFunction, "not implemented");
            return std::nullopt;
        }
        if (entry->mNeedsReference && runOn.isEmpty())
            return std::nullopt;
        return entry->mFunction(Call{ *this, condition, runOn, defaultParam });
    }

    void FalloutConditions::reportUnanswered(std::uint16_t function, std::string_view why)
    {
        ++mUnanswered[function];
        if (!mLogged.emplace(function, std::string(why)).second)
            return;
        if (function == 0xffff)
            Log(Debug::Info) << "Fallout conditions: run on linked reference: " << why;
        else
            Log(Debug::Info) << "Fallout conditions: " << describe(function) << " cannot be answered: " << why
                             << "; items calling it are false";
    }

    void FalloutConditions::logStats() const
    {
        Log(Debug::Info) << "Fallout conditions: " << mStats.mLists << " lists, " << mStats.mItems
                         << " items evaluated, "
                         << (mStats.mLists == 0 ? 0.0 : mStats.mNanoseconds / 1000.0 / mStats.mLists) << " us per list";
        for (const auto& [function, count] : mUnanswered)
            if (function != 0xffff)
                Log(Debug::Info) << "  unanswered " << describe(function) << ": " << count;
    }
}
