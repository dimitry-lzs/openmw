#include "falloutchargen.hpp"

#include <algorithm>
#include <cstdlib>

#include <components/debug/debuglog.hpp>
#include <components/esm4/loadavif.hpp>
#include <components/esm4/loadgmst.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadrace.hpp>
#include <components/falloutav/actorvalue.hpp>
#include <components/falloutchargen/levelup.hpp>
#include <components/falloutchargen/nameentry.hpp>
#include <components/falloutchargen/special.hpp>
#include <components/falloutchargen/tagskills.hpp>
#include <components/falloutchargen/traits.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwgui/falloutchargenservices.hpp"
#include "../mwgui/falloutchargenwindow.hpp"
#include "../mwgui/mode.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/ptr.hpp"

#include "falloutscripts.hpp"

namespace MWScript
{
    namespace
    {
        namespace Services = MWGui::FalloutChargenServices;
        namespace FC = FalloutChargen;

        /// Hidden actor values (Big Guns in New Vegas) are not listed.
        constexpr std::uint32_t sHiddenFlag = 0x2000;

        const char* requestName(FalloutChargenRuntime::Request request)
        {
            using R = FalloutChargenRuntime::Request;
            switch (request)
            {
                case R::Name:
                    return "name";
                case R::RaceSex:
                    return "race";
                case R::VigorTester:
                    return "tester";
                case R::SetSpecial:
                    return "special";
                case R::AddSpecial:
                    return "addspecial";
                case R::SetTags:
                    return "tags";
                case R::AddTags:
                    return "addtags";
                case R::Traits:
                    return "traits";
                case R::LevelUp:
                    return "levelup";
            }
            return "?";
        }

        std::string valueName(const MWWorld::ESMStore& store, int code)
        {
            const std::string editorId = "AV" + std::string(FalloutAV::getName(code));
            for (const ESM4::ActorValueInfo& info : store.get<ESM4::ActorValueInfo>())
                if (Misc::StringUtils::ciEqual(info.mEditorId, editorId) && !info.mFullName.empty())
                    return info.mFullName;
            return std::string(FalloutAV::getName(code));
        }

        std::vector<FC::SkillEntry> playerSkills(const MWWorld::ESMStore& store, std::vector<int>& codes)
        {
            std::vector<FC::SkillEntry> skills;
            for (int i = 0; i < FalloutAV::sSkillCount; ++i)
            {
                const int code = FalloutAV::sFirstSkill + i;
                if (FalloutAV::hasFlag(code, sHiddenFlag))
                    continue;
                skills.push_back({ code, valueName(store, code), static_cast<int>(Services::getPermanent(code)),
                    Services::isTagSkill(code) });
            }
            // The menus sort by name; their rows follow that order.
            std::stable_sort(skills.begin(), skills.end(),
                [](const FC::SkillEntry& a, const FC::SkillEntry& b) { return a.mName < b.mName; });
            codes.clear();
            for (const FC::SkillEntry& skill : skills)
                codes.push_back(skill.mCode);
            return skills;
        }

        std::vector<FC::PerkEntry> toEntries(const std::vector<Services::PerkInfo>& perks, std::vector<ESM::RefId>& ids)
        {
            std::vector<FC::PerkEntry> entries;
            ids.clear();
            for (const Services::PerkInfo& perk : perks)
            {
                entries.push_back({ ids.size(), perk.mName, perk.mAvailable, perk.mLevel, perk.mRank, perk.mRanks });
                ids.push_back(perk.mId);
            }
            return entries;
        }

        float floatSetting(const MWWorld::ESMStore& store, std::string_view name, float fallback)
        {
            for (const ESM4::GameSetting& setting : store.get<ESM4::GameSetting>())
                if (Misc::StringUtils::ciEqual(setting.mEditorId, name))
                {
                    if (const auto* value = std::get_if<float>(&setting.mData))
                        return *value;
                    if (const auto* value = std::get_if<std::int32_t>(&setting.mData))
                        return static_cast<float>(*value);
                }
            return fallback;
        }

        void readString(const MWWorld::ESMStore& store, std::string_view name, std::string& out)
        {
            for (const ESM4::GameSetting& setting : store.get<ESM4::GameSetting>())
                if (Misc::StringUtils::ciEqual(setting.mEditorId, name))
                    if (const auto* value = std::get_if<std::string>(&setting.mData))
                        out = *value;
        }
    }

    FalloutChargenRuntime::FalloutChargenRuntime(FalloutScripts& scripts)
        : mScripts(scripts)
    {
    }

    FalloutChargenRuntime::~FalloutChargenRuntime() = default;

    void FalloutChargenRuntime::setPresenter(std::unique_ptr<FalloutChargenPresenter> presenter)
    {
        mPresenter = std::move(presenter);
        mPresenterTried = true;
    }

    FalloutChargenPresenter* FalloutChargenRuntime::presenter()
    {
        if (!mPresenterTried)
        {
            mPresenterTried = true;
            if (MWBase::Environment::get().getWindowManager() != nullptr)
                mPresenter = MWGui::createFalloutChargenWindow();
        }
        return mPresenter.get();
    }

    FC::Texts FalloutChargenRuntime::texts() const
    {
        const MWWorld::ESMStore& store = mScripts.getStore();
        FC::Texts t;
        readString(store, "sDone", t.mDone);
        readString(store, "sReset", t.mReset);
        readString(store, "sContinue", t.mContinue);
        readString(store, "sBack", t.mBack);
        readString(store, "sPluralPlain", t.mPluralSuffix);
        readString(store, "sEnterName", t.mEnterName);
        readString(store, "sAttributesTitle", t.mAttributesTitle);
        readString(store, "sAttributesCount", t.mAttributesCount);
        readString(store, "sSkillsTitle", t.mSkillsTitle);
        readString(store, "sSkillsCount", t.mSkillsCount);
        readString(store, "sTraitMenuTitleText", t.mTraitTitle);
        readString(store, "sTraitMenuTitleTextSingular", t.mTraitTitleSingular);
        readString(store, "sLevelUpTitleText", t.mLevelUpTitle);
        readString(store, "sLevelUpSkillCounter", t.mLevelUpSkillCounter);
        readString(store, "sLevelUpSkillCounterPl", t.mLevelUpSkillCounterPlural);
        readString(store, "sLevelUpPerkCounter", t.mLevelUpPerkCounter);
        readString(store, "sLevelUpPerkCounterPl", t.mLevelUpPerkCounterPlural);
        return t;
    }

    void FalloutChargenRuntime::readPlayerIdentity()
    {
        if (mIdentityRead)
            return;
        mIdentityRead = true;
        // The game's player record (NPC_ "Player", 0x7): its race and sex
        // until a menu or SexChange changes them.
        const ESM::RefId id = mScripts.resolveName("Player");
        const ESM4::Npc* npc = id.empty() ? nullptr : mScripts.getStore().get<ESM4::Npc>().search(id);
        if (npc == nullptr)
        {
            Log(Debug::Warning) << "Fallout chargen: no player record; the player is male, of no FNV race";
            return;
        }
        mRace = ESM::RefId::formIdRefId(npc->mRace);
        mSex = (npc->mBaseConfig.fo3.flags & ESM4::Npc::FO3_Female) ? FC::Sex::Female : FC::Sex::Male;
    }

    FC::Sex FalloutChargenRuntime::getPlayerSex()
    {
        readPlayerIdentity();
        return mSex;
    }

    ESM::RefId FalloutChargenRuntime::getPlayerRace()
    {
        readPlayerIdentity();
        return mRace;
    }

    void FalloutChargenRuntime::request(Request request, int count, bool flag)
    {
        Log(Debug::Info) << "Fallout chargen: " << requestName(request) << " menu requested"
                         << (count != 0 ? " (" + std::to_string(count) + ")" : std::string());
        mQueue.push_back({ request, count, flag });
    }

    std::optional<int> FalloutChargenRuntime::getOpenMenuId() const
    {
        if (mMenu == nullptr)
            return std::nullopt;
        return mMenu->getMenuId();
    }

    void FalloutChargenRuntime::update()
    {
        if (mMenu != nullptr)
        {
            if (FalloutChargenPresenter* shown = presenter())
                for (const FalloutChargenInput& input : shown->takeInput())
                {
                    apply(input);
                    if (mMenu == nullptr)
                        break;
                }
            // Planned console commands wait one frame, so the scripts get a
            // frame of MenuMode under the menu first.
            if (mMenu != nullptr && ++mOpenUpdates >= 2)
                runPlans(mMenu->getMenuId());
            return;
        }

        MWBase::WindowManager* windows = MWBase::Environment::get().getWindowManager();
        if (!mQueue.empty())
        {
            // One menu at a time, and not over a message box.
            if (windows != nullptr && windows->isInteractiveMessageBoxActive())
                return;
            const Pending next = mQueue.front();
            mQueue.pop_front();
            open(next);
            return;
        }

        // The original levels the player up once nothing else is on the
        // screen; the menu comes back while levels are still waiting.
        if (windows != nullptr && (windows->isInteractiveMessageBoxActive() || windows->getMode() != MWGui::GM_None))
            return;
        if (Services::getPendingLevelUp())
            open({ Request::LevelUp, 0, false });
    }

    void FalloutChargenRuntime::addPlan(int menuId, std::string command)
    {
        mPlans.emplace_back(menuId, std::move(command));
    }

    void FalloutChargenRuntime::runPlans(int menuId)
    {
        MWBase::WindowManager* windows = MWBase::Environment::get().getWindowManager();
        while (mMenu != nullptr && mMenu->getMenuId() == menuId && windows != nullptr)
        {
            const auto plan
                = std::find_if(mPlans.begin(), mPlans.end(), [&](const auto& entry) { return entry.first == menuId; });
            if (plan == mPlans.end())
                return;
            const std::string command = plan->second;
            mPlans.erase(plan);
            Log(Debug::Info) << "Fallout chargen: planned for menu " << menuId << ": " << command;
            windows->executeCommandInConsole(command);
        }
    }

    void FalloutChargenRuntime::open(const Pending& pending)
    {
        mOpenUpdates = 0;
        const MWWorld::ESMStore& store = mScripts.getStore();
        const FC::Texts t = texts();
        mMenuKind = pending.mRequest;
        mRowCodes.clear();
        mPerkIds.clear();
        mRaceIds.clear();
        const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();

        FC::SpecialNames names;
        FC::SpecialValues values{};
        for (std::size_t i = 0; i < FC::sSpecialCount; ++i)
        {
            const int code = FalloutAV::sFirstAttribute + static_cast<int>(i);
            names[i] = valueName(store, code);
            values[i] = static_cast<int>(Services::getPermanent(code));
        }

        switch (pending.mRequest)
        {
            case Request::Name:
                mMenu = std::make_unique<FC::NameEntry>(std::string(player.getClass().getName(player)), t);
                break;
            case Request::RaceSex:
            {
                std::vector<FC::RaceChoice> races;
                std::uint32_t current = 0;
                for (const ESM4::Race& race : store.get<ESM4::Race>())
                {
                    if ((race.mRaceFlags & 0x1) == 0) // playable
                        continue;
                    const ESM::RefId id = ESM::RefId::formIdRefId(race.mId);
                    if (id == getPlayerRace())
                        current = static_cast<std::uint32_t>(mRaceIds.size());
                    races.push_back({ static_cast<std::uint32_t>(mRaceIds.size()), race.mFullName });
                    mRaceIds.push_back(id);
                }
                mMenu = std::make_unique<FC::RaceSexMenu>(std::move(races), current, getPlayerSex(), t);
                break;
            }
            case Request::VigorTester:
                mMenu = std::make_unique<FC::VigorTester>(
                    values, pending.mCount > 0 ? pending.mCount : FC::sDefaultTesterBudget, names, t);
                break;
            case Request::SetSpecial:
            case Request::AddSpecial:
                if (pending.mRequest == Request::AddSpecial)
                    for (std::size_t i = 0; i < FC::sSpecialCount; ++i)
                        values[i] = static_cast<int>(Services::getBase(FalloutAV::sFirstAttribute + int(i)));
                mMenu = std::make_unique<FC::AttributeMenu>(
                    values, pending.mCount, pending.mRequest == Request::AddSpecial, names, t);
                break;
            case Request::SetTags:
            case Request::AddTags:
            {
                const int bonus = static_cast<int>(floatSetting(store, "fAVDTagSkillBonus", 15.f));
                mMenu = std::make_unique<FC::TagSkillMenu>(playerSkills(store, mRowCodes), pending.mCount,
                    pending.mRequest == Request::AddTags, pending.mRequest == Request::AddTags || pending.mFlag, bonus,
                    t);
                break;
            }
            case Request::Traits:
            {
                int max = 3;
                for (const ESM4::GameSetting& setting : store.get<ESM4::GameSetting>())
                    if (Misc::StringUtils::ciEqual(setting.mEditorId, "iTraitMenuMaxNumTraits"))
                        if (const auto* value = std::get_if<std::int32_t>(&setting.mData))
                            max = *value;
                mMenu = std::make_unique<FC::TraitMenu>(toEntries(Services::listTraits(), mPerkIds), max, t);
                break;
            }
            case Request::LevelUp:
            {
                const std::optional<Services::PendingLevelUp> levelUp = Services::getPendingLevelUp();
                if (!levelUp)
                {
                    Log(Debug::Info) << "Fallout chargen: no level-up is waiting";
                    return;
                }
                mLevel = levelUp->mLevel;
                int multiplier = 1;
                for (const ESM4::GameSetting& setting : store.get<ESM4::GameSetting>())
                    if (Misc::StringUtils::ciEqual(setting.mEditorId, "iSkillPointsTagSkillMult"))
                        if (const auto* value = std::get_if<std::int32_t>(&setting.mData))
                            multiplier = *value;
                std::vector<FC::PerkEntry> perks;
                if (levelUp->mPerkDue)
                    perks = toEntries(Services::listLevelUpPerks(), mPerkIds);
                mMenu = std::make_unique<FC::LevelUpMenu>(
                    mLevel, playerSkills(store, mRowCodes), levelUp->mSkillPoints, multiplier, std::move(perks), t);
                break;
            }
        }
        if (mMenu == nullptr)
            return;
        Log(Debug::Info) << "Fallout chargen: " << requestName(mMenuKind) << " menu " << mMenu->getMenuId()
                         << " open: " << FC::describe(mMenu->view());
        if (FalloutChargenPresenter* shown = presenter())
            shown->show(mMenu->view());
    }

    void FalloutChargenRuntime::apply(const FalloutChargenInput& input)
    {
        if (mMenu == nullptr)
            return;
        bool done = false;
        switch (input.mKind)
        {
            case FalloutChargenInput::Kind::Select:
                done = mMenu->select(input.mRow);
                break;
            case FalloutChargenInput::Kind::Increase:
                done = mMenu->increase(input.mRow);
                break;
            case FalloutChargenInput::Kind::Decrease:
                done = mMenu->decrease(input.mRow);
                break;
            case FalloutChargenInput::Kind::Text:
                done = mMenu->setText(input.mText);
                break;
            case FalloutChargenInput::Kind::Button:
                done = mMenu->press(input.mButton);
                break;
        }
        if (done)
            settle();
    }

    namespace
    {
        std::optional<std::size_t> rowOf(const FC::Menu* menu, std::string_view row)
        {
            if (menu == nullptr)
                return std::nullopt;
            return FC::findRow(menu->view(), row);
        }
    }

    bool FalloutChargenRuntime::select(std::string_view row)
    {
        const std::optional<std::size_t> index = rowOf(mMenu.get(), row);
        if (!index || !mMenu->select(*index))
            return false;
        settle();
        return true;
    }

    bool FalloutChargenRuntime::increase(std::string_view row)
    {
        const std::optional<std::size_t> index = rowOf(mMenu.get(), row);
        if (!index || !mMenu->increase(*index))
            return false;
        settle();
        return true;
    }

    bool FalloutChargenRuntime::decrease(std::string_view row)
    {
        const std::optional<std::size_t> index = rowOf(mMenu.get(), row);
        if (!index || !mMenu->decrease(*index))
            return false;
        settle();
        return true;
    }

    bool FalloutChargenRuntime::setValue(std::string_view row, int value)
    {
        const std::optional<std::size_t> index = rowOf(mMenu.get(), row);
        if (!index)
            return false;
        // At most one step per point of the widest range (0..100).
        for (int i = 0; i < 200; ++i)
        {
            const int shown = std::atoi(mMenu->view().mRows[*index].mValue.c_str());
            if (shown == value)
                break;
            if (!(shown < value ? mMenu->increase(*index) : mMenu->decrease(*index)))
                break;
        }
        settle();
        return mMenu == nullptr || std::atoi(mMenu->view().mRows[*index].mValue.c_str()) == value;
    }

    bool FalloutChargenRuntime::setText(std::string_view text)
    {
        if (mMenu == nullptr || !mMenu->setText(text))
            return false;
        settle();
        return true;
    }

    bool FalloutChargenRuntime::press(FC::ButtonAction action)
    {
        if (mMenu == nullptr || !mMenu->press(action))
            return false;
        settle();
        return true;
    }

    void FalloutChargenRuntime::settle()
    {
        if (mMenu == nullptr)
            return;
        if (mMenu->getOutcome() != FC::Outcome::Open)
        {
            finish();
            return;
        }
        if (FalloutChargenPresenter* shown = presenter())
            shown->show(mMenu->view());
    }

    void FalloutChargenRuntime::finish()
    {
        std::unique_ptr<FC::Menu> menu = std::move(mMenu);
        if (FalloutChargenPresenter* shown = presenter())
            shown->hide();
        const int id = menu->getMenuId();
        if (menu->getOutcome() == FC::Outcome::Cancelled)
        {
            Log(Debug::Info) << "Fallout chargen: menu " << id << " cancelled, nothing changed";
            return;
        }
        switch (mMenuKind)
        {
            case Request::Name:
            {
                const std::string& name = static_cast<const FC::NameEntry&>(*menu).getName();
                MWBase::Environment::get().getMechanicsManager()->setPlayerName(name);
                Log(Debug::Info) << "Fallout chargen: menu " << id << " done: the player's name is '" << name << "'";
                break;
            }
            case Request::RaceSex:
            {
                const auto& choice = static_cast<const FC::RaceSexMenu&>(*menu);
                readPlayerIdentity();
                if (const std::optional<std::uint32_t> race = choice.getRace(); race && *race < mRaceIds.size())
                    mRace = mRaceIds[*race];
                mSex = choice.getSex();
                const ESM4::Race* record = mScripts.getStore().get<ESM4::Race>().search(mRace);
                Log(Debug::Info) << "Fallout chargen: menu " << id << " done: the player is "
                                 << (record != nullptr ? record->mEditorId : mRace.toDebugString()) << ", "
                                 << (mSex == FC::Sex::Female ? "female" : "male");
                break;
            }
            case Request::VigorTester:
            case Request::SetSpecial:
            case Request::AddSpecial:
            {
                const FC::SpecialValues values = mMenuKind == Request::VigorTester
                    ? static_cast<const FC::VigorTester&>(*menu).getValues()
                    : static_cast<const FC::AttributeMenu&>(*menu).getResult();
                std::string list;
                for (std::size_t i = 0; i < FC::sSpecialCount; ++i)
                {
                    const int code = FalloutAV::sFirstAttribute + static_cast<int>(i);
                    // A redistribution sets the base from the permanent value
                    // the menu started from, as the original does.
                    Services::setBase(code, static_cast<float>(values[i]));
                    list += std::string(i ? " " : "") + std::string(FalloutAV::getName(code)) + " "
                        + std::to_string(values[i]);
                }
                Log(Debug::Info) << "Fallout chargen: menu " << id << " done: " << list;
                break;
            }
            case Request::SetTags:
            case Request::AddTags:
            {
                const std::vector<int> tags = static_cast<const FC::TagSkillMenu&>(*menu).getTags();
                std::string list;
                const auto chosen
                    = [&tags](int code) { return std::find(tags.begin(), tags.end(), code) != tags.end(); };
                // Untag first: the tags sit in the class's fixed slots, so a new
                // tag needs the slot of the one it replaces to be free.
                for (int code = FalloutAV::sFirstSkill; code < FalloutAV::sFirstSkill + FalloutAV::sSkillCount; ++code)
                    if (!chosen(code) && Services::isTagSkill(code))
                        Services::setTagSkill(code, false);
                for (int code = FalloutAV::sFirstSkill; code < FalloutAV::sFirstSkill + FalloutAV::sSkillCount; ++code)
                {
                    if (!chosen(code))
                        continue;
                    if (!Services::isTagSkill(code))
                        Services::setTagSkill(code, true);
                    list += std::string(list.empty() ? "" : " ") + std::string(FalloutAV::getName(code));
                }
                Log(Debug::Info) << "Fallout chargen: menu " << id << " done: tag skills " << list;
                break;
            }
            case Request::Traits:
            {
                std::string list;
                for (const std::size_t key : static_cast<const FC::TraitMenu&>(*menu).getChosen())
                {
                    Services::addPerk(mPerkIds[key]);
                    list += (list.empty() ? "" : " ") + mPerkIds[key].toDebugString();
                }
                Log(Debug::Info) << "Fallout chargen: menu " << id << " done: traits "
                                 << (list.empty() ? "none" : list);
                break;
            }
            case Request::LevelUp:
            {
                const auto& levelUp = static_cast<const FC::LevelUpMenu&>(*menu);
                Services::LevelUpChoices choices;
                choices.mSkills = levelUp.getSkillResults();
                if (const std::optional<std::size_t> perk = levelUp.getPerk())
                    choices.mPerk = mPerkIds[*perk];
                std::string list;
                for (const auto& [code, value] : choices.mSkills)
                    list += std::string(list.empty() ? "" : " ") + std::string(FalloutAV::getName(code)) + " "
                        + std::to_string(value);
                Services::completeLevelUp(choices);
                Log(Debug::Info) << "Fallout chargen: menu " << id << " done: level " << mLevel << ", skills " << list
                                 << ", perk " << (choices.mPerk ? choices.mPerk->toDebugString() : std::string("none"));
                break;
            }
        }
    }

    void FalloutChargenRuntime::sexChange(const MWWorld::Ptr& target, int sex, bool defaultFace)
    {
        const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
        if (!target.isEmpty() && target != player)
        {
            Log(Debug::Warning) << "Fallout SexChange: only the player's sex can change here (an NPC's comes from "
                                   "its record)";
            return;
        }
        readPlayerIdentity();
        const FC::Sex wanted = sex < 0 ? (mSex == FC::Sex::Male ? FC::Sex::Female : FC::Sex::Male)
                                       : (sex == 1 ? FC::Sex::Female : FC::Sex::Male);
        if (wanted == mSex)
            return;
        mSex = wanted;
        Log(Debug::Info) << "Fallout SexChange: the player is now " << (mSex == FC::Sex::Female ? "female" : "male")
                         << (defaultFace ? " (the race's default face is not drawn: the player is not an FNV NPC)"
                                         : "");
    }

    std::string FalloutChargenRuntime::describe() const
    {
        std::string out = mMenu != nullptr ? FC::describe(mMenu->view()) : std::string("no menu open");
        out += "\n  queued:";
        for (const Pending& pending : mQueue)
            out += std::string(" ") + requestName(pending.mRequest);
        const ESM4::Race* race = mScripts.getStore().get<ESM4::Race>().search(mRace);
        out += "\n  player: " + (race != nullptr ? race->mEditorId : std::string("(no race)")) + ", "
            + (mSex == FC::Sex::Female ? "female" : "male");
        return out;
    }

    void FalloutChargenRuntime::clear()
    {
        if (mMenu != nullptr && mPresenter != nullptr)
            mPresenter->hide();
        mMenu.reset();
        mQueue.clear();
        mPlans.clear();
        mIdentityRead = false;
        mRace = ESM::RefId();
        mSex = FC::Sex::Male;
        Services::reset();
    }
}
