#ifndef OPENMW_COMPONENTS_FALLOUTAV_ACTORVALUE_H
#define OPENMW_COMPONENTS_FALLOUTAV_ACTORVALUE_H

#include <cstdint>
#include <optional>
#include <string_view>

/// Fallout 3/New Vegas actor values: SPECIAL, skills, derived statistics and the
/// rest of the 77 numbers the game keeps per actor. The codes are the game's own
/// actor value numbers, the ones condition (CTDA) parameters and the compiled
/// script data use; the names are the ones scripts write (`GetAV Strength`).
namespace FalloutAV
{
    enum Code : int
    {
        Aggression = 0,
        Confidence = 1,
        Energy = 2,
        Responsibility = 3,
        Mood = 4,
        Strength = 5,
        Perception = 6,
        Endurance = 7,
        Charisma = 8,
        Intelligence = 9,
        Agility = 10,
        Luck = 11,
        ActionPoints = 12,
        CarryWeight = 13,
        CritChance = 14,
        HealRate = 15,
        Health = 16,
        MeleeDamage = 17,
        DamageResist = 18,
        PoisonResist = 19,
        RadResist = 20,
        SpeedMult = 21,
        Fatigue = 22,
        Karma = 23,
        XP = 24,
        PerceptionCondition = 25,
        EnduranceCondition = 26,
        LeftAttackCondition = 27,
        RightAttackCondition = 28,
        LeftMobilityCondition = 29,
        RightMobilityCondition = 30,
        BrainCondition = 31,
        Barter = 32,
        BigGuns = 33,
        EnergyWeapons = 34,
        Explosives = 35,
        Lockpick = 36,
        Medicine = 37,
        MeleeWeapons = 38,
        Repair = 39,
        Science = 40,
        Guns = 41,
        Sneak = 42,
        Speech = 43,
        Survival = 44,
        Unarmed = 45,
        InventoryWeight = 46,
        Paralysis = 47,
        Invisibility = 48,
        Chameleon = 49,
        NightEye = 50,
        Turbo = 51,
        FireResist = 52,
        WaterBreathing = 53,
        RadiationRads = 54,
        BloodyMess = 55,
        UnarmedDamage = 56,
        Assistance = 57,
        ElectricResist = 58,
        FrostResist = 59,
        EnergyResist = 60,
        EmpResist = 61,
        Variable01 = 62,
        Variable10 = 71,
        IgnoreCrippledLimbs = 72,
        Dehydration = 73,
        Hunger = 74,
        SleepDeprivation = 75,
        DamageThreshold = 76,
    };

    constexpr int sCount = 77;
    constexpr int sFirstAttribute = Strength;
    constexpr int sAttributeCount = 7;
    constexpr int sFirstSkill = Barter;
    constexpr int sSkillCount = 14;

    enum class Section
    {
        Attribute,
        Derived,
        Skill,
        AI,
        Condition,
        Status,
        Resistance,
        Variable,
    };

    /// How an actor value's base is worked out when the record does not simply
    /// give it (see Sheet::getBase).
    enum class Derivation
    {
        None,
        Skill,
        ActionPoints,
        CarryWeight,
        CritChance,
        HealRate,
        Health,
        MeleeDamage,
        ArmorDamageResist,
        PoisonResist,
        RadResist,
        Fatigue,
        BodyPartCondition,
        UnarmedDamage,
        InventoryWeight,
        ArmorDamageThreshold,
    };

    /// The behaviour bits each actor value carries in the game.
    namespace Flag
    {
        /// Attributes: clamped to 0..10 (1..10 with MinimumOne) when read.
        constexpr std::uint32_t Attribute = 0x8;
        /// Skills: clamped to 0..100 when read.
        constexpr std::uint32_t Skill = 0x10;
        /// Damage cannot take the value below zero.
        constexpr std::uint32_t DamageStopsAtZero = 0x20;
        /// The record's own value is added on top of the derived one (health, fatigue).
        constexpr std::uint32_t AddsRecordValue = 0x40;
        /// Derived for every actor, not only for the player (health).
        constexpr std::uint32_t DerivedForAll = 0x80;
        /// An enumeration (aggression, confidence, ...): set only, within its range.
        constexpr std::uint32_t Enumerated = 0x100;
        /// "Damage" adds up instead of taking away (radiation, hunger, thirst, sleep).
        constexpr std::uint32_t Accumulates = 0x200;
        /// A creature's combat skill stands in for it.
        constexpr std::uint32_t CreatureCombatSkill = 0x400;
        /// Derived (from SPECIAL or a game setting) for every actor.
        constexpr std::uint32_t Derived = 0x800;
        /// A creature keeps the value its record gives.
        constexpr std::uint32_t CreatureRecordValue = 0x1000;
        /// Scripts and the console may not change it (karma, experience).
        constexpr std::uint32_t ScriptLocked = 0x4000;
        constexpr std::uint32_t MinimumOne = 0x8000;
    }

    struct Info
    {
        Code mCode;
        std::string_view mName;
        Section mSection;
        std::uint32_t mFlags;
        Derivation mDerivation;
        /// Number of named states of an Enumerated value.
        int mEnumCount = 0;
    };

    /// Null for a code outside 0..76.
    const Info* getInfo(int code);

    /// The code a script name stands for, matched without regard to case.
    std::optional<Code> findByName(std::string_view name);

    /// The name scripts write for \a code, or an empty view.
    std::string_view getName(int code);

    bool hasFlag(int code, std::uint32_t flag);
    inline bool isAttribute(int code)
    {
        return code >= sFirstAttribute && code < sFirstAttribute + sAttributeCount;
    }
    inline bool isSkill(int code)
    {
        return code >= sFirstSkill && code < sFirstSkill + sSkillCount;
    }

    /// The value as it is read for use: an attribute within 0..10 (or 1..10), a
    /// skill within 0..100, anything else as it is.
    float clampValue(int code, float value);

    /// The FormId of the game's AVIF record for \a code (AV<name> in the master
    /// file): 1000 + 100 * section + the code's index in its section.
    std::uint32_t getAvifFormId(int code);
}

#endif
