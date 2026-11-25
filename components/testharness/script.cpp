#include "script.hpp"

#include <cstdio>
#include <istream>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace TestHarness
{
    namespace
    {
        constexpr std::string_view sWhitespace = " \t\r\n";

        std::string_view trim(std::string_view value)
        {
            const std::size_t first = value.find_first_not_of(sWhitespace);
            if (first == std::string_view::npos)
                return {};
            const std::size_t last = value.find_last_not_of(sWhitespace);
            return value.substr(first, last - first + 1);
        }

        /// The words of a line, taken one at a time; what is left can be taken whole.
        class Words
        {
        public:
            explicit Words(std::string_view line)
                : mRest(trim(line))
            {
            }

            std::string_view next()
            {
                const std::size_t end = mRest.find_first_of(sWhitespace);
                const std::string_view word = mRest.substr(0, end);
                mRest = end == std::string_view::npos ? std::string_view() : trim(mRest.substr(end));
                return word;
            }

            std::string_view rest() const { return mRest; }

        private:
            std::string_view mRest;
        };

        template <class T>
        T number(std::string_view word, std::string_view what)
        {
            T value{};
            std::istringstream stream{ std::string(word) };
            stream >> value;
            if (word.empty() || stream.fail() || !stream.eof() || word.front() == '+')
                throw std::runtime_error(std::string(what) + " is not a number: '" + std::string(word) + "'");
            return value;
        }

        /// At 60 frames to the second this is nineteen days: no run gets there, and nothing below has to mind
        /// whether a frame number plus a few still fits.
        constexpr std::uint64_t sLastFrame = 100'000'000;

        /// How many frames one command may put something on (a film's shots, a motion's frames).
        constexpr std::uint64_t sMostFramesOfOneCommand = 100'000;

        std::uint64_t reachable(std::uint64_t frame)
        {
            if (frame > sLastFrame)
                throw std::runtime_error("no run reaches frame " + std::to_string(frame)
                    + " (the last one a script may name is " + std::to_string(sLastFrame) + ")");
            return frame;
        }

        std::uint64_t frameNumber(std::string_view word)
        {
            if (!word.empty() && word.front() == '-')
                throw std::runtime_error("a frame number cannot be negative: '" + std::string(word) + "'");
            const std::uint64_t frame = number<std::uint64_t>(word, "the frame");
            if (frame == 0)
                throw std::runtime_error("frames are counted from 1");
            return reachable(frame);
        }

        /// The frame so many frames after another, when a run can reach it.
        std::uint64_t frameAfter(std::uint64_t frame, std::uint64_t frames)
        {
            if (frames > sLastFrame)
                throw std::runtime_error("no run lasts " + std::to_string(frames) + " frames");
            return reachable(frame + frames);
        }

        std::uint64_t frameCount(std::string_view word)
        {
            if (!word.empty() && word.front() == '-')
                throw std::runtime_error("a number of frames cannot be negative: '" + std::string(word) + "'");
            return number<std::uint64_t>(word, "the number of frames");
        }

        std::string text(std::string_view rest, std::string_view what)
        {
            if (rest.empty())
                throw std::runtime_error(std::string(what) + " is missing");
            return std::string(rest);
        }
    }

    Script Script::parse(std::istream& stream)
    {
        Script script;
        std::string line;
        std::size_t lineNumber = 0;
        while (std::getline(stream, line))
        {
            ++lineNumber;
            Words words(line);
            const std::string_view command = words.next();
            if (command.empty() || command.front() == '#')
                continue;
            try
            {
                if (command == "step")
                {
                    if (script.mStep.has_value())
                        throw std::runtime_error("the step is given twice");
                    const double step = number<double>(words.next(), "the step");
                    if (!(step > 0))
                        throw std::runtime_error("the step has to be more than nothing");
                    if (!words.rest().empty())
                        throw std::runtime_error("unexpected '" + std::string(words.rest()) + "'");
                    script.mStep = step;
                    continue;
                }

                const std::uint64_t frame = frameNumber(words.next());
                std::vector<Action>& actions = script.mActions[frame];
                if (command == "shot")
                    actions.emplace_back(TakeShot{ text(words.rest(), "the file") });
                else if (command == "film")
                {
                    const std::uint64_t last = frameNumber(words.next());
                    const std::uint64_t every = frameCount(words.next());
                    const std::filesystem::path directory = text(words.rest(), "the directory");
                    if (last < frame)
                        throw std::runtime_error("the film ends before it begins");
                    if (every == 0)
                        throw std::runtime_error("a film needs at least one frame between its shots");
                    if ((last - frame) / every >= sMostFramesOfOneCommand)
                        throw std::runtime_error("a film of more than " + std::to_string(sMostFramesOfOneCommand)
                            + " shots: take it in parts");
                    const std::uint64_t shots = (last - frame) / every + 1;
                    for (std::uint64_t index = 0; index < shots; ++index)
                    {
                        const std::uint64_t shot = frame + index * every;
                        char name[32];
                        std::snprintf(name, sizeof(name), "frame-%06llu.jpg", static_cast<unsigned long long>(shot));
                        script.mActions[shot].emplace_back(TakeShot{ directory / name });
                    }
                }
                else if (command == "key")
                {
                    const std::uint64_t frames = frameCount(words.next());
                    const std::string key = text(words.rest(), "the key");
                    const std::uint64_t released = frameAfter(frame, frames == 0 ? 1 : frames);
                    actions.emplace_back(PressKey{ key, true });
                    script.mActions[released].emplace_back(PressKey{ key, false });
                }
                else if (command == "mouse")
                {
                    const std::uint64_t frames = frameCount(words.next());
                    const int x = number<int>(words.next(), "the motion along x");
                    const int y = number<int>(words.next(), "the motion along y");
                    const std::string_view maskWord = words.next();
                    const int mask = maskWord.empty() ? 0 : number<int>(maskWord, "the button mask");
                    if (!words.rest().empty())
                        throw std::runtime_error("unexpected '" + std::string(words.rest()) + "'");
                    const std::uint64_t held = frames == 0 ? 1 : frames;
                    if (held > sMostFramesOfOneCommand)
                        throw std::runtime_error("a motion of more than " + std::to_string(sMostFramesOfOneCommand)
                            + " frames: give it in parts");
                    const std::uint64_t released = frameAfter(frame, held);
                    for (int button = 0; button < 3; ++button)
                    {
                        if ((mask & (1 << button)) == 0)
                            continue;
                        script.mActions[frame].emplace_back(PressMouseButton{ button, true });
                        script.mActions[released].emplace_back(PressMouseButton{ button, false });
                    }
                    if (x != 0 || y != 0)
                        for (std::uint64_t moved = frame; moved < frame + held; ++moved)
                            script.mActions[moved].emplace_back(MoveMouse{ x, y });
                }
                else if (command == "type")
                {
                    const std::uint64_t released = frameAfter(frame, 2);
                    actions.emplace_back(EnterText{ text(words.rest(), "the text") });
                    script.mActions[frame + 1].emplace_back(PressKey{ "Return", true });
                    script.mActions[released].emplace_back(PressKey{ "Return", false });
                }
                else if (command == "console")
                    actions.emplace_back(RunConsoleCommand{ text(words.rest(), "the command") });
                else if (command == "quit")
                {
                    if (!words.rest().empty())
                        throw std::runtime_error("unexpected '" + std::string(words.rest()) + "'");
                    actions.emplace_back(Quit{});
                }
                else
                    throw std::runtime_error("unknown command '" + std::string(command) + "'");
            }
            catch (const std::runtime_error& e)
            {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": " + e.what());
            }
        }
        // A frame that was named but given nothing (a mouse that neither moves nor presses) asks for nothing.
        std::erase_if(script.mActions, [](const auto& entry) { return entry.second.empty(); });
        return script;
    }

    const std::vector<Action>& Script::getActions(std::uint64_t frame) const
    {
        static const std::vector<Action> none;
        const auto found = mActions.find(frame);
        return found == mActions.end() ? none : found->second;
    }

    std::uint64_t Script::getLastFrame() const
    {
        return mActions.empty() ? 0 : mActions.rbegin()->first;
    }
}
