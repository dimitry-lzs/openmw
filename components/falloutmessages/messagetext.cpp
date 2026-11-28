#include "messagetext.hpp"

#include <array>
#include <cstdio>

#include <components/misc/strings/algorithm.hpp>

namespace FalloutMessages
{
    namespace
    {
        bool isFlag(char c)
        {
            return c == '-' || c == '+' || c == ' ' || c == '#' || c == '0';
        }

        bool isDigit(char c)
        {
            return c >= '0' && c <= '9';
        }

        /// The controls in the order the original numbers them, with its
        /// default PC keyboard binding for each.
        constexpr std::array<Control, 28> sControls = { {
            { "sUActnForward", "W" },
            { "sUActnBack", "S" },
            { "sUActnSldleft", "A" },
            { "sUActnSldright", "D" },
            { "sUActnUse", "Mouse1" },
            { "sUActnActivate", "E" },
            { "sUActnBlock", "Mouse2" },
            { "sUActnRdyitem", "R" },
            { "sUActnCrouch", "L-Ctrl" },
            { "sUActnRun", "L-Shift" },
            { "sUActnTogglerun", "Caps Lock" },
            { "sUActnAutomove", "Q" },
            { "sUActnJump", "Space" },
            { "sUActnTogglepov", "F" },
            { "sUActnMenumode", "Tab" },
            { "sUActnRestmenu", "T" },
            { "sUActnVats", "V" },
            { "sUActnHotKey1", "1" },
            { "sUActnAMmoSwap", "2" },
            { "sUActnHotKey3", "3" },
            { "sUActnHotKey4", "4" },
            { "sUActnHotKey5", "5" },
            { "sUActnHotKey6", "6" },
            { "sUActnHotKey7", "7" },
            { "sUActnHotKey8", "8" },
            { "sUActnQuicksave", "F5" },
            { "sUActnQuickload", "F9" },
            { "sUActnGrab", "Z" },
        } };
    }

    std::size_t countVariables(std::string_view text)
    {
        std::size_t count = 0;
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] != '%')
                continue;
            if (i + 1 < text.size() && text[i + 1] == '%')
                ++i;
            else
                ++count;
        }
        return count;
    }

    std::string formatText(std::string_view text, std::span<const double> values)
    {
        std::string out;
        out.reserve(text.size());
        std::size_t next = 0;
        std::size_t i = 0;
        while (i < text.size())
        {
            if (text[i] != '%')
            {
                out += text[i++];
                continue;
            }
            if (i + 1 < text.size() && text[i + 1] == '%')
            {
                out += '%';
                i += 2;
                continue;
            }

            // %[flags][width][.precision][length]conversion
            const std::size_t start = i++;
            while (i < text.size() && isFlag(text[i]))
                ++i;
            while (i < text.size() && isDigit(text[i]))
                ++i;
            if (i < text.size() && text[i] == '.')
            {
                ++i;
                while (i < text.size() && isDigit(text[i]))
                    ++i;
            }
            const std::size_t lengthStart = i;
            while (i < text.size() && (text[i] == 'h' || text[i] == 'l' || text[i] == 'L'))
                ++i;

            const double value = next < values.size() ? values[next] : 0.0;
            ++next;

            if (i >= text.size())
            {
                out.append(text.substr(start));
                break;
            }
            const char conversion = text[i++];
            // The spec without its length modifier, which the cast below
            // makes unnecessary.
            std::string spec(text.substr(start, lengthStart - start));
            std::array<char, 512> buffer{};
            int written = -1;
            switch (conversion)
            {
                case 'f':
                case 'F':
                case 'e':
                case 'E':
                case 'g':
                case 'G':
                case 'a':
                case 'A':
                    spec += conversion;
                    written = std::snprintf(buffer.data(), buffer.size(), spec.c_str(), value);
                    break;
                case 'd':
                case 'i':
                    spec += "lld";
                    written = std::snprintf(buffer.data(), buffer.size(), spec.c_str(), static_cast<long long>(value));
                    break;
                case 'u':
                case 'o':
                case 'x':
                case 'X':
                    spec += "ll";
                    spec += conversion;
                    written = std::snprintf(buffer.data(), buffer.size(), spec.c_str(),
                        static_cast<unsigned long long>(static_cast<long long>(value)));
                    break;
                case 'c':
                    spec += 'c';
                    written = std::snprintf(buffer.data(), buffer.size(), spec.c_str(), static_cast<int>(value));
                    break;
                default:
                    break;
            }
            if (written < 0)
                out.append(text.substr(start, i - start));
            else
                out.append(buffer.data(), std::min<std::size_t>(static_cast<std::size_t>(written), buffer.size() - 1));
        }
        return out;
    }

    std::string expandAliases(std::string_view text, const AliasResolver& resolve)
    {
        std::string out;
        out.reserve(text.size());
        std::size_t i = 0;
        while (i < text.size())
        {
            if (text[i] != '&')
            {
                out += text[i++];
                continue;
            }
            std::size_t nameStart = i + 1;
            bool push = true;
            if (nameStart < text.size() && text[nameStart] == '-')
            {
                push = false;
                ++nameStart;
            }
            std::size_t end = nameStart;
            while (end < text.size() && text[end] != ';' && text[end] != '\n' && text[end] != '\r' && text[end] != '&'
                && end - nameStart < 127)
                ++end;
            if (end >= text.size() || text[end] != ';' || end == nameStart)
            {
                out += text[i++];
                continue;
            }
            const std::optional<std::string> replacement = resolve(text.substr(nameStart, end - nameStart), push);
            if (!replacement)
            {
                out += text[i++];
                continue;
            }
            out += *replacement;
            i = end + 1;
        }
        return out;
    }

    std::span<const Control> getControls()
    {
        return sControls;
    }

    const Control* findControl(std::string_view setting)
    {
        for (const Control& control : sControls)
            if (Misc::StringUtils::ciEqual(control.mSetting, setting))
                return &control;
        return nullptr;
    }

    std::string describeControl(std::string_view key, bool push, bool trigger)
    {
        std::string name = key.empty() ? std::string("<NOT BOUND>") : std::string(key);
        if (!push)
            return name;
        return std::string(trigger ? "pull " : "push ") + name;
    }

    std::string stripHotkey(std::string_view label)
    {
        std::string out(label);
        const std::size_t ampersand = out.find('&');
        if (ampersand != std::string::npos)
            out.erase(ampersand, 1);
        return out;
    }

    std::vector<ShownButton> chooseButtons(
        std::span<const std::string> labels, const std::function<bool(std::size_t index)>& offered)
    {
        std::vector<ShownButton> shown;
        // The game's message menu takes ten buttons and ignores the rest.
        for (std::size_t index = 0; index < labels.size() && index < sMaxButtons; ++index)
            if (offered(index))
                shown.push_back({ stripHotkey(labels[index]), index });
        if (shown.empty())
            shown.push_back({ "OK", 0 });
        return shown;
    }
}
