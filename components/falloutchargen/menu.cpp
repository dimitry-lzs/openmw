#include "menu.hpp"

#include <cctype>
#include <charconv>
#include <cstdio>

namespace FalloutChargen
{
    namespace
    {
        bool ciEqual(std::string_view a, std::string_view b)
        {
            if (a.size() != b.size())
                return false;
            for (std::size_t i = 0; i < a.size(); ++i)
                if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
                    return false;
            return true;
        }

        /// The number of %d conversions, or nullopt when there is another one.
        std::optional<int> countIntegerConversions(std::string_view format)
        {
            int count = 0;
            for (std::size_t i = 0; i < format.size(); ++i)
            {
                if (format[i] != '%')
                    continue;
                if (i + 1 < format.size() && format[i + 1] == '%')
                {
                    ++i;
                    continue;
                }
                if (i + 1 < format.size() && format[i + 1] == 'd')
                {
                    ++count;
                    ++i;
                    continue;
                }
                return std::nullopt;
            }
            return count;
        }
    }

    std::string formatCount(std::string_view format, int first, std::optional<int> second)
    {
        const std::optional<int> conversions = countIntegerConversions(format);
        if (!conversions || *conversions > (second ? 2 : 1))
            return std::string(format);
        const std::string pattern(format);
        char buffer[256];
        if (second)
            std::snprintf(buffer, sizeof(buffer), pattern.c_str(), first, *second);
        else
            std::snprintf(buffer, sizeof(buffer), pattern.c_str(), first);
        return buffer;
    }

    bool Menu::press(ButtonAction action)
    {
        switch (action)
        {
            case ButtonAction::Confirm:
                return confirm();
            case ButtonAction::Reset:
                return reset();
            case ButtonAction::Back:
                return back();
            case ButtonAction::Cancel:
                return cancel();
        }
        return false;
    }

    std::optional<std::size_t> findRow(const View& view, std::string_view name)
    {
        for (std::size_t i = 0; i < view.mRows.size(); ++i)
            if (ciEqual(view.mRows[i].mLabel, name))
                return i;
        // Labels without their spaces, for a console argument: EnergyWeapons.
        for (std::size_t i = 0; i < view.mRows.size(); ++i)
        {
            std::string compact;
            for (const char c : view.mRows[i].mLabel)
                if (c != ' ')
                    compact += c;
            if (ciEqual(compact, name))
                return i;
        }
        std::size_t index = 0;
        const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), index);
        if (error == std::errc() && end == name.data() + name.size() && index < view.mRows.size())
            return index;
        return std::nullopt;
    }

    std::string describe(const View& view)
    {
        std::string out = "menu " + std::to_string(view.mMenuId) + " '" + view.mTitle + "'";
        if (!view.mCounter.empty())
            out += " [" + view.mCounter + "]";
        if (view.mText)
            out += " text '" + *view.mText + "'";
        for (std::size_t i = 0; i < view.mRows.size(); ++i)
        {
            const Row& row = view.mRows[i];
            out += "\n  " + std::to_string(i) + " " + (row.mSelected ? "[x] " : (row.mSelectable ? "[ ] " : ""))
                + row.mLabel;
            if (!row.mValue.empty())
                out += " = " + row.mValue;
            if (row.mUnavailable)
                out += " (unavailable)";
            if (row.mAdjustable)
                out += std::string(" ") + (row.mCanDecrease ? "-" : " ") + (row.mCanIncrease ? "+" : " ");
        }
        for (const Button& button : view.mButtons)
            out += "\n  <" + button.mLabel + (button.mEnabled ? "" : " (disabled)") + ">";
        return out;
    }
}
