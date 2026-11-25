#include "testrunner.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

#include <SDL_events.h>
#include <SDL_keyboard.h>
#include <SDL_mouse.h>
#include <SDL_timer.h>
#include <SDL_video.h>

#include <osg/Camera>
#include <osg/Drawable>
#include <osg/Group>
#include <osg/Image>

#include <osgDB/ReaderWriter>
#include <osgDB/Registry>

#include <osgViewer/Viewer>

#include <components/debug/debuglog.hpp>
#include <components/files/conversion.hpp>
#include <components/misc/strings/lower.hpp>

#include "mwbase/statemanager.hpp"
#include "mwbase/windowmanager.hpp"

namespace OMW
{
    namespace
    {
        /// A key is named by its place on the keyboard, as the game's bindings are: what the layout in use
        /// prints on it does not matter.
        SDL_Scancode toScancode(const std::string& name)
        {
            return SDL_GetScancodeFromName(name.c_str());
        }

        std::string getFormat(const std::filesystem::path& path)
        {
            std::string extension = Misc::StringUtils::lowerCase(Files::pathToUnicodeString(path.extension()));
            if (!extension.empty())
                extension.erase(0, 1);
            return extension == "jpeg" ? "jpg" : extension;
        }

        void write(const osg::Image& image, const std::filesystem::path& path)
        {
            const std::string format = getFormat(path);
            osgDB::ReaderWriter* writer = osgDB::Registry::instance()->getReaderWriterForExtension(format);
            if (writer == nullptr)
            {
                Log(Debug::Error) << "Test harness: no writer for the format of " << path;
                return;
            }
            std::ofstream stream(path, std::ios::binary);
            if (!stream)
            {
                Log(Debug::Error) << "Test harness: cannot write " << path;
                return;
            }
            // A film is many frames: the JPEG writer's default of no compression to speak of fills a disk.
            const osg::ref_ptr<osgDB::Options> options = new osgDB::Options("JPEG_QUALITY 90");
            const osgDB::ReaderWriter::WriteResult result = writer->writeImage(image, stream, options);
            if (!result.success())
                Log(Debug::Error) << "Test harness: writing " << path << " failed: " << result.message();
        }
    }

    /// Reads the frame back once everything, the interface included, has been drawn into it.
    class TestRunner::Capture : public osg::Drawable::DrawCallback
    {
    public:
        void request(unsigned viewerFrame, int width, int height, std::filesystem::path path)
        {
            const std::lock_guard<std::mutex> lock(mMutex);
            mPending.push_back(Request{ viewerFrame, width, height, std::move(path) });
            ++mRequested;
        }

        void drawImplementation(osg::RenderInfo& renderInfo, const osg::Drawable* /*drawable*/) const override
        {
            const osg::FrameStamp* stamp = renderInfo.getState()->getFrameStamp();
            const unsigned frame = stamp == nullptr ? std::numeric_limits<unsigned>::max() : stamp->getFrameNumber();
            std::vector<Request> due;
            {
                const std::lock_guard<std::mutex> lock(mMutex);
                const auto first = std::stable_partition(mPending.begin(), mPending.end(),
                    [&](const Request& request) { return request.mViewerFrame > frame; });
                due.assign(std::make_move_iterator(first), std::make_move_iterator(mPending.end()));
                mPending.erase(first, mPending.end());
            }
            if (due.empty())
                return;
            osg::ref_ptr<osg::Image> image = new osg::Image;
            image->readPixels(0, 0, due.front().mWidth, due.front().mHeight, GL_RGB, GL_UNSIGNED_BYTE);
            for (const Request& request : due)
                write(*image, request.mPath);
            {
                const std::lock_guard<std::mutex> lock(mMutex);
                mWritten += due.size();
            }
            mCondition.notify_all();
        }

        /// @return Whether every shot asked for is written.
        bool wait(std::chrono::seconds timeout) const
        {
            std::unique_lock<std::mutex> lock(mMutex);
            return mCondition.wait_for(lock, timeout, [&] { return mWritten == mRequested; });
        }

        /// Gives up on the shots that were not drawn.
        /// @return How many there were.
        std::size_t abandon()
        {
            const std::lock_guard<std::mutex> lock(mMutex);
            const std::size_t abandoned = mPending.size();
            mPending.clear();
            mRequested -= abandoned;
            return abandoned;
        }

    private:
        struct Request
        {
            unsigned mViewerFrame;
            int mWidth;
            int mHeight;
            std::filesystem::path mPath;
        };

        mutable std::mutex mMutex;
        mutable std::condition_variable mCondition;
        mutable std::vector<Request> mPending;
        mutable std::size_t mWritten = 0;
        std::size_t mRequested = 0;
    };

    std::unique_ptr<TestRunner> TestRunner::create(osgViewer::Viewer& viewer, SDL_Window* window)
    {
        const char* path = std::getenv("OPENMW_TEST_SCRIPT");
        if (path == nullptr || path[0] == '\0')
            return nullptr;
        std::ifstream stream(path);
        if (!stream)
            throw std::runtime_error(std::string("Test harness: cannot open the script ") + path);
        TestHarness::Script script;
        try
        {
            script = TestHarness::Script::parse(stream);
        }
        catch (const std::runtime_error& e)
        {
            throw std::runtime_error(std::string("Test harness: ") + path + ", " + e.what());
        }
        for (std::uint64_t frame = 1; frame <= script.getLastFrame(); ++frame)
            for (const TestHarness::Action& action : script.getActions(frame))
                if (const auto* key = std::get_if<TestHarness::PressKey>(&action))
                    if (toScancode(key->mKey) == SDL_SCANCODE_UNKNOWN)
                        throw std::runtime_error(
                            std::string("Test harness: ") + path + " names a key that does not exist: " + key->mKey);
        Log(Debug::Info) << "Test harness: " << path << " runs to frame " << script.getLastFrame()
                         << (script.getStep().has_value()
                                    ? ", every frame " + std::to_string(*script.getStep()) + " s of game time"
                                    : std::string(", in real time"));
        return std::unique_ptr<TestRunner>(new TestRunner(std::move(script), viewer, window));
    }

    TestRunner::TestRunner(TestHarness::Script script, osgViewer::Viewer& viewer, SDL_Window* window)
        : mScript(std::move(script))
        , mViewer(viewer)
        , mWindow(window)
        , mCamera(new osg::Camera)
        , mCapture(new Capture)
    {
        // Drawn after everything else that goes to the window, the interface included.
        mCamera->setName("Test harness capture");
        mCamera->setReferenceFrame(osg::Transform::ABSOLUTE_RF);
        mCamera->setRenderOrder(osg::Camera::POST_RENDER, std::numeric_limits<int>::max());
        mCamera->setRenderTargetImplementation(osg::Camera::FRAME_BUFFER);
        mCamera->setClearMask(0);
        mCamera->setAllowEventFocus(false);
        mCamera->setComputeNearFarMode(osg::CullSettings::DO_NOT_COMPUTE_NEAR_FAR);
        mCamera->setCullingActive(false);
        osg::ref_ptr<osg::Drawable> drawable = new osg::Drawable;
        drawable->setCullingActive(false);
        drawable->setInitialBound(osg::BoundingBox(-1.f, -1.f, -1.f, 1.f, 1.f, 1.f));
        drawable->setUseDisplayList(false);
        drawable->setDrawCallback(mCapture);
        mCamera->addChild(drawable);
        if (osg::Group* root = mViewer.getSceneData() == nullptr ? nullptr : mViewer.getSceneData()->asGroup())
            root->addChild(mCamera);
        else
            Log(Debug::Error) << "Test harness: the viewer has no scene to draw after, shots will not be taken";

        int width = 0;
        int height = 0;
        SDL_GetWindowSize(mWindow, &width, &height);
        mMouseX = width / 2;
        mMouseY = height / 2;
    }

    TestRunner::~TestRunner()
    {
        finish();
        if (mCamera->getNumParents() != 0)
            mCamera->getParent(0)->removeChild(mCamera);
    }

    void TestRunner::finish()
    {
        if (mFinished)
            return;
        mFinished = true;
        if (mCapture->wait(std::chrono::seconds(20)))
            return;
        Log(Debug::Error) << "Test harness: " << mCapture->abandon() << " shots were never drawn";
    }

    void TestRunner::startFrame(double simulationTime)
    {
        ++mFrame;
        mSimulationTime = simulationTime;
        mInFrame = true;
        const Uint32 windowId = SDL_GetWindowID(mWindow);
        for (const TestHarness::Action& action : mScript.getActions(mFrame))
        {
            if (const auto* key = std::get_if<TestHarness::PressKey>(&action))
            {
                SDL_Event event{};
                event.type = key->mPressed ? SDL_KEYDOWN : SDL_KEYUP;
                event.key.timestamp = SDL_GetTicks();
                event.key.windowID = windowId;
                event.key.state = key->mPressed ? SDL_PRESSED : SDL_RELEASED;
                event.key.keysym.scancode = toScancode(key->mKey);
                event.key.keysym.sym = SDL_GetKeyFromScancode(event.key.keysym.scancode);
                SDL_PushEvent(&event);
            }
            else if (const auto* move = std::get_if<TestHarness::MoveMouse>(&action))
            {
                mMouseX += move->mX;
                mMouseY += move->mY;
                SDL_Event event{};
                event.type = SDL_MOUSEMOTION;
                event.motion.timestamp = SDL_GetTicks();
                event.motion.windowID = windowId;
                event.motion.state = mMouseButtons;
                event.motion.x = mMouseX;
                event.motion.y = mMouseY;
                event.motion.xrel = move->mX;
                event.motion.yrel = move->mY;
                SDL_PushEvent(&event);
            }
            else if (const auto* button = std::get_if<TestHarness::PressMouseButton>(&action))
            {
                constexpr Uint8 buttons[] = { SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE };
                const Uint8 sdlButton = buttons[std::clamp(button->mButton, 0, 2)];
                if (button->mPressed)
                    mMouseButtons |= SDL_BUTTON(sdlButton);
                else
                    mMouseButtons &= ~SDL_BUTTON(sdlButton);
                SDL_Event event{};
                event.type = button->mPressed ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
                event.button.timestamp = SDL_GetTicks();
                event.button.windowID = windowId;
                event.button.button = sdlButton;
                event.button.state = button->mPressed ? SDL_PRESSED : SDL_RELEASED;
                event.button.clicks = 1;
                event.button.x = mMouseX;
                event.button.y = mMouseY;
                SDL_PushEvent(&event);
            }
            else if (const auto* text = std::get_if<TestHarness::EnterText>(&action))
            {
                // An event holds a few bytes of text: longer text goes in pieces, cut between characters.
                constexpr std::size_t capacity = sizeof(SDL_TextInputEvent::text) - 1;
                std::size_t begin = 0;
                while (begin < text->mText.size())
                {
                    std::size_t end = std::min(begin + capacity, text->mText.size());
                    while (end > begin + 1 && end < text->mText.size()
                        && (static_cast<unsigned char>(text->mText[end]) & 0xC0) == 0x80)
                        --end;
                    SDL_Event event{};
                    event.type = SDL_TEXTINPUT;
                    event.text.timestamp = SDL_GetTicks();
                    event.text.windowID = windowId;
                    std::memcpy(event.text.text, text->mText.data() + begin, end - begin);
                    SDL_PushEvent(&event);
                    begin = end;
                }
            }
        }
    }

    void TestRunner::afterInput(MWBase::WindowManager& windowManager, MWBase::StateManager& stateManager)
    {
        if (!mInFrame)
            return;
        for (const TestHarness::Action& action : mScript.getActions(mFrame))
        {
            if (const auto* console = std::get_if<TestHarness::RunConsoleCommand>(&action))
            {
                Log(Debug::Info) << "Test harness: frame " << mFrame << ", console: " << console->mCommand;
                windowManager.executeCommandInConsole(console->mCommand);
            }
            else if (std::holds_alternative<TestHarness::Quit>(action))
            {
                Log(Debug::Info) << "Test harness: frame " << mFrame << ", game time " << mSimulationTime
                                 << " s: the script ends the run";
                stateManager.requestQuit();
            }
        }
    }

    void TestRunner::beforeRender()
    {
        if (!mInFrame)
            return;
        mInFrame = false;
        // Whatever was drawn while the frame was updated (a loading screen) has an earlier number.
        const unsigned viewerFrame = mViewer.getFrameStamp()->getFrameNumber();
        for (const TestHarness::Action& action : mScript.getActions(mFrame))
        {
            const auto* shot = std::get_if<TestHarness::TakeShot>(&action);
            if (shot == nullptr)
                continue;
            std::error_code error;
            if (shot->mPath.has_parent_path())
                std::filesystem::create_directories(shot->mPath.parent_path(), error);
            int width = 0;
            int height = 0;
            SDL_GL_GetDrawableSize(mWindow, &width, &height);
            mCapture->request(viewerFrame, width, height, shot->mPath);
            Log(Debug::Info) << "Test harness: frame " << mFrame << ", game time " << mSimulationTime << " s, to "
                             << shot->mPath;
        }
    }
}
