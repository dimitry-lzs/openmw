#ifndef OPENMW_COMPONENTS_TESTHARNESS_SCRIPT_H
#define OPENMW_COMPONENTS_TESTHARNESS_SCRIPT_H

#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace TestHarness
{
    /// Write the frame as it is presented to this file; the extension chooses the format.
    struct TakeShot
    {
        std::filesystem::path mPath;
    };

    /// A key by the name SDL gives its place on the keyboard ("W", "Escape", "Left Shift", "`"), whatever the
    /// layout in use prints on it.
    struct PressKey
    {
        std::string mKey;
        bool mPressed;
    };

    /// Relative mouse motion, in pixels.
    struct MoveMouse
    {
        int mX;
        int mY;
    };

    /// 0 left, 1 right, 2 middle.
    struct PressMouseButton
    {
        int mButton;
        bool mPressed;
    };

    /// Text as a keyboard would enter it into whatever has the focus.
    struct EnterText
    {
        std::string mText;
    };

    /// A line for the console, run without opening it.
    struct RunConsoleCommand
    {
        std::string mCommand;
    };

    struct Quit
    {
    };

    using Action = std::variant<TakeShot, PressKey, MoveMouse, PressMouseButton, EnterText, RunConsoleCommand, Quit>;

    /// What a test script asks for, frame by frame. A script is lines of text, each a command and the frame it
    /// falls on, counted from 1 for the first frame of the running game:
    ///
    ///     shot <frame> <file>                       the frame, to a file
    ///     film <first> <last> <every> <directory>   a shot every so many frames: frame-<number>.jpg
    ///     key <frame> <frames> <key>                a key held for so many frames
    ///     mouse <frame> <frames> <dx> <dy> [mask]   the mouse moved by that much each frame, with the buttons of
    ///                                               the mask held (1 left, 2 right, 4 middle)
    ///     type <frame> <text>                       text entered, then Return
    ///     console <frame> <command>                 a console command
    ///     quit <frame>
    ///     step <seconds>                            every frame advances the game by exactly this much, and the
    ///                                               game does not wait between frames
    ///
    /// Blank lines and lines that begin with # are skipped. The commands and their order of arguments are those of
    /// the harness of the reference project this one was modelled on; film and step are additions.
    class Script
    {
    public:
        /// @throws std::runtime_error that names the line, for a line that cannot be carried out as written.
        static Script parse(std::istream& stream);

        /// What falls on this frame, in the order of the script.
        const std::vector<Action>& getActions(std::uint64_t frame) const;

        std::optional<double> getStep() const { return mStep; }

        /// The last frame anything falls on; 0 for a script that asks for nothing.
        std::uint64_t getLastFrame() const;

        bool empty() const { return mActions.empty(); }

    private:
        std::map<std::uint64_t, std::vector<Action>> mActions;
        std::optional<double> mStep;
    };
}

#endif
