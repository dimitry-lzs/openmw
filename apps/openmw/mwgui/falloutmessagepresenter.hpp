#ifndef MWGUI_FALLOUTMESSAGEPRESENTER_H
#define MWGUI_FALLOUTMESSAGEPRESENTER_H

#include <memory>

namespace MWScript
{
    class FalloutMessagePresenter;
}

namespace MWGui
{
    /// The engine's look for FNV messages until there is an FNV HUD: the
    /// interactive message box for a message box (it pauses the game, as the
    /// original's message menu does), and a plain box in the top left corner
    /// for a notification, where the original's HUD puts them.
    std::unique_ptr<MWScript::FalloutMessagePresenter> createFalloutMessagePresenter();
}

#endif
