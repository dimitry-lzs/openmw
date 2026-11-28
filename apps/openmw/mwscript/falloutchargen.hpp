#ifndef GAME_SCRIPT_FALLOUTCHARGEN_H
#define GAME_SCRIPT_FALLOUTCHARGEN_H

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <components/esm/refid.hpp>
#include <components/falloutchargen/menu.hpp>
#include <components/falloutchargen/racesex.hpp>

namespace MWWorld
{
    class Ptr;
}

namespace MWScript
{
    class FalloutScripts;

    /// Something the player did in a chargen window.
    struct FalloutChargenInput
    {
        enum class Kind
        {
            Select,
            Increase,
            Decrease,
            Text,
            Button,
        };
        Kind mKind = Kind::Select;
        std::size_t mRow = 0;
        std::string mText;
        FalloutChargen::ButtonAction mButton = FalloutChargen::ButtonAction::Confirm;
    };

    /// Draws the open menu (MWGui::createFalloutChargenWindow) and hands back
    /// what the player clicked.
    class FalloutChargenPresenter
    {
    public:
        virtual ~FalloutChargenPresenter() = default;
        virtual void show(const FalloutChargen::View& view) = 0;
        virtual void hide() = 0;
        virtual std::vector<FalloutChargenInput> takeInput() = 0;
    };

    /// The FNV character creation and level-up menus: the requests the
    /// scripts make, the one menu open at a time, what each applies when it
    /// closes, and the player's FNV race and sex (the player is not an FNV
    /// NPC in this engine). Owned by FalloutScripts, cleared with it.
    class FalloutChargenRuntime
    {
    public:
        enum class Request
        {
            /// GetPlayerName
            Name,
            /// ShowRaceMenu
            RaceSex,
            /// ShowLoveTesterMenuParams <total>
            VigorTester,
            /// SetSPECIALPoints <total>
            SetSpecial,
            /// AddSPECIALPoints <points>
            AddSpecial,
            /// SetTagSkills <count> [show tagged]
            SetTags,
            /// AddTagSkills <count>
            AddTags,
            /// ShowTraitMenu
            Traits,
            /// The level-up menu, when the player has levelled up.
            LevelUp,
        };

        explicit FalloutChargenRuntime(FalloutScripts& scripts);
        ~FalloutChargenRuntime();

        void setPresenter(std::unique_ptr<FalloutChargenPresenter> presenter);

        /// A script asks for a menu: it opens on the next update, after any
        /// open before it.
        void request(Request request, int count = 0, bool flag = false);

        /// Once a frame, before the scripts run: the player's input, the next
        /// menu, a level-up waiting for its menu.
        void update();

        /// The original's id of the menu open now.
        std::optional<int> getOpenMenuId() const;
        const FalloutChargen::Menu* getOpenMenu() const { return mMenu.get(); }

        /// The console's way in: the same calls the window makes. Each
        /// returns false when the menu refuses (or none is open).
        bool select(std::string_view row);
        bool increase(std::string_view row);
        bool decrease(std::string_view row);
        /// Raise or lower \a row until it shows \a value or the menu refuses.
        bool setValue(std::string_view row, int value);
        bool setText(std::string_view text);

        /// Test support (fnvchargenwhen): run console \a command once a menu
        /// with the original's id \a menuId has been open for a frame, so a
        /// test script can answer menus whose opening time it cannot know.
        /// Commands for the same menu run in the order given.
        void addPlan(int menuId, std::string command);
        bool press(FalloutChargen::ButtonAction action);

        /// SexChange on \a target (the player when empty).
        /// \param sex 0 male, 1 female, -1 the other one.
        void sexChange(const MWWorld::Ptr& target, int sex, bool defaultFace);

        FalloutChargen::Sex getPlayerSex();
        /// The player's FNV race (a RACE record); empty when not known.
        ESM::RefId getPlayerRace();

        /// The open menu, the queue and the player's race and sex, for the
        /// console.
        std::string describe() const;

        /// A new game or a load.
        void clear();

    private:
        struct Pending
        {
            Request mRequest;
            int mCount = 0;
            bool mFlag = false;
        };

        FalloutChargenPresenter* presenter();
        void readPlayerIdentity();
        void open(const Pending& pending);
        void apply(const FalloutChargenInput& input);
        /// After every change: close and apply a finished menu, or redraw it.
        void settle();
        void runPlans(int menuId);
        void finish();
        FalloutChargen::Texts texts() const;

        FalloutScripts& mScripts;
        std::unique_ptr<FalloutChargenPresenter> mPresenter;
        bool mPresenterTried = false;

        std::deque<Pending> mQueue;
        std::unique_ptr<FalloutChargen::Menu> mMenu;
        Request mMenuKind = Request::Name;
        /// What a menu's rows stand for: actor value codes, race keys, perks.
        std::vector<int> mRowCodes;
        std::vector<ESM::RefId> mPerkIds;
        std::vector<ESM::RefId> mRaceIds;
        int mLevel = 0;
        /// Updates the open menu has been open for.
        int mOpenUpdates = 0;
        std::vector<std::pair<int, std::string>> mPlans;

        bool mIdentityRead = false;
        ESM::RefId mRace;
        FalloutChargen::Sex mSex = FalloutChargen::Sex::Male;
    };
}

#endif
