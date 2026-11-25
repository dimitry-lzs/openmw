#ifndef OPENMW_APPS_OPENMW_TESTRUNNER_H
#define OPENMW_APPS_OPENMW_TESTRUNNER_H

#include <cstdint>
#include <memory>
#include <optional>

#include <osg/ref_ptr>

#include <components/testharness/script.hpp>

struct SDL_Window;

namespace osg
{
    class Camera;
}

namespace osgViewer
{
    class Viewer;
}

namespace MWBase
{
    class StateManager;
    class WindowManager;
}

namespace OMW
{
    /// Carries out a test script against the running game: shots of frames as they are presented, keys, mouse
    /// motion and text as if from the devices, console commands, and the end of the run, each on the frame the
    /// script names. With the game started `--headless` none of it needs a window on the screen.
    ///
    /// The script is the file the environment variable OPENMW_TEST_SCRIPT names (see TestHarness::Script for
    /// what it may hold). Frames are counted from 1 for the first frame of the running game: loading screens
    /// and the main menu are not counted, nor are frames the game skips because its window is minimised.
    ///
    /// Within a frame the script's input comes first (the frame's own input update takes it), then its console
    /// commands, then the game updates and draws, and the shots are of that drawing: never of a loading screen
    /// a command of the same frame brought up. A loading screen drops the keys and motion still waiting, as it
    /// does for a player, so input and a command that loads a cell belong on different frames.
    ///
    /// A fixed step makes a frame number the same game time on every run. It does not make the run repeat
    /// itself where the game waits for a thread (navmesh tiles, cells being preloaded): those arrive when they
    /// arrive, and with a fixed step game time runs faster than the clock they work by.
    class TestRunner
    {
    public:
        /// @return nullptr when the environment names no script.
        /// @throws std::runtime_error for a script that cannot be read or names a key that does not exist.
        static std::unique_ptr<TestRunner> create(osgViewer::Viewer& viewer, SDL_Window* window);

        ~TestRunner();

        /// The game time every frame is to advance by, when the script fixes it.
        std::optional<double> getStep() const { return mScript.getStep(); }

        /// To be called before a frame of the running game that is going to be updated and drawn: counts it and
        /// gives the game the input that falls on it.
        void startFrame(double simulationTime);

        /// To be called in a frame once its input has been taken: runs the frame's console commands and its quit.
        void afterInput(MWBase::WindowManager& windowManager, MWBase::StateManager& stateManager);

        /// To be called just before the frame is drawn: what is drawn next is what its shots are of.
        void beforeRender();

        /// Blocks until every shot asked for so far is in its file, or gives up on those that are not drawn
        /// within twenty seconds.
        void finish();

    private:
        class Capture;

        TestRunner(TestHarness::Script script, osgViewer::Viewer& viewer, SDL_Window* window);

        const TestHarness::Script mScript;
        osgViewer::Viewer& mViewer;
        SDL_Window* mWindow;
        osg::ref_ptr<osg::Camera> mCamera;
        osg::ref_ptr<Capture> mCapture;
        std::uint64_t mFrame = 0;
        double mSimulationTime = 0;
        bool mInFrame = false;
        bool mFinished = false;
        int mMouseX = 0;
        int mMouseY = 0;
        std::uint32_t mMouseButtons = 0;
    };
}

#endif
