#ifndef OPENMW_COMPONENTS_FALLOUTCHARGEN_NAMEENTRY_H
#define OPENMW_COMPONENTS_FALLOUTCHARGEN_NAMEENTRY_H

#include "menu.hpp"

namespace FalloutChargen
{
    /// Is \a name one the original accepts for the player: at least one
    /// character that is not a space, and none it cannot print (a backslash,
    /// a tilde, a control character)?
    bool isValidPlayerName(std::string_view name);

    /// GetPlayerName: the text edit menu (1051). OK keeps a valid name only;
    /// cancelling leaves the player's name as it was.
    class NameEntry final : public Menu
    {
    public:
        NameEntry(std::string current, Texts texts);

        int getMenuId() const override { return TextEditMenuId; }
        View view() const override;
        bool setText(std::string_view text) override;
        bool confirm() override;
        bool cancel() override;

        const std::string& getName() const { return mText; }

    private:
        std::string mText;
        Texts mTexts;
    };
}

#endif
