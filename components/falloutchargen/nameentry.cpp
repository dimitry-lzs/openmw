#include "nameentry.hpp"

#include <utility>

namespace FalloutChargen
{
    bool isValidPlayerName(std::string_view name)
    {
        bool printable = false;
        for (const char c : name)
        {
            const unsigned char byte = static_cast<unsigned char>(c);
            if (c == '\\' || c == '~' || byte < 0x20 || byte == 0x7f)
                return false;
            if (c != ' ')
                printable = true;
        }
        return printable;
    }

    NameEntry::NameEntry(std::string current, Texts texts)
        : mText(std::move(current))
        , mTexts(std::move(texts))
    {
    }

    View NameEntry::view() const
    {
        View view;
        view.mMenuId = getMenuId();
        view.mTitle = mTexts.mEnterName;
        view.mText = mText;
        view.mButtons.push_back({ "OK", ButtonAction::Confirm, isValidPlayerName(mText) });
        view.mButtons.push_back({ "Cancel", ButtonAction::Cancel, true });
        return view;
    }

    bool NameEntry::setText(std::string_view text)
    {
        if (mOutcome != Outcome::Open)
            return false;
        mText = text;
        return true;
    }

    bool NameEntry::confirm()
    {
        if (mOutcome != Outcome::Open || !isValidPlayerName(mText))
            return false;
        mOutcome = Outcome::Done;
        return true;
    }

    bool NameEntry::cancel()
    {
        if (mOutcome != Outcome::Open)
            return false;
        mOutcome = Outcome::Cancelled;
        return true;
    }
}
