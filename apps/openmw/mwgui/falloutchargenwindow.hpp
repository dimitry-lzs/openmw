#ifndef MWGUI_FALLOUTCHARGENWINDOW_H
#define MWGUI_FALLOUTCHARGENWINDOW_H

#include <memory>

namespace MWScript
{
    class FalloutChargenPresenter;
}

namespace MWGui
{
    /// The engine's look for the FNV character creation and level-up menus
    /// until there is an FNV interface: one window that draws whichever menu
    /// is open (its title, rows with their values, the points left, the
    /// buttons), under GM_FalloutMenu so the game pauses and the cursor shows.
    std::unique_ptr<MWScript::FalloutChargenPresenter> createFalloutChargenWindow();
}

#endif
