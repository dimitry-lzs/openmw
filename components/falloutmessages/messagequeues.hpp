#ifndef OPENMW_COMPONENTS_FALLOUTMESSAGES_MESSAGEQUEUES_H
#define OPENMW_COMPONENTS_FALLOUTMESSAGES_MESSAGEQUEUES_H

#include <cstddef>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include <components/esm/refid.hpp>

#include "messagetext.hpp"

namespace FalloutMessages
{
    /// The seconds a notification stays up when nobody says otherwise: the
    /// game's own callers pass 2, and so does a message without a TNAM.
    constexpr float sDefaultNotificationSeconds = 2.f;

    /// One corner notification.
    struct Notification
    {
        std::string mText;
        /// An interface texture path, or empty for none.
        std::string mIcon;
        /// A sound editor id to play as it appears, or empty.
        std::string mSound;
        float mSeconds = sDefaultNotificationSeconds;
    };

    /// The corner notifications, shown one at a time in the order they
    /// came, each for its own seconds.
    class NotificationQueue
    {
    public:
        /// Queue \a notification. An empty text is not queued, and neither is
        /// one whose text is the same as the last one queued -- the original's
        /// rule, which keeps a line repeated every frame from piling up.
        /// \a moveToHead puts it on the screen now, in place of the one
        /// showing. \return was it queued?
        bool push(Notification notification, bool moveToHead = false);

        /// Let \a seconds pass for the notification on the screen; when its
        /// time is up the next one takes its place.
        void update(float seconds);

        /// The notification on the screen, or null.
        const Notification* getCurrent() const { return mQueue.empty() ? nullptr : &mQueue.front(); }

        /// Did the one on the screen change since the last call?
        bool takeChanged();

        std::size_t size() const { return mQueue.size(); }
        void clear();

    private:
        std::deque<Notification> mQueue;
        float mShownFor = 0.f;
        bool mChanged = false;
    };

    /// A message box waiting for (or showing to) the player.
    struct MessageBoxRequest
    {
        /// The MESG record and its editor id, for the log.
        ESM::RefId mMessage;
        std::string mName;
        /// Who asked: the reference the calling script runs on, or the
        /// script itself when it runs on none (a quest script). Only they
        /// get the answer back.
        ESM::RefId mRequester;
        std::string mTitle;
        std::string mText;
        std::vector<ShownButton> mButtons;
    };

    /// The message boxes ShowMessage opened, one on the screen at a time,
    /// and the buttons pressed in them, each kept until its own script reads
    /// it once with GetButtonPressed.
    class MessageBoxQueue
    {
    public:
        /// Queue \a request. Whatever its requester had not read yet from an
        /// earlier box is forgotten, as a new ShowMessage forgets it.
        void push(MessageBoxRequest request);

        /// The box to show, or null.
        const MessageBoxRequest* getFront() const { return mQueue.empty() ? nullptr : &mQueue.front(); }

        /// The player chose the button with message index \a index in the
        /// front box, which then closes. \return false when no box is open
        /// or the box does not show that button.
        bool answer(std::size_t index);

        /// The front box went away without a choice: nothing is answered.
        void dropFront();

        /// What GetButtonPressed answers \a requester: the index of the
        /// button pressed in its box, once, then -1 again. -1 while nothing
        /// was pressed.
        int takeButtonPressed(const ESM::RefId& requester);
        /// The same without consuming it.
        int peekButtonPressed(const ESM::RefId& requester) const;

        std::size_t size() const { return mQueue.size(); }
        void clear();

    private:
        std::deque<MessageBoxRequest> mQueue;
        std::map<ESM::RefId, int> mPressed;
    };
}

#endif
