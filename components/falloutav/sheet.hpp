#ifndef OPENMW_COMPONENTS_FALLOUTAV_SHEET_H
#define OPENMW_COMPONENTS_FALLOUTAV_SHEET_H

#include <array>
#include <optional>

#include "actorvalue.hpp"
#include "formulas.hpp"

namespace FalloutAV
{
    enum class ActorKind
    {
        Player,
        Npc,
        Creature,
    };

    /// What an actor's base record says about its actor values, and what the
    /// formulas need to know about the actor besides.
    struct Profile
    {
        ActorKind mKind = ActorKind::Npc;
        bool mAutoCalc = false;
        bool mPlayerTeammate = false;

        /// ACBS: the level, or with the PC level multiplier its thousandths, and
        /// the bounds the result is held within.
        int mLevelField = 1;
        bool mPcLevelMult = false;
        int mCalcMin = 0;
        int mCalcMax = 0;

        /// The record's value of each actor value where it gives one directly
        /// (SPECIAL, skills, base health, fatigue, AI values, speed, karma).
        std::array<float, sCount> mRecord{};
        /// Tagged by the actor's class.
        std::array<bool, sSkillCount> mTagSkills{};

        /// A creature's health and combat skill as stored, before the level
        /// multiplier scales them.
        int mCreatureHealth = 0;
        int mCreatureCombatSkill = 0;
    };

    /// The modifier layers a script call or an effect writes to.
    enum class Layer
    {
        /// ModAV and ForceAV: changes the actor keeps, which raise the maximum too.
        Permanent,
        /// Timed effects.
        Temporary,
        /// DamageAV/RestoreAV: never above zero (never below for values that accumulate).
        Damage,
    };

    /// One actor's actor values: the record (Profile), a base value override per
    /// actor value (SetAV), and the three modifier layers on top of it.
    ///
    /// base       = the record's value, the derived value, or both (getBase)
    /// permanent  = base + permanent modifier
    /// current    = base + permanent + temporary + damage modifiers
    class Sheet
    {
    public:
        Sheet() = default;
        Sheet(const Profile& profile, const Settings& settings);

        const Profile& getProfile() const { return mProfile; }
        const Settings& getSettings() const;

        /// For a level that is a multiple of the player's: where the player's level is.
        void setPlayerLevelSource(const int* playerLevel) { mPlayerLevel = playerLevel; }

        int getLevel() const;
        /// The player's level (and any actor's, for SetLevel-like changes).
        void setLevel(int level);

        /// Tag or untag a skill (the player's tag skills, which scripts and
        /// the character menus change): a tagged skill derives with the tag
        /// bonus. Nothing for a code that is not a skill.
        void setTagSkill(int code, bool tagged);

        float getBase(int code) const;
        float getPermanent(int code) const;
        float getCurrent(int code) const;
        /// The current value as read for use (clampValue).
        float getClamped(int code) const { return clampValue(code, getCurrent(code)); }
        float getModifier(Layer layer, int code) const;
        std::optional<float> getBaseOverride(int code) const;

        /// SetAV: the base becomes \a value (an enumeration's within its range).
        void setBase(int code, float value);
        /// ModAV: adds \a delta to the permanent modifier. False for an enumeration.
        bool modify(int code, float delta);
        /// ForceAV: moves the permanent modifier so the current value is \a value.
        bool force(int code, float value);
        /// DamageAV: takes \a amount away (adds it, for a value that accumulates).
        bool damage(int code, float amount);
        /// RestoreAV: gives back up to \a amount of damage (takes it away from a
        /// value that accumulates).
        bool restore(int code, float amount);
        /// Adds to the temporary layer, for timed effects.
        void modifyTemporary(int code, float delta);

        /// The derived part of a base value, if the actor value has one for this actor.
        std::optional<float> derive(int code) const;
        /// The record's value of \a code for this actor at its current level.
        float getRecordValue(int code) const;
        /// Does the base of \a code come from a derivation for this actor (rather
        /// than from the record alone)?
        bool isDerivedFor(int code) const;

    private:
        void applyDamage(int code, float delta);

        Profile mProfile;
        const Settings* mSettings = nullptr;
        const int* mPlayerLevel = nullptr;
        int mLevel = 1;
        std::array<std::optional<float>, sCount> mBaseOverride{};
        std::array<float, sCount> mPermanent{};
        std::array<float, sCount> mTemporary{};
        std::array<float, sCount> mDamage{};
    };
}

#endif
