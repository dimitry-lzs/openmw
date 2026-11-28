#include "falloutchargenwindow.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include <MyGUI_Button.h>
#include <MyGUI_EditBox.h>
#include <MyGUI_Gui.h>
#include <MyGUI_InputManager.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_ScrollView.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_Window.h>

#include "../mwbase/environment.hpp"
#include "../mwbase/windowmanager.hpp"

#include "../mwscript/falloutchargen.hpp"

#include "mode.hpp"

namespace MWGui
{
    namespace
    {
        /// MyGUI reads `#` as the start of a colour code.
        std::string escape(std::string_view text)
        {
            std::string out;
            for (const char c : text)
            {
                if (c == '#')
                    out += '#';
                out += c;
            }
            return out;
        }

        class Window final : public MWScript::FalloutChargenPresenter
        {
        public:
            ~Window() override
            {
                if (MyGUI::Gui::getInstancePtr() != nullptr)
                    destroy();
            }

            void show(const FalloutChargen::View& view) override
            {
                destroy();
                build(view);
                if (!mModePushed)
                {
                    MWBase::Environment::get().getWindowManager()->pushGuiMode(GM_FalloutMenu);
                    mModePushed = true;
                }
            }

            void hide() override
            {
                destroy();
                if (mModePushed)
                {
                    MWBase::Environment::get().getWindowManager()->removeGuiMode(GM_FalloutMenu);
                    mModePushed = false;
                }
                mInput.clear();
            }

            std::vector<MWScript::FalloutChargenInput> takeInput() override
            {
                std::vector<MWScript::FalloutChargenInput> input;
                input.swap(mInput);
                return input;
            }

        private:
            using Input = MWScript::FalloutChargenInput;

            static Input makeInput(Input::Kind kind, std::size_t row = 0)
            {
                Input input;
                input.mKind = kind;
                input.mRow = row;
                return input;
            }

            void destroy()
            {
                if (mWindow != nullptr)
                    MyGUI::Gui::getInstance().destroyWidget(mWindow);
                mWindow = nullptr;
                mEdit = nullptr;
            }

            MyGUI::Button* addButton(MyGUI::Widget* parent, const MyGUI::IntCoord& coord, const std::string& caption,
                bool enabled, Input input)
            {
                MyGUI::Button* button = parent->createWidget<MyGUI::Button>("MW_Button", coord, MyGUI::Align::Default);
                button->setCaption(escape(caption));
                button->setEnabled(enabled);
                if (!enabled)
                    button->setAlpha(0.5f);
                const std::size_t index = mHandlers.size();
                mHandlers.push_back(std::move(input));
                button->setUserString("Input", std::to_string(index));
                button->eventMouseButtonClick += MyGUI::newDelegate(this, &Window::onClick);
                return button;
            }

            void build(const FalloutChargen::View& view)
            {
                mHandlers.clear();
                constexpr int width = 560;
                constexpr int rowHeight = 26;
                constexpr int padding = 12;
                const int rowsHeight = std::min(static_cast<int>(view.mRows.size()) * rowHeight, 16 * rowHeight);
                int height = padding + 28 + (view.mCounter.empty() ? 0 : 24) + rowsHeight + padding
                    + (view.mText ? 40 : 0) + 40 + padding + 30;

                const MyGUI::IntSize screen = MyGUI::RenderManager::getInstance().getViewSize();
                mWindow = MyGUI::Gui::getInstance().createWidget<MyGUI::Window>("MW_Dialog",
                    MyGUI::IntCoord((screen.width - width) / 2, (screen.height - height) / 2, width, height),
                    MyGUI::Align::Center, "Windows");
                MyGUI::Widget* client = mWindow->getClientWidget() != nullptr ? mWindow->getClientWidget() : mWindow;
                const int inner = client->getWidth() - 2 * padding;

                int y = padding;
                MyGUI::TextBox* title = client->createWidget<MyGUI::TextBox>(
                    "HeaderText", MyGUI::IntCoord(padding, y, inner, 24), MyGUI::Align::Default);
                title->setCaption(escape(view.mTitle));
                title->setTextAlign(MyGUI::Align::Center);
                y += 28;
                if (!view.mCounter.empty())
                {
                    MyGUI::TextBox* counter = client->createWidget<MyGUI::TextBox>(
                        "SandText", MyGUI::IntCoord(padding, y, inner, 20), MyGUI::Align::Default);
                    counter->setCaption(escape(view.mCounter));
                    counter->setTextAlign(MyGUI::Align::Center);
                    y += 24;
                }

                MyGUI::ScrollView* list = client->createWidget<MyGUI::ScrollView>(
                    "MW_ScrollView", MyGUI::IntCoord(padding, y, inner, rowsHeight), MyGUI::Align::Default);
                list->setCanvasSize(inner - 20, static_cast<int>(view.mRows.size()) * rowHeight);
                for (std::size_t i = 0; i < view.mRows.size(); ++i)
                {
                    const FalloutChargen::Row& row = view.mRows[i];
                    const int top = static_cast<int>(i) * rowHeight;
                    std::string label = (row.mSelectable ? (row.mSelected ? "[x] " : "[  ] ") : "") + row.mLabel;
                    if (row.mUnavailable)
                        label = "#808080" + escape(label);
                    else
                        label = escape(label);
                    MyGUI::Button* name = list->createWidget<MyGUI::Button>(
                        "SandTextButton", MyGUI::IntCoord(4, top, 300, rowHeight - 2), MyGUI::Align::Default);
                    name->setCaption(label);
                    if (row.mSelectable)
                    {
                        const std::size_t index = mHandlers.size();
                        mHandlers.push_back(makeInput(Input::Kind::Select, i));
                        name->setUserString("Input", std::to_string(index));
                        name->eventMouseButtonClick += MyGUI::newDelegate(this, &Window::onClick);
                    }
                    if (!row.mValue.empty())
                    {
                        MyGUI::TextBox* value = list->createWidget<MyGUI::TextBox>(
                            "SandText", MyGUI::IntCoord(330, top, 60, rowHeight - 2), MyGUI::Align::Default);
                        value->setCaption(escape(row.mValue));
                        value->setTextAlign(MyGUI::Align::Center);
                    }
                    if (row.mAdjustable)
                    {
                        addButton(list, MyGUI::IntCoord(400, top, 36, rowHeight - 4), "-", row.mCanDecrease,
                            makeInput(Input::Kind::Decrease, i));
                        addButton(list, MyGUI::IntCoord(440, top, 36, rowHeight - 4), "+", row.mCanIncrease,
                            makeInput(Input::Kind::Increase, i));
                    }
                }
                y += rowsHeight + padding;

                if (view.mText)
                {
                    mEdit = client->createWidget<MyGUI::EditBox>(
                        "MW_TextEdit", MyGUI::IntCoord(padding, y, inner, 30), MyGUI::Align::Default);
                    mEdit->setOnlyText(*view.mText);
                    mEdit->setTextCursor(mEdit->getTextLength());
                    mEdit->eventEditTextChange += MyGUI::newDelegate(this, &Window::onTextChanged);
                    MyGUI::InputManager::getInstance().setKeyFocusWidget(mEdit);
                    y += 40;
                }

                int x = client->getWidth() - padding;
                for (auto it = view.mButtons.rbegin(); it != view.mButtons.rend(); ++it)
                {
                    const int buttonWidth = 110;
                    x -= buttonWidth;
                    Input input = makeInput(Input::Kind::Button);
                    input.mButton = it->mAction;
                    addButton(client, MyGUI::IntCoord(x, y, buttonWidth, 28), it->mLabel, it->mEnabled, input);
                    x -= 8;
                }
            }

            void onClick(MyGUI::Widget* sender)
            {
                const std::size_t index = std::stoul(std::string(sender->getUserString("Input")));
                if (index < mHandlers.size())
                    mInput.push_back(mHandlers[index]);
            }

            void onTextChanged(MyGUI::EditBox* sender)
            {
                Input input = makeInput(Input::Kind::Text);
                input.mText = sender->getOnlyText();
                mInput.push_back(std::move(input));
            }

            MyGUI::Window* mWindow = nullptr;
            MyGUI::EditBox* mEdit = nullptr;
            std::vector<Input> mHandlers;
            std::vector<Input> mInput;
            bool mModePushed = false;
        };
    }

    std::unique_ptr<MWScript::FalloutChargenPresenter> createFalloutChargenWindow()
    {
        return std::make_unique<Window>();
    }
}
