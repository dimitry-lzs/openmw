#ifndef GAME_SCRIPT_FALLOUTMESSAGES_H
#define GAME_SCRIPT_FALLOUTMESSAGES_H

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <components/esm/refid.hpp>
#include <components/falloutmessages/messagequeues.hpp>

namespace MWScript
{
    class FalloutScripts;

    /// What puts FNV messages on the screen. The runtime decides what is
    /// shown and when; this only draws it, so the rules run without a GUI.
    class FalloutMessagePresenter
    {
    public:
        virtual ~FalloutMessagePresenter() = default;

        /// Open \a request as a box with its buttons, pausing the game.
        virtual void showMessageBox(const ::FalloutMessages::MessageBoxRequest& request) = 0;
        /// Is the box showMessageBox opened still up?
        virtual bool isMessageBoxOpen() const = 0;
        /// The position (in the request's mButtons) of the button the player
        /// pressed in the box that just closed, once; nullopt if none.
        virtual std::optional<std::size_t> takePressedButton() = 0;
        /// Press the button at \a position of the open box, as a click does.
        /// \return false when no box of ours is open or it has no such button.
        virtual bool pressButton(std::size_t position) = 0;

        /// Show \a notification in the corner, or hide the corner when null.
        virtual void showNotification(const ::FalloutMessages::Notification* notification) = 0;
    };

    /// The messages and notes runtime: ShowMessage, the message boxes and
    /// what their buttons answer, the corner notifications, and the notes
    /// the player knows. One object with one reset, so it can be saved later.
    class FalloutMessageRuntime
    {
    public:
        explicit FalloutMessageRuntime(FalloutScripts& scripts);
        ~FalloutMessageRuntime();

        /// The presenter is made on first need from the window manager; the
        /// tests give their own.
        void setPresenter(std::unique_ptr<FalloutMessagePresenter> presenter);

        struct Shown
        {
            bool mFound = false;
            bool mMessageBox = false;
            std::string mText;
        };

        /// ShowMessage: \a message's text with \a values filled in, as a
        /// message box for \a requester or a notification. \a duration is the
        /// script's optional last argument, which the game reads and does
        /// not use (a notification stays the message's own TNAM).
        Shown showMessage(const ESM::RefId& message, std::span<const double> values, const ESM::RefId& requester,
            std::optional<int> duration = std::nullopt);

        /// GetButtonPressed for \a requester: the button pressed in its box,
        /// once, else -1.
        int getButtonPressed(const ESM::RefId& requester);

        /// Press the button with message index \a index in the box on the
        /// screen (the console's way of choosing). \return was it pressed?
        bool pressButton(std::size_t index);

        /// A corner notification (the integration point the quests notices
        /// and inventory's lines are switched to).
        void notify(::FalloutMessages::Notification notification, bool moveToHead = false);

        /// AddNote: \return was the note new to the player?
        bool addNote(const ESM::RefId& note);
        bool removeNote(const ESM::RefId& note);
        bool hasNote(const ESM::RefId& note) const;
        /// The known notes, the newest first, as the original keeps them.
        const std::vector<ESM::RefId>& getNotes() const { return mNotes; }

        /// \a text with its `&name;` aliases replaced as the interface does.
        std::string expandAliases(std::string_view text) const;

        /// One frame: open the next box when none is up, collect the answer
        /// of one that closed, and advance the notifications.
        void update(float duration);

        /// A new game: no boxes, no answers, no notifications, no notes.
        void clear();

        const ::FalloutMessages::MessageBoxQueue& getMessageBoxes() const { return mBoxes; }
        const ::FalloutMessages::NotificationQueue& getNotifications() const { return mNotifications; }
        std::string describe() const;

    private:
        FalloutMessagePresenter* presenter();
        std::string describeRequester(const ESM::RefId& requester) const;

        FalloutScripts& mScripts;
        std::unique_ptr<FalloutMessagePresenter> mPresenter;
        bool mPresenterTried = false;
        ::FalloutMessages::MessageBoxQueue mBoxes;
        ::FalloutMessages::NotificationQueue mNotifications;
        /// The box the presenter shows, if any.
        bool mBoxShown = false;
        std::vector<ESM::RefId> mNotes;
    };
}

#endif
