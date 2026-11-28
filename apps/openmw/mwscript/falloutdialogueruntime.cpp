#include "falloutdialogueruntime.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadavif.hpp>
#include <components/esm4/loadcrea.hpp>
#include <components/esm4/loaddial.hpp>
#include <components/esm4/loadgmst.hpp>
#include <components/esm4/loadinfo.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadperk.hpp>
#include <components/esm4/loadqust.hpp>
#include <components/esm4/loadtact.hpp>
#include <components/esm4/loadvtyp.hpp>
#include <components/misc/rng.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/soundmanager.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwclass/esm4npc.hpp"

#include "../mwgui/mode.hpp"

#include "../mwmechanics/creaturestats.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"

#include "falloutconditions.hpp"
#include "falloutconditionsintegration.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace
    {
        constexpr std::uint32_t sPlayerRef = 0x14;

        bool isPlayer(const MWWorld::Ptr& ptr)
        {
            return !ptr.isEmpty() && ptr == MWBase::Environment::get().getWorld()->getPlayerPtr();
        }

        std::string hex(std::uint32_t value)
        {
            char buffer[16];
            std::snprintf(buffer, sizeof(buffer), "%08x", value);
            return buffer;
        }

        std::string describe(const ESM4::DialogInfo& info)
        {
            std::string text = hex(info.mId.toUint32());
            if (!info.mResponses.empty())
                text += " \"" + info.mResponses.front().mText.substr(0, 70) + "\"";
            return text;
        }

        std::string nameOf(const MWWorld::Ptr& ptr)
        {
            if (ptr.isEmpty())
                return "(nobody)";
            const std::string_view name = ptr.getClass().getName(ptr);
            return name.empty() ? ptr.getCellRef().getRefId().toDebugString() : std::string(name);
        }

        /// The time a line takes when no voice file plays it: the game waits
        /// for the voice; with none, a reading pace.
        float readingTime(std::string_view text)
        {
            return 1.5f + 0.06f * static_cast<float>(text.size());
        }
    }

    FalloutDialogueRuntime::FalloutDialogueRuntime(FalloutScripts& scripts)
        : mScripts(scripts)
        , mDialogue(std::make_unique<FalloutDialogue>(mIndex))
    {
        bindWorld();
    }

    FalloutDialogueRuntime::~FalloutDialogueRuntime() = default;

    void FalloutDialogueRuntime::clear()
    {
        mSpeeches.clear();
        mDialogue->clear();
    }

    void FalloutDialogueRuntime::ensureBuilt()
    {
        if (mBuilt)
            return;
        mBuilt = true;
        const MWWorld::ESMStore& store = mScripts.getStore();
        std::vector<const ESM4::Dialogue*> topics;
        for (const ESM4::Dialogue& topic : store.get<ESM4::Dialogue>())
            topics.push_back(&topic);
        std::vector<const ESM4::DialogInfo*> infos;
        for (const ESM4::DialogInfo& info : store.get<ESM4::DialogInfo>())
            infos.push_back(&info);
        mIndex.build(topics, infos);
        Log(Debug::Info) << "Fallout dialogue: " << mIndex.getTopicCount() << " topics, " << mIndex.getInfoCount()
                         << " INFOs, " << mIndex.getLinkCount() << " linked in from other topics, "
                         << mIndex.getTopLevelTopics().size() << " known from the start";
    }

    const FalloutDialogueIndex& FalloutDialogueRuntime::getIndex()
    {
        ensureBuilt();
        return mIndex;
    }

    FalloutDialogue& FalloutDialogueRuntime::getDialogue()
    {
        ensureBuilt();
        return *mDialogue;
    }

    float FalloutDialogueRuntime::getSetting(std::string_view name, float fallback)
    {
        if (!mSettingsRead)
        {
            mSettingsRead = true;
            for (const ESM4::GameSetting& setting : mScripts.getStore().get<ESM4::GameSetting>())
            {
                if (const float* f = std::get_if<float>(&setting.mData))
                    mSettings[Misc::StringUtils::lowerCase(setting.mEditorId)] = *f;
                else if (const std::int32_t* i = std::get_if<std::int32_t>(&setting.mData))
                    mSettings[Misc::StringUtils::lowerCase(setting.mEditorId)] = static_cast<float>(*i);
            }
        }
        auto found = mSettings.find(Misc::StringUtils::lowerCase(name));
        return found == mSettings.end() ? fallback : found->second;
    }

    void FalloutDialogueRuntime::bindWorld()
    {
        FalloutDialogue::World world;
        world.mQuestRunning = [this](const ESM::FormId& quest) {
            return mScripts.getQuests().isRunning(ESM::RefId::formIdRefId(quest));
        };
        world.mQuestConditions
            = [this](const ESM::FormId& id, const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener) {
                  const ESM4::Quest* quest = mScripts.getStore().get<ESM4::Quest>().search(ESM::RefId::formIdRefId(id));
                  if (quest == nullptr || quest->mTargetConditions.empty())
                      return true;
                  return mScripts.getConditions().evaluate(quest->mTargetConditions, speaker, listener).mValue;
              };
        world.mInfoConditions
            = [this](const ESM4::DialogInfo& info, const MWWorld::Ptr& speaker, const MWWorld::Ptr& listener) {
                  const ESM4::ConditionListResult result
                      = mScripts.getConditions().evaluate(info.mConditions, speaker, listener);
                  return FalloutDialogue::World::ConditionResult{ result.mValue, result.mDispositionFailure };
              };
        world.mActorValue = [](const MWWorld::Ptr& actor, int code) -> float {
            if (actor.isEmpty())
                return 0.f;
            const std::optional<double> value = ConditionIntegration::getActorValue(actor, code);
            return value ? static_cast<float>(*value) : 0.f;
        };
        world.mIsActor = [](const MWWorld::Ptr& actor) { return !actor.isEmpty() && actor.getClass().isActor(); };
        world.mIsPlayer = [](const MWWorld::Ptr& actor) { return isPlayer(actor); };
        world.mPlayer = []() { return MWBase::Environment::get().getWorld()->getPlayerPtr(); };
        world.mRandom = [](unsigned n) { return n == 0 ? 0u : static_cast<unsigned>(Misc::Rng::rollDice(int(n))); };
        world.mRunResultScript = [this](const ESM4::DialogInfo& info, bool end, const MWWorld::Ptr& speaker) {
            const ESM4::ScriptDefinition& script = end ? info.mEndScript : info.mScript;
            // Only a script the GECK compiled runs, as for a quest stage.
            if (script.compiledScript.empty())
                return;
            const std::uint64_t key = (static_cast<std::uint64_t>(info.mId.toUint32()) << 1) | (end ? 1 : 0);
            const std::string name = "INFO " + hex(info.mId.toUint32()) + (end ? " end" : " begin") + " result script";
            Log(Debug::Info) << "Fallout dialogue: running " << name << " on " << nameOf(speaker);
            if (mScripts.runResultFragment(key, name, script.scriptSource, speaker))
                ++mScriptsCompiled;
        };
        world.mToday = [this]() { return static_cast<int>(mScripts.getGlobal("GameDaysPassed")); };
        world.mActorKey = [](const MWWorld::Ptr& actor) -> std::uint32_t {
            if (actor.isEmpty())
                return 0;
            if (isPlayer(actor))
                return sPlayerRef;
            return actor.getCellRef().getRefNum().toUint32();
        };
        world.mCheckName = [this](const ESM::FormId& id) -> std::string {
            const ESM::RefId ref = ESM::RefId::formIdRefId(id);
            if (const ESM4::ActorValueInfo* av = mScripts.getStore().get<ESM4::ActorValueInfo>().search(ref))
                return av->mFullName;
            if (const ESM4::Perk* perk = mScripts.getStore().get<ESM4::Perk>().search(ref))
                return perk->mFullName;
            return {};
        };
        world.mSetting = [this](std::string_view name, float fallback) { return getSetting(name, fallback); };
        mDialogue->setWorld(std::move(world));
        mDialogue->setConversationListener(
            [this](bool open, const MWWorld::Ptr& speaker) { onConversation(open, speaker); });
        mDialogue->setLineListener(
            [this](const FalloutDialogue::Line& line, const MWWorld::Ptr& speaker) { onLine(line, speaker); });
    }

    void FalloutDialogueRuntime::onConversation(bool open, const MWWorld::Ptr& speaker)
    {
        MWBase::WindowManager* windows = MWBase::Environment::get().getWindowManager();
        Log(Debug::Info) << "Fallout dialogue: conversation with " << nameOf(speaker) << (open ? " opens" : " ends");
        if (windows == nullptr)
            return;
        if (open)
        {
            // A window left up by the last conversation makes way for this one.
            if (windows->containsMode(MWGui::GM_Dialogue))
                windows->removeGuiMode(MWGui::GM_Dialogue);
            windows->pushGuiMode(MWGui::GM_Dialogue, speaker);
        }
        // A conversation that ended on its own (a goodbye INFO, nothing left
        // to offer) keeps the window up with its last line and a goodbye link
        // until the player leaves; the game closes its menu once that line has
        // been spoken. One the player left closes it now.
        else if (mDialogue->getGoodbye() == FalloutDialogue::Goodbye::InDialogue
            && windows->containsMode(MWGui::GM_Dialogue))
            windows->removeGuiMode(MWGui::GM_Dialogue);
    }

    void FalloutDialogueRuntime::onLine(const FalloutDialogue::Line& line, const MWWorld::Ptr& speaker)
    {
        Log(Debug::Info) << "Fallout dialogue: " << nameOf(speaker) << " says (INFO " << hex(line.mInfo->mId.toUint32())
                         << " line " << line.mNumber << "): " << line.mText;
        // In the menu the lines show at once; the first line's voice plays.
        if (mDialogue->isInConversation() && line.mInfo != nullptr && !line.mInfo->mResponses.empty()
            && line.mNumber == line.mInfo->mResponses.front().mNumber)
        {
            const std::string path = getVoicePath(*line.mInfo, line.mNumber, speaker);
            const VFS::Manager* vfs = MWBase::Environment::get().getResourceSystem()->getVFS();
            const bool found = !path.empty() && vfs->exists(VFS::Path::Normalized(path));
            Log(Debug::Info) << "Fallout dialogue: voice file "
                             << (path.empty() ? std::string("(no voice type)") : path)
                             << (found ? " found" : " not found");
            if (!found)
                return;
            if (MWBase::SoundManager* sounds = MWBase::Environment::get().getSoundManager())
                sounds->say(speaker, VFS::Path::Normalized(path));
        }
    }

    std::string FalloutDialogueRuntime::getVoicePath(
        const ESM4::DialogInfo& info, unsigned line, const MWWorld::Ptr& speaker)
    {
        const MWWorld::ESMStore& store = mScripts.getStore();
        // The INFO's own speaker's voice, else the one speaking.
        ESM::FormId voice;
        if (info.mSpeaker.isSet())
        {
            const ESM::RefId id = ESM::RefId::formIdRefId(info.mSpeaker);
            if (const ESM4::Npc* npc = store.get<ESM4::Npc>().search(id))
                voice = npc->mVoiceType;
            else if (const ESM4::Creature* creature = store.get<ESM4::Creature>().search(id))
                voice = creature->mVoiceType;
        }
        if (!voice.isSet() && !speaker.isEmpty())
        {
            if (speaker.getType() == ESM4::Npc::sRecordId)
            {
                if (const ESM4::Npc* traits = MWClass::ESM4Npc::getTraitsRecord(speaker))
                    voice = traits->mVoiceType;
            }
            else if (speaker.getType() == ESM4::Creature::sRecordId)
                voice = speaker.get<ESM4::Creature>()->mBase->mVoiceType;
            else if (speaker.getType() == ESM4::TalkingActivator::sRecordId)
                voice = speaker.get<ESM4::TalkingActivator>()->mBase->mVoiceType;
        }
        if (!voice.isSet())
            return {};
        const ESM4::VoiceType* voiceType = store.get<ESM4::VoiceType>().search(ESM::RefId::formIdRefId(voice));
        const ESM4::Quest* quest = store.get<ESM4::Quest>().search(ESM::RefId::formIdRefId(info.mQuest));
        const FalloutDialogueIndex::Topic* topic = mIndex.topicOf(info);
        if (voiceType == nullptr || quest == nullptr || topic == nullptr)
            return {};
        const std::vector<std::string>& files = MWBase::Environment::get().getWorld()->getContentFiles();
        const int file = info.mId.mContentFile;
        if (file < 0 || static_cast<std::size_t>(file) >= files.size())
            return {};
        return makeFalloutVoicePath(
            files[file], voiceType->mEditorId, quest->mEditorId, topic->mRecord->mEditorId, info.mId.toUint32(), line);
    }

    float FalloutDialogueRuntime::speakLine(
        const MWWorld::Ptr& speaker, const ESM4::DialogInfo& info, std::size_t index, bool subtitle)
    {
        const ESM4::DialogResponse& response = info.mResponses[index];
        Log(Debug::Info) << "Fallout dialogue: " << nameOf(speaker) << " says (INFO " << hex(info.mId.toUint32())
                         << " line " << unsigned(response.mNumber) << "): " << response.mText;
        if (subtitle && !response.mText.empty())
            if (MWBase::WindowManager* windows = MWBase::Environment::get().getWindowManager())
                windows->messageBox(nameOf(speaker) + ": " + response.mText);
        const std::string path = getVoicePath(info, response.mNumber, speaker);
        const VFS::Manager* vfs = MWBase::Environment::get().getResourceSystem()->getVFS();
        const bool found = !path.empty() && vfs->exists(VFS::Path::Normalized(path));
        Log(Debug::Info) << "Fallout dialogue: voice file " << (path.empty() ? std::string("(no voice type)") : path)
                         << (found ? " found" : " not found");
        if (found)
            if (MWBase::SoundManager* sounds = MWBase::Environment::get().getSoundManager())
                sounds->say(speaker, VFS::Path::Normalized(path));
        return readingTime(response.mText);
    }

    bool FalloutDialogueRuntime::say(
        const MWWorld::Ptr& speaker, const MWWorld::Ptr& target, const ESM::FormId& topicId, bool forceSubtitle)
    {
        ensureBuilt();
        const FalloutDialogueIndex::Topic* topic = mIndex.findTopic(topicId);
        if (topic == nullptr || speaker.isEmpty())
        {
            Log(Debug::Warning) << "Fallout dialogue: Say/SayTo of topic " << hex(topicId.toUint32())
                                << (topic == nullptr ? ": no such topic" : ": nobody to say it");
            return false;
        }
        FalloutDialogue::MatchOptions options;
        options.mFilter = true;
        std::vector<FalloutDialogue::Trace> trace;
        const FalloutDialogue::Match match = mDialogue->findInfo(*topic, speaker, target, options, &trace);
        for (const FalloutDialogue::Trace& step : trace)
            Log(Debug::Verbose) << "Fallout dialogue: " << topic->mRecord->mEditorId << " "
                                << (step.mInfo ? describe(*step.mInfo) : std::string("(quest)")) << ": "
                                << step.mVerdict;
        if (match.mInfo == nullptr)
        {
            Log(Debug::Info) << "Fallout dialogue: " << nameOf(speaker) << " has nothing to say on "
                             << topic->mRecord->mEditorId << " to " << nameOf(target);
            return false;
        }
        Log(Debug::Info) << "Fallout dialogue: " << nameOf(speaker) << " says " << topic->mRecord->mEditorId << " to "
                         << nameOf(target) << ": INFO " << describe(*match.mInfo);

        // A new line stops the one the speaker was saying.
        mSpeeches.erase(std::remove_if(mSpeeches.begin(), mSpeeches.end(),
                            [&](const Speech& speech) { return speech.mSpeaker == speaker; }),
            mSpeeches.end());

        mDialogue->runResult(*match.mInfo, false, speaker);
        Speech speech;
        speech.mSpeaker = speaker;
        speech.mInfo = match.mInfo;
        speech.mTopic = topic->mRecord->mEditorId;
        if (!match.mInfo->mResponses.empty())
        {
            speech.mRemaining = speakLine(speaker, *match.mInfo, 0, true);
            speech.mNextLine = 1;
        }
        (void)forceSubtitle; // subtitles are always shown: there is no subtitle setting yet
        mSpeeches.push_back(std::move(speech));
        return true;
    }

    void FalloutDialogueRuntime::update(float duration)
    {
        if (mSpeeches.empty())
            return;
        MWBase::SoundManager* sounds = MWBase::Environment::get().getSoundManager();
        std::vector<Speech> done;
        for (Speech& speech : mSpeeches)
        {
            speech.mRemaining -= duration;
            if (speech.mRemaining > 0.f || (sounds != nullptr && !sounds->sayDone(speech.mSpeaker)))
                continue;
            if (speech.mNextLine < speech.mInfo->mResponses.size())
            {
                speech.mRemaining = speakLine(speech.mSpeaker, *speech.mInfo, speech.mNextLine++, true);
                continue;
            }
            done.push_back(speech);
            speech.mInfo = nullptr;
        }
        mSpeeches.erase(std::remove_if(mSpeeches.begin(), mSpeeches.end(),
                            [](const Speech& speech) { return speech.mInfo == nullptr; }),
            mSpeeches.end());
        for (const Speech& speech : done)
        {
            // The speech is over: the end result script (not for an INFO that
            // runs immediately), then the speaker's SayToDone block for the
            // topic.
            if (!speech.mInfo->hasFlag(ESM4::INFO_RunImmediately))
                mDialogue->runResult(*speech.mInfo, true, speech.mSpeaker);
            if (FalloutInstance* instance = mScripts.findInstance(speech.mSpeaker))
                if (mScripts.runBlock(*instance, Compiler::FalloutBlockType::SayToDone, {}, speech.mTopic))
                    Log(Debug::Info) << "Fallout dialogue: SayToDone " << speech.mTopic << " ran on "
                                     << nameOf(speech.mSpeaker);
        }
    }

    bool FalloutDialogueRuntime::isTalking(const MWWorld::Ptr& actor) const
    {
        if (mDialogue->isInConversation() && mDialogue->getSpeaker() == actor)
            return true;
        return std::any_of(
            mSpeeches.begin(), mSpeeches.end(), [&](const Speech& speech) { return speech.mSpeaker == actor; });
    }

    bool FalloutDialogueRuntime::onPlayerActivate(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty() || isPlayer(actor))
            return false;
        if (actor.getClass().isActor() && actor.getClass().getCreatureStats(actor).isDead())
            return false;
        ensureBuilt();
        return mDialogue->startConversation(actor);
    }

    bool FalloutDialogueRuntime::startConversation(
        const MWWorld::Ptr& speaker, const MWWorld::Ptr& target, const ESM::FormId& topic)
    {
        ensureBuilt();
        if (speaker.isEmpty() || target.isEmpty())
            return false;
        // The player starting a conversation activates the other; an actor
        // starting one with the player talks to the player.
        if (isPlayer(speaker))
            return mDialogue->startConversation(target, topic);
        if (isPlayer(target))
            return mDialogue->startConversation(speaker, topic);
        Log(Debug::Info) << "Fallout dialogue: StartConversation between " << nameOf(speaker) << " and "
                         << nameOf(target) << " (two actors) is not implemented";
        return false;
    }

    std::string FalloutDialogueRuntime::explain(
        const ESM::FormId& topicId, const MWWorld::Ptr& speaker, const MWWorld::Ptr& target)
    {
        ensureBuilt();
        std::ostringstream out;
        const FalloutDialogueIndex::Topic* topic = mIndex.findTopic(topicId);
        if (topic == nullptr)
            return "no such topic " + hex(topicId.toUint32());
        out << "topic " << topic->mRecord->mEditorId << " '" << topic->mRecord->mTopicName << "' priority "
            << topic->mRecord->mPriority << ", speaker " << nameOf(speaker) << ", target " << nameOf(target) << "\n";
        std::vector<FalloutDialogue::Trace> trace;
        const FalloutDialogue::Match match = mDialogue->findInfo(*topic, speaker, target, {}, &trace);
        for (const FalloutDialogue::Trace& step : trace)
        {
            const ESM4::Quest* quest
                = mScripts.getStore().get<ESM4::Quest>().search(ESM::RefId::formIdRefId(step.mQuest));
            out << "  " << (quest ? quest->mEditorId : hex(step.mQuest.toUint32())) << " "
                << (step.mInfo ? describe(*step.mInfo) : std::string("-")) << ": " << step.mVerdict << "\n";
        }
        out << "  => " << (match.mInfo ? describe(*match.mInfo) : std::string("nothing"))
            << (match.mDeferred ? " (refusal)" : "");
        return out.str();
    }

    std::string FalloutDialogueRuntime::describeConversation()
    {
        ensureBuilt();
        std::ostringstream out;
        if (!mDialogue->isInConversation())
            return "no conversation";
        out << "talking to " << nameOf(mDialogue->getSpeaker()) << "\n";
        const std::vector<FalloutDialogue::Choice> choices = mDialogue->getChoices();
        for (std::size_t i = 0; i < choices.size(); ++i)
        {
            const FalloutDialogueIndex::Topic* topic = mIndex.findTopic(choices[i].mTopic);
            out << "  " << i << ": " << choices[i].mText << "  [" << (topic ? topic->mRecord->mEditorId : "?")
                << ", INFO " << describe(*choices[i].mInfo) << (choices[i].mUnread ? "" : ", said")
                << (choices[i].mFailedCheck ? ", check failed" : "") << "]\n";
        }
        if (choices.empty())
            out << "  (no choices)\n";
        return out.str();
    }
}
