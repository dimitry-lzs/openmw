#ifndef OPENMW_COMPONENTS_FALLOUTMESSAGES_MESSAGETEXT_H
#define OPENMW_COMPONENTS_FALLOUTMESSAGES_MESSAGETEXT_H

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/// The text rules of FNV messages: how ShowMessage fills a message's
/// variables in, how the interface replaces `&name;` aliases, and which
/// buttons a message box offers. Nothing here knows the engine.
namespace FalloutMessages
{
    /// The most variables ShowMessage takes: the game's compiler refuses a
    /// message whose text asks for ten or more.
    constexpr std::size_t sMaxVariables = 9;
    /// The most buttons a message box shows.
    constexpr std::size_t sMaxButtons = 10;

    /// How many variables a ShowMessage of a message with \a text takes:
    /// every `%` that is not part of `%%`, as the game's compiler counts them.
    std::size_t countVariables(std::string_view text);

    /// \a text with its printf conversions filled from \a values in order
    /// (a missing value is 0). Number conversions (f e g a, d i u o x c)
    /// format as printf does; anything else is kept as written rather than
    /// handed to printf, and still takes its value so the ones after it line
    /// up. `%%` is a percent sign.
    std::string formatText(std::string_view text, std::span<const double> values);

    /// What an alias stands for. \a name is the alias without `&`, `-` and
    /// `;`; \a push is false when it was written `&-name;` (a control named
    /// without "push"). nullopt: not an alias, and the text is kept.
    using AliasResolver = std::function<std::optional<std::string>(std::string_view name, bool push)>;

    /// \a text with every `&name;` and `&-name;` the resolver knows replaced.
    std::string expandAliases(std::string_view text, const AliasResolver& resolve);

    /// One of the 28 controls a text can name (`&sUActnJump;`).
    struct Control
    {
        /// The game setting naming it, e.g. "sUActnJump".
        std::string_view mSetting;
        /// The key the original binds it to on a PC by default.
        std::string_view mDefaultKey;
        /// A trigger on a pad reads "pull"; nothing on a PC does.
        bool mTrigger = false;
    };

    std::span<const Control> getControls();
    /// The control a setting name names, case-insensitively; null if none.
    const Control* findControl(std::string_view setting);
    /// How the interface words a control: "push Space", or "Space" without
    /// the push. An empty key reads "<NOT BOUND>".
    std::string describeControl(std::string_view key, bool push, bool trigger = false);

    /// A button label as shown: the first `&` marks the next letter as the
    /// button's hotkey and is not drawn.
    std::string stripHotkey(std::string_view label);

    /// The buttons a message box shows, each with its index in the message's
    /// own list -- what GetButtonPressed answers. A button whose conditions
    /// fail is not shown but keeps its place, so the indices after it do not
    /// move. With no button shown, the box has one "OK" button answering 0.
    struct ShownButton
    {
        std::string mLabel;
        std::size_t mIndex = 0;
    };

    std::vector<ShownButton> chooseButtons(
        std::span<const std::string> labels, const std::function<bool(std::size_t index)>& offered);
}

#endif
