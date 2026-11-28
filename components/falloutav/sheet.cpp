#include "sheet.hpp"

#include <cmath>

namespace FalloutAV
{
    namespace
    {
        const Settings& defaultSettings()
        {
            static const Settings settings;
            return settings;
        }

        enum class ClampStyle
        {
            NotAboveZero,
            NotBelowZero,
        };

        float addClamped(float value, float delta, ClampStyle style)
        {
            const float result = value + delta;
            if (style == ClampStyle::NotAboveZero && result > 0.f)
                return 0.f;
            if (style == ClampStyle::NotBelowZero && result < 0.f)
                return 0.f;
            return result;
        }
    }

    Sheet::Sheet(const Profile& profile, const Settings& settings)
        : mProfile(profile)
        , mSettings(&settings)
        , mLevel(profile.mLevelField)
    {
    }

    const Settings& Sheet::getSettings() const
    {
        return mSettings != nullptr ? *mSettings : defaultSettings();
    }

    int Sheet::getLevel() const
    {
        if (mProfile.mPcLevelMult && mProfile.mKind != ActorKind::Player)
        {
            const int playerLevel = mPlayerLevel != nullptr ? *mPlayerLevel : 1;
            return recordLevel(mProfile.mLevelField, true, playerLevel, mProfile.mCalcMin, mProfile.mCalcMax);
        }
        return mLevel;
    }

    void Sheet::setLevel(int level)
    {
        mLevel = level;
        mProfile.mPcLevelMult = false;
    }

    void Sheet::setTagSkill(int code, bool tagged)
    {
        if (isSkill(code))
            mProfile.mTagSkills[code - sFirstSkill] = tagged;
    }

    float Sheet::getRecordValue(int code) const
    {
        if (mProfile.mKind == ActorKind::Creature)
        {
            if (code == Health)
                return creatureHealth(mProfile.mCreatureHealth, mProfile.mPcLevelMult, getLevel());
            if (hasFlag(code, Flag::CreatureCombatSkill))
                return creatureCombatSkill(
                    mProfile.mCreatureCombatSkill, mProfile.mPcLevelMult, getLevel(), getSettings());
        }
        if (code < 0 || code >= sCount)
            return 0.f;
        return mProfile.mRecord[code];
    }

    bool Sheet::isDerivedFor(int code) const
    {
        // Derived values are derived for everyone; the rest (skills, action
        // points, ...) only for the player, whose record values are ignored.
        return hasFlag(code, Flag::Derived) || hasFlag(code, Flag::DerivedForAll) || mProfile.mKind == ActorKind::Player
            || (mProfile.mPlayerTeammate && code == Health);
    }

    std::optional<float> Sheet::derive(int code) const
    {
        const Info* info = getInfo(code);
        if (info == nullptr)
            return std::nullopt;
        const Settings& s = getSettings();
        const bool player = mProfile.mKind == ActorKind::Player;
        const bool npc = mProfile.mKind == ActorKind::Npc;
        switch (info->mDerivation)
        {
            case Derivation::None:
                return std::nullopt;
            case Derivation::Skill:
            {
                const int attribute = getSkillAttribute(code);
                float value
                    = skillFromSpecial(s.mSkillBase[code - sFirstSkill], getClamped(attribute), getClamped(Luck), s);
                if (mProfile.mKind != ActorKind::Creature && mProfile.mTagSkills[code - sFirstSkill])
                    value += s.mTagSkillBonus;
                return value;
            }
            case Derivation::ActionPoints:
                return actionPoints(getClamped(Agility), s);
            case Derivation::CarryWeight:
                return carryWeight(getClamped(Strength), s);
            case Derivation::CritChance:
                return critChance(getClamped(Luck), s);
            case Derivation::HealRate:
                return healRate(static_cast<int>(std::floor(getClamped(Endurance))), s);
            case Derivation::Health:
            {
                const float endurance = clampValue(Endurance, getPermanent(Endurance));
                if (player)
                    return playerHealth(endurance, getLevel(), s);
                if (!npc)
                    return 0.f;
                if (mProfile.mAutoCalc)
                    return autoCalcNpcHealth(static_cast<int>(mProfile.mRecord[Endurance]), getLevel(),
                        static_cast<int>(mProfile.mRecord[Health]), s);
                return npcHealth(endurance, s);
            }
            case Derivation::Fatigue:
            {
                const float endurance = clampValue(Endurance, getPermanent(Endurance));
                if (player)
                    return playerFatigue(endurance, getLevel(), s);
                if (!npc)
                    return 0.f;
                if (mProfile.mAutoCalc)
                    return autoCalcNpcFatigue(static_cast<int>(mProfile.mRecord[Endurance]), getLevel(),
                        static_cast<int>(mProfile.mRecord[Fatigue]), s);
                return npcFatigue(endurance, s);
            }
            case Derivation::MeleeDamage:
                return meleeDamage(getClamped(Strength), s);
            case Derivation::PoisonResist:
                return poisonResist(getClamped(Endurance), s);
            case Derivation::RadResist:
                return radResist(getClamped(Endurance), s);
            case Derivation::BodyPartCondition:
                return s.mDefaultBodyPartCondition;
            case Derivation::UnarmedDamage:
                return unarmedDamage(getClamped(Unarmed), s);
            // What armour and the inventory add is not modelled yet: nothing.
            case Derivation::ArmorDamageResist:
            case Derivation::ArmorDamageThreshold:
            case Derivation::InventoryWeight:
                return 0.f;
        }
        return std::nullopt;
    }

    float Sheet::getBase(int code) const
    {
        if (code < 0 || code >= sCount)
            return 0.f;
        const float record = getRecordValue(code);
        const std::optional<float>& override = mBaseOverride[code];
        const bool skill = isSkill(code);
        if (override && !skill)
            return *override;
        if (mProfile.mKind == ActorKind::Creature && hasFlag(code, Flag::CreatureRecordValue))
            return record;
        if (!isDerivedFor(code))
            // The game reads the record here even when a script set the skill,
            // which makes SetAV on an NPC's skill do nothing; it takes here.
            return override ? *override : record;

        const float baseValue = override ? *override : record;
        const std::optional<float> derived = derive(code);
        if (!derived)
            return baseValue;
        if (hasFlag(code, Flag::AddsRecordValue) || override)
            return *derived + baseValue;
        return *derived;
    }

    float Sheet::getPermanent(int code) const
    {
        if (code < 0 || code >= sCount)
            return 0.f;
        if (hasFlag(code, Flag::Enumerated))
            return getBase(code);
        return getBase(code) + mPermanent[code];
    }

    float Sheet::getCurrent(int code) const
    {
        if (code < 0 || code >= sCount)
            return 0.f;
        if (hasFlag(code, Flag::Enumerated))
            return getBase(code);
        return getBase(code) + mPermanent[code] + mTemporary[code] + mDamage[code];
    }

    float Sheet::getModifier(Layer layer, int code) const
    {
        if (code < 0 || code >= sCount)
            return 0.f;
        switch (layer)
        {
            case Layer::Permanent:
                return mPermanent[code];
            case Layer::Temporary:
                return mTemporary[code];
            case Layer::Damage:
                return mDamage[code];
        }
        return 0.f;
    }

    std::optional<float> Sheet::getBaseOverride(int code) const
    {
        if (code < 0 || code >= sCount)
            return std::nullopt;
        return mBaseOverride[code];
    }

    void Sheet::setBase(int code, float value)
    {
        const Info* info = getInfo(code);
        if (info == nullptr)
            return;
        if ((info->mFlags & Flag::Enumerated) != 0)
        {
            if (value < 0.f)
                value = 0.f;
            else if (value >= static_cast<float>(info->mEnumCount))
                value = static_cast<float>(info->mEnumCount - 1);
        }
        if (isSkill(code) && isDerivedFor(code))
        {
            // A derived skill keeps its override as points on top of what it
            // derives (what the level-up menu adds), so the base comes out at
            // the value asked for and still follows the attributes after.
            mBaseOverride[code].reset();
            const std::optional<float> derived = derive(code);
            mBaseOverride[code] = derived ? value - *derived : value;
            return;
        }
        mBaseOverride[code] = value;
    }

    bool Sheet::modify(int code, float delta)
    {
        if (getInfo(code) == nullptr || hasFlag(code, Flag::Enumerated))
            return false;
        mPermanent[code] += delta;
        return true;
    }

    bool Sheet::force(int code, float value)
    {
        if (getInfo(code) == nullptr || hasFlag(code, Flag::Enumerated))
            return false;
        mPermanent[code] += value - getCurrent(code);
        return true;
    }

    void Sheet::applyDamage(int code, float delta)
    {
        if (delta < 0.f && hasFlag(code, Flag::DamageStopsAtZero))
        {
            const float total = getBase(code) + mDamage[code];
            if (total < -delta)
                delta = -total;
        }
        const ClampStyle style = hasFlag(code, Flag::Accumulates) ? ClampStyle::NotBelowZero : ClampStyle::NotAboveZero;
        mDamage[code] = addClamped(mDamage[code], delta, style);
    }

    bool Sheet::damage(int code, float amount)
    {
        if (getInfo(code) == nullptr || hasFlag(code, Flag::Enumerated))
            return false;
        applyDamage(code, hasFlag(code, Flag::Accumulates) ? amount : -std::abs(amount));
        return true;
    }

    bool Sheet::restore(int code, float amount)
    {
        if (getInfo(code) == nullptr || hasFlag(code, Flag::Enumerated))
            return false;
        const bool accumulates = hasFlag(code, Flag::Accumulates);
        const float delta = accumulates ? -amount : std::abs(amount);
        if (delta > 0.f && mDamage[code] < 0.f)
            applyDamage(code, delta);
        else if (accumulates && delta < 0.f)
            applyDamage(code, delta);
        return true;
    }

    void Sheet::modifyTemporary(int code, float delta)
    {
        if (code >= 0 && code < sCount)
            mTemporary[code] += delta;
    }
}
