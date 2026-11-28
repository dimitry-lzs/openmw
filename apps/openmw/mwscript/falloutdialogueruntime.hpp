#ifndef GAME_SCRIPT_FALLOUTDIALOGUERUNTIME_H
#define GAME_SCRIPT_FALLOUTDIALOGUERUNTIME_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <components/esm/formid.hpp>

#include "../mwworld/ptr.hpp"

#include "falloutdialogue.hpp"

namespace MWScript
{
    class FalloutScripts;

    /// FalloutDialogue in the engine: the index built from the store, the
    /// world it asks (quests, conditions, actor values, settings), the result
    /// scripts run through FalloutScripts, the voice files, the lines Say and
    /// SayTo speak over time, and the dialogue window opened and closed with
    /// the conversation. Owned by FalloutScripts; reset with it.
    class FalloutDialogueRuntime
    {
    public:
        explicit FalloutDialogueRuntime(FalloutScripts& scripts);
        ~FalloutDialogueRuntime();

        /// A new game or a loaded one: nothing has been said.
        void clear();

        /// Lines of Say/SayTo that are over: their end scripts and SayToDone.
        void update(float duration);

        FalloutDialogue& getDialogue();
        const FalloutDialogueIndex& getIndex();

        /// The player activated \a actor and no script took the activation:
        /// talk. \return did a conversation start?
        bool onPlayerActivate(const MWWorld::Ptr& actor);

        /// StartConversation: \a speaker talks to \a target on \a topic (empty
        /// for GREETING). A conversation with the player opens the menu at
        /// once (the game walks the speaker over first).
        bool startConversation(const MWWorld::Ptr& speaker, const MWWorld::Ptr& target, const ESM::FormId& topic);

        /// SayTo / Say: \a speaker says the INFO of \a topic that matches,
        /// to \a target (empty for Say). \return was an INFO found?
        bool say(const MWWorld::Ptr& speaker, const MWWorld::Ptr& target, const ESM::FormId& topic, bool forceSubtitle);

        /// Is \a actor speaking: in the conversation or a Say/SayTo line?
        bool isTalking(const MWWorld::Ptr& actor) const;

        /// The voice file \a line of \a info is in, when spoken by \a speaker.
        /// Empty when the speaker has no voice type.
        std::string getVoicePath(const ESM4::DialogInfo& info, unsigned line, const MWWorld::Ptr& speaker);

        /// For the console: every step of picking \a topic's INFO.
        std::string explain(const ESM::FormId& topic, const MWWorld::Ptr& speaker, const MWWorld::Ptr& target);
        std::string describeConversation();

        /// The result scripts compiled and failed so far.
        std::size_t getScriptsCompiled() const { return mScriptsCompiled; }

    private:
        struct Speech
        {
            MWWorld::Ptr mSpeaker;
            const ESM4::DialogInfo* mInfo = nullptr;
            std::string mTopic;
            std::size_t mNextLine = 0;
            float mRemaining = 0.f;
        };

        void ensureBuilt();
        void bindWorld();
        void onConversation(bool open, const MWWorld::Ptr& speaker);
        void onLine(const FalloutDialogue::Line& line, const MWWorld::Ptr& speaker);
        float speakLine(const MWWorld::Ptr& speaker, const ESM4::DialogInfo& info, std::size_t line, bool subtitle);
        float getSetting(std::string_view name, float fallback);

        FalloutScripts& mScripts;
        FalloutDialogueIndex mIndex;
        std::unique_ptr<FalloutDialogue> mDialogue;
        bool mBuilt = false;
        std::vector<Speech> mSpeeches;
        std::unordered_map<std::string, float> mSettings;
        bool mSettingsRead = false;
        std::size_t mScriptsCompiled = 0;
    };
}

#endif
