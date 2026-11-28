#include "falloutmessages.hpp"

#include <algorithm>
#include <cstdio>

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadglob.hpp>
#include <components/esm4/loadgmst.hpp>
#include <components/esm4/loadmesg.hpp>
#include <components/esm4/loadnote.hpp>
#include <components/falloutmessages/messagetext.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/inputmanager.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwgui/falloutmessagepresenter.hpp"

#include "../mwinput/actions.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"

#include "falloutconditions.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    namespace
    {
        namespace Text = ::FalloutMessages;

        /// The HUD's icon for a notification that names none: the neutral
        /// Vault Boy.
        constexpr std::string_view sNeutralIcon = "Interface\\Icons\\Message Icons\\glow_message_vaultboy_neutral.dds";

        /// The engine action a control of the original corresponds to, or -1
        /// when the engine has none (block, VATS, grab, ammo swap).
        int engineAction(std::string_view setting)
        {
            using namespace MWInput;
            struct Pair
            {
                std::string_view mSetting;
                int mAction;
            };
            static constexpr Pair sPairs[] = {
                { "sUActnForward", A_MoveForward },
                { "sUActnBack", A_MoveBackward },
                { "sUActnSldleft", A_MoveLeft },
                { "sUActnSldright", A_MoveRight },
                { "sUActnUse", A_Use },
                { "sUActnActivate", A_Activate },
                { "sUActnRdyitem", A_ToggleWeapon },
                { "sUActnCrouch", A_Sneak },
                { "sUActnRun", A_Run },
                { "sUActnTogglerun", A_AlwaysRun },
                { "sUActnAutomove", A_AutoMove },
                { "sUActnJump", A_Jump },
                { "sUActnTogglepov", A_TogglePOV },
                { "sUActnMenumode", A_Inventory },
                { "sUActnRestmenu", A_Rest },
                { "sUActnHotKey1", A_QuickKey1 },
                { "sUActnHotKey3", A_QuickKey3 },
                { "sUActnHotKey4", A_QuickKey4 },
                { "sUActnHotKey5", A_QuickKey5 },
                { "sUActnHotKey6", A_QuickKey6 },
                { "sUActnHotKey7", A_QuickKey7 },
                { "sUActnHotKey8", A_QuickKey8 },
                { "sUActnQuicksave", A_QuickSave },
                { "sUActnQuickload", A_QuickLoad },
            };
            for (const Pair& pair : sPairs)
                if (Misc::StringUtils::ciEqual(pair.mSetting, setting))
                    return pair.mAction;
            return -1;
        }

        std::string formatGameSetting(const ESM4::GameSetting& setting)
        {
            if (const std::string* text = std::get_if<std::string>(&setting.mData))
                return *text;
            if (const std::int32_t* value = std::get_if<std::int32_t>(&setting.mData))
                return std::to_string(*value);
            if (const std::uint32_t* value = std::get_if<std::uint32_t>(&setting.mData))
                return std::to_string(*value);
            // The original prints a float setting with "%i", handing printf a
            // double where it reads an int -- garbage. The whole number is
            // what was meant.
            if (const float* value = std::get_if<float>(&setting.mData))
                return std::to_string(static_cast<int>(*value));
            if (const bool* value = std::get_if<bool>(&setting.mData))
                return *value ? "&true;" : "&false;";
            return {};
        }
    }

    FalloutMessageRuntime::FalloutMessageRuntime(FalloutScripts& scripts)
        : mScripts(scripts)
    {
    }

    FalloutMessageRuntime::~FalloutMessageRuntime() = default;

    void FalloutMessageRuntime::setPresenter(std::unique_ptr<FalloutMessagePresenter> presenter)
    {
        mPresenter = std::move(presenter);
        mPresenterTried = true;
        mBoxShown = false;
    }

    FalloutMessagePresenter* FalloutMessageRuntime::presenter()
    {
        if (!mPresenterTried)
        {
            mPresenterTried = true;
            if (MWBase::Environment::get().getWindowManager() != nullptr)
                mPresenter = MWGui::createFalloutMessagePresenter();
        }
        return mPresenter.get();
    }

    std::string FalloutMessageRuntime::expandAliases(std::string_view text) const
    {
        const MWWorld::ESMStore& store = mScripts.getStore();
        return Text::expandAliases(text, [&](std::string_view name, bool push) -> std::optional<std::string> {
            // A control: the key the engine binds the same action to, or the
            // original's default where the engine has no such action.
            if (const Text::Control* control = Text::findControl(name))
            {
                std::string key;
                const int action = engineAction(control->mSetting);
                if (action >= 0)
                    if (const MWBase::InputManager* input = MWBase::Environment::get().getInputManager())
                        key = input->getActionKeyBindingName(action);
                if (key.empty())
                    key = control->mDefaultKey;
                return Text::describeControl(key, push, control->mTrigger);
            }
            // A global: two decimals for a float, a whole number otherwise.
            const ESM::RefId record = mScripts.resolveName(name);
            if (!record.empty())
            {
                if (const ESM4::GlobalVariable* global = store.get<ESM4::GlobalVariable>().search(record))
                {
                    const float value = mScripts.getGlobal(record).value_or(global->mValue);
                    if (mScripts.getGlobalType(name) == 'f')
                    {
                        char buffer[64];
                        std::snprintf(buffer, sizeof(buffer), "%.2f", value);
                        return std::string(buffer);
                    }
                    return std::to_string(static_cast<int>(value));
                }
            }
            if (Misc::StringUtils::ciEqual(name, "PCName"))
            {
                const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
                return std::string(player.getClass().getName(player));
            }
            // A game setting, by its name (the text's case need not match).
            for (const ESM4::GameSetting& setting : store.get<ESM4::GameSetting>())
                if (Misc::StringUtils::ciEqual(setting.mEditorId, name))
                    return formatGameSetting(setting);
            return std::nullopt;
        });
    }

    FalloutMessageRuntime::Shown FalloutMessageRuntime::showMessage(const ESM::RefId& messageId,
        std::span<const double> values, const ESM::RefId& requester, std::optional<int> duration)
    {
        Shown shown;
        const ESM4::Message* message = mScripts.getStore().get<ESM4::Message>().search(messageId);
        if (message == nullptr)
        {
            Log(Debug::Warning) << "Fallout ShowMessage: " << messageId << " is not a message";
            return shown;
        }
        shown.mFound = true;
        shown.mMessageBox = message->isMessageBox();
        // printf first, then the interface's aliases as it draws the text.
        shown.mText = expandAliases(Text::formatText(message->mDescription, values));

        if (duration)
            Log(Debug::Verbose) << "Fallout ShowMessage " << message->mEditorId << ": duration " << *duration
                                << " given; the message's own " << message->mDisplayTime << " s is used";

        if (message->isMessageBox())
        {
            ::FalloutMessages::MessageBoxRequest request;
            request.mMessage = messageId;
            request.mName = message->mEditorId;
            request.mRequester = requester;
            request.mTitle = expandAliases(message->mFullName);
            request.mText = shown.mText;

            // Each button is offered when its conditions hold of the player,
            // with no target, as the game tests them.
            std::vector<std::string> labels;
            for (const ESM4::MessageButton& button : message->mButtons)
                labels.push_back(expandAliases(button.mText));
            const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
            request.mButtons = Text::chooseButtons(labels, [&](std::size_t index) {
                const std::vector<ESM4::Condition>& conditions = message->mButtons[index].mConditions;
                return conditions.empty() || mScripts.getConditions().evaluate(conditions, player, {}).mValue;
            });

            std::string buttons;
            for (const Text::ShownButton& button : request.mButtons)
                buttons += (buttons.empty() ? "" : " ") + std::to_string(button.mIndex) + ":'" + button.mLabel + "'";
            Log(Debug::Info) << "Fallout message box " << message->mEditorId << " for " << describeRequester(requester)
                             << ": '" << request.mTitle << "' '" << shown.mText << "' buttons [" << buttons << "] of "
                             << message->mButtons.size() << ", " << mBoxes.size() << " waiting before it";
            mBoxes.push(std::move(request));
            return shown;
        }

        if (shown.mText.empty())
            return shown;
        Log(Debug::Info) << "Fallout notification " << message->mEditorId << " for " << describeRequester(requester)
                         << ": '" << shown.mText << "' for " << message->mDisplayTime << " s";
        // The menu icon (INAM, a MICN) is not loaded yet, so every message
        // gets the neutral Vault Boy a message without an icon gets.
        notify({ shown.mText, {}, {}, static_cast<float>(message->mDisplayTime) });
        return shown;
    }

    int FalloutMessageRuntime::getButtonPressed(const ESM::RefId& requester)
    {
        const int pressed = mBoxes.takeButtonPressed(requester);
        if (pressed >= 0)
            Log(Debug::Info) << "Fallout GetButtonPressed for " << describeRequester(requester) << ": " << pressed;
        return pressed;
    }

    bool FalloutMessageRuntime::pressButton(std::size_t index)
    {
        const ::FalloutMessages::MessageBoxRequest* front = mBoxes.getFront();
        if (front == nullptr)
            return false;
        // Through the box on the screen when there is one, so the press takes
        // the path a click does; straight to the queue when there is no GUI.
        for (std::size_t position = 0; position < front->mButtons.size(); ++position)
        {
            if (front->mButtons[position].mIndex != index)
                continue;
            if (mBoxShown && presenter() != nullptr)
                return presenter()->pressButton(position);
            Log(Debug::Info) << "Fallout message box answered: button " << index << " (no box on the screen)";
            return mBoxes.answer(index);
        }
        return false;
    }

    void FalloutMessageRuntime::notify(::FalloutMessages::Notification notification, bool moveToHead)
    {
        // A notification naming no icon gets the HUD's neutral Vault Boy, as
        // every caller of the original's that passes none does.
        if (notification.mIcon.empty())
            notification.mIcon = sNeutralIcon;
        Log(Debug::Verbose) << "Fallout notification queued: '" << notification.mText << "'";
        mNotifications.push(std::move(notification), moveToHead);
    }

    bool FalloutMessageRuntime::addNote(const ESM::RefId& noteId)
    {
        const ESM4::Note* note = mScripts.getStore().get<ESM4::Note>().search(noteId);
        if (note == nullptr)
        {
            Log(Debug::Warning) << "Fallout AddNote: " << noteId << " is not a note";
            return false;
        }
        if (hasNote(noteId))
            return false;
        mNotes.insert(mNotes.begin(), noteId);
        // The original's line, in the corner for two seconds, with the
        // UIItemGenericUp sound (not played: no FNV interface sounds yet).
        const std::string text = "Note Added: " + note->mFullName;
        Log(Debug::Info) << "Fallout note added: " << note->mEditorId << " '" << note->mFullName << "'";
        notify({ text, {}, "UIItemGenericUp", ::FalloutMessages::sDefaultNotificationSeconds });
        return true;
    }

    bool FalloutMessageRuntime::removeNote(const ESM::RefId& noteId)
    {
        const auto found = std::find(mNotes.begin(), mNotes.end(), noteId);
        if (found == mNotes.end())
            return false;
        mNotes.erase(found);
        Log(Debug::Info) << "Fallout note removed: " << noteId;
        return true;
    }

    bool FalloutMessageRuntime::hasNote(const ESM::RefId& noteId) const
    {
        return std::find(mNotes.begin(), mNotes.end(), noteId) != mNotes.end();
    }

    void FalloutMessageRuntime::update(float duration)
    {
        FalloutMessagePresenter* gui = presenter();

        if (mBoxShown && gui != nullptr && !gui->isMessageBoxOpen())
        {
            mBoxShown = false;
            const std::optional<std::size_t> position = gui->takePressedButton();
            const ::FalloutMessages::MessageBoxRequest* front = mBoxes.getFront();
            if (front != nullptr && position && *position < front->mButtons.size())
            {
                const std::size_t index = front->mButtons[*position].mIndex;
                Log(Debug::Info) << "Fallout message box " << front->mName << " answered: button " << index << " '"
                                 << front->mButtons[*position].mLabel << "' for "
                                 << describeRequester(front->mRequester);
                mBoxes.answer(index);
            }
            else if (front != nullptr)
            {
                // Closed by something else (a new game, the console): the
                // box is gone and nothing was chosen.
                Log(Debug::Warning) << "Fallout message box " << front->mName << " closed without an answer";
                mBoxes.dropFront();
            }
        }

        if (!mBoxShown && gui != nullptr && !gui->isMessageBoxOpen())
        {
            if (const ::FalloutMessages::MessageBoxRequest* front = mBoxes.getFront())
            {
                gui->showMessageBox(*front);
                mBoxShown = true;
            }
        }

        mNotifications.update(duration);
        if (mNotifications.takeChanged() && gui != nullptr)
        {
            const ::FalloutMessages::Notification* current = mNotifications.getCurrent();
            if (current != nullptr)
                Log(Debug::Info) << "Fallout notification on screen: '" << current->mText << "' for "
                                 << current->mSeconds << " s";
            gui->showNotification(current);
        }
    }

    void FalloutMessageRuntime::clear()
    {
        mBoxes.clear();
        mNotifications.clear();
        mNotes.clear();
        mBoxShown = false;
        if (mPresenter != nullptr)
            mPresenter->showNotification(nullptr);
        mNotifications.takeChanged();
    }

    std::string FalloutMessageRuntime::describeRequester(const ESM::RefId& requester) const
    {
        return requester.toDebugString();
    }

    std::string FalloutMessageRuntime::describe() const
    {
        std::string out = std::to_string(mBoxes.size()) + " message boxes waiting";
        if (const ::FalloutMessages::MessageBoxRequest* front = mBoxes.getFront())
            out += " (open: " + front->mName + ")";
        out += ", " + std::to_string(mNotifications.size()) + " notifications queued, " + std::to_string(mNotes.size())
            + " notes known";
        return out;
    }
}
