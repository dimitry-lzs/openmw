#include "falloutmessagepresenter.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include <MyGUI_EditBox.h>
#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_RenderManager.h>

#include <components/debug/debuglog.hpp>
#include <components/misc/resourcehelpers.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/windowmanager.hpp"

#include "../mwscript/falloutmessages.hpp"

#include "messagebox.hpp"
#include "windowmanagerimp.hpp"

namespace MWGui
{
    namespace
    {
        /// MyGUI reads `#` as the start of a colour code; the game's texts
        /// mean a number sign. Line ends are CR LF in the files.
        std::string toCaption(std::string_view text)
        {
            std::string out;
            out.reserve(text.size());
            for (const char c : text)
            {
                if (c == '\r')
                    continue;
                if (c == '#')
                    out += '#';
                out += c;
            }
            // A trailing line end only adds an empty line.
            while (!out.empty() && out.back() == '\n')
                out.pop_back();
            return out;
        }

        class Presenter final : public MWScript::FalloutMessagePresenter
        {
        public:
            ~Presenter() override
            {
                // MyGUI destroys every widget when it shuts down, which can be
                // before this; only an instance still alive has ours to free.
                if (mBox != nullptr && MyGUI::Gui::getInstancePtr() != nullptr)
                    MyGUI::Gui::getInstance().destroyWidget(mBox);
            }

            void showMessageBox(const FalloutMessages::MessageBoxRequest& request) override
            {
                std::string text = request.mText;
                if (!request.mTitle.empty())
                    text = request.mTitle + (text.empty() ? "" : "\n\n" + text);
                std::vector<std::string> labels;
                for (const FalloutMessages::ShownButton& button : request.mButtons)
                    labels.push_back(toCaption(button.mLabel));
                windowManager().interactiveMessageBox(toCaption(text), labels);
                mOpen = true;
            }

            bool isMessageBoxOpen() const override { return mOpen && windowManager().isInteractiveMessageBoxActive(); }

            std::optional<std::size_t> takePressedButton() override
            {
                if (!mOpen)
                    return std::nullopt;
                mOpen = false;
                const int pressed = windowManager().readPressedButton();
                if (pressed < 0)
                    return std::nullopt;
                return static_cast<std::size_t>(pressed);
            }

            bool pressButton(std::size_t position) override
            {
                if (!mOpen)
                    return false;
                return windowManager().getMessageBoxManager().pressInteractiveButton(position);
            }

            void showNotification(const FalloutMessages::Notification* notification) override
            {
                if (notification == nullptr)
                {
                    if (mBox != nullptr)
                        mBox->setVisible(false);
                    return;
                }
                if (mBox == nullptr)
                    create();

                constexpr int padding = 8;
                constexpr int iconSize = 64;
                constexpr int textWidth = 360;
                const bool withIcon = setIcon(notification->mIcon);
                const int textLeft = padding + (withIcon ? iconSize + padding : 0);

                mText->setCoord(textLeft, padding, textWidth, 16);
                mText->setCaption(toCaption(notification->mText));
                const int textHeight = mText->getTextSize().height;
                mText->setSize(textWidth, textHeight);

                const int height = std::max(textHeight, withIcon ? iconSize : 0) + 2 * padding;
                mIcon->setCoord(padding, (height - iconSize) / 2, iconSize, iconSize);
                mBox->setCoord(20, 20, textLeft + textWidth + padding, height);
                mBox->setVisible(true);
            }

        private:
            static MWGui::WindowManager& windowManager()
            {
                return *static_cast<MWGui::WindowManager*>(
                    static_cast<MWBase::WindowManager*>(MWBase::Environment::get().getWindowManager()));
            }

            void create()
            {
                MyGUI::Gui& gui = MyGUI::Gui::getInstance();
                mBox = gui.createWidget<MyGUI::Widget>(
                    "HUD_Box", MyGUI::IntCoord(20, 20, 400, 80), MyGUI::Align::Left | MyGUI::Align::Top, "HUD");
                mBox->setNeedMouseFocus(false);
                mIcon = mBox->createWidget<MyGUI::ImageBox>(
                    "ImageBox", MyGUI::IntCoord(8, 8, 64, 64), MyGUI::Align::Left | MyGUI::Align::Top);
                mIcon->setNeedMouseFocus(false);
                mText = mBox->createWidget<MyGUI::EditBox>(
                    "MW_TextEditClient", MyGUI::IntCoord(80, 8, 360, 16), MyGUI::Align::Left | MyGUI::Align::Top);
                mText->setFontName("Default");
                mText->setEditStatic(true);
                mText->setEditMultiLine(true);
                mText->setEditWordWrap(true);
                mText->setNeedMouseFocus(false);
                mText->setTextAlign(MyGUI::Align::Left | MyGUI::Align::Top);
            }

            /// \return is an icon shown?
            bool setIcon(const std::string& icon)
            {
                if (icon.empty())
                {
                    mIcon->setVisible(false);
                    return false;
                }
                if (icon != mIconPath)
                {
                    mIconPath = icon;
                    const VFS::Manager& vfs = *MWBase::Environment::get().getResourceSystem()->getVFS();
                    const VFS::Path::Normalized path
                        = Misc::ResourceHelpers::correctTexturePath(VFS::Path::Normalized(icon), vfs);
                    mIconFound = vfs.exists(path);
                    if (mIconFound)
                        mIcon->setImageTexture(path.value());
                    else
                        Log(Debug::Warning) << "Fallout notification icon not found: " << path;
                }
                mIcon->setVisible(mIconFound);
                return mIconFound;
            }

            bool mOpen = false;
            MyGUI::Widget* mBox = nullptr;
            MyGUI::ImageBox* mIcon = nullptr;
            MyGUI::EditBox* mText = nullptr;
            std::string mIconPath;
            bool mIconFound = false;
        };
    }

    std::unique_ptr<MWScript::FalloutMessagePresenter> createFalloutMessagePresenter()
    {
        return std::make_unique<Presenter>();
    }
}
