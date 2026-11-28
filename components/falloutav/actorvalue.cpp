#include "actorvalue.hpp"

#include <algorithm>
#include <array>

#include <components/misc/strings/algorithm.hpp>

namespace FalloutAV
{
    namespace
    {
        using D = Derivation;
        using S = Section;

        // Name, section and behaviour of each actor value, in code order. The
        // flag words are the game's (they are what the Flag constants decode),
        // so a value behaves as it does in the game wherever a flag decides it.
        constexpr std::array<Info, sCount> sTable{ {
            { Aggression, "Aggression", S::AI, 0x101, D::None, 4 },
            { Confidence, "Confidence", S::AI, 0x101, D::None, 5 },
            { Energy, "Energy", S::AI, 0x1, D::None },
            { Responsibility, "Responsibility", S::AI, 0x1, D::None },
            { Mood, "Mood", S::AI, 0x101, D::None, 9 },
            { Strength, "Strength", S::Attribute, 0x8009, D::None },
            { Perception, "Perception", S::Attribute, 0x8009, D::None },
            { Endurance, "Endurance", S::Attribute, 0x8009, D::None },
            { Charisma, "Charisma", S::Attribute, 0x8009, D::None },
            { Intelligence, "Intelligence", S::Attribute, 0x8009, D::None },
            { Agility, "Agility", S::Attribute, 0x8009, D::None },
            { Luck, "Luck", S::Attribute, 0x8009, D::None },
            { ActionPoints, "ActionPoints", S::Derived, 0x0, D::ActionPoints },
            { CarryWeight, "CarryWeight", S::Derived, 0x801, D::CarryWeight },
            { CritChance, "CritChance", S::Derived, 0x800, D::CritChance },
            { HealRate, "HealRate", S::Derived, 0x801, D::HealRate },
            { Health, "Health", S::Derived, 0x10c1, D::Health },
            { MeleeDamage, "MeleeDamage", S::Derived, 0x800, D::MeleeDamage },
            { DamageResist, "DamageResist", S::Resistance, 0x800, D::ArmorDamageResist },
            { PoisonResist, "PoisonResist", S::Resistance, 0x800, D::PoisonResist },
            { RadResist, "RadResist", S::Resistance, 0x800, D::RadResist },
            { SpeedMult, "SpeedMult", S::Derived, 0x801, D::None },
            { Fatigue, "Fatigue", S::Derived, 0x1841, D::Fatigue },
            { Karma, "Karma", S::Derived, 0x4000, D::None },
            { XP, "XP", S::Derived, 0x4000, D::None },
            { PerceptionCondition, "PerceptionCondition", S::Condition, 0x821, D::BodyPartCondition },
            { EnduranceCondition, "EnduranceCondition", S::Condition, 0x821, D::BodyPartCondition },
            { LeftAttackCondition, "LeftAttackCondition", S::Condition, 0x821, D::BodyPartCondition },
            { RightAttackCondition, "RightAttackCondition", S::Condition, 0x821, D::BodyPartCondition },
            { LeftMobilityCondition, "LeftMobilityCondition", S::Condition, 0x821, D::BodyPartCondition },
            { RightMobilityCondition, "RightMobilityCondition", S::Condition, 0x821, D::BodyPartCondition },
            { BrainCondition, "BrainCondition", S::Condition, 0x820, D::BodyPartCondition },
            { Barter, "Barter", S::Skill, 0x10, D::Skill },
            // Big Guns is a Fallout 3 skill that New Vegas folds into Guns: it
            // keeps a value but nothing derives it.
            { BigGuns, "BigGuns", S::Skill, 0x2000, D::None },
            { EnergyWeapons, "EnergyWeapons", S::Skill, 0x410, D::Skill },
            { Explosives, "Explosives", S::Skill, 0x410, D::Skill },
            { Lockpick, "Lockpick", S::Skill, 0x10, D::Skill },
            { Medicine, "Medicine", S::Skill, 0x10, D::Skill },
            { MeleeWeapons, "MeleeWeapons", S::Skill, 0x410, D::Skill },
            { Repair, "Repair", S::Skill, 0x10, D::Skill },
            { Science, "Science", S::Skill, 0x10, D::Skill },
            { Guns, "Guns", S::Skill, 0x410, D::Skill },
            { Sneak, "Sneak", S::Skill, 0x11, D::Skill },
            { Speech, "Speech", S::Skill, 0x10, D::Skill },
            { Survival, "Survival", S::Skill, 0x10, D::Skill },
            { Unarmed, "Unarmed", S::Skill, 0x410, D::Skill },
            { InventoryWeight, "InventoryWeight", S::Derived, 0x1, D::InventoryWeight },
            { Paralysis, "Paralysis", S::Status, 0x1, D::None },
            { Invisibility, "Invisibility", S::Status, 0x0, D::None },
            { Chameleon, "Chameleon", S::Status, 0x0, D::None },
            { NightEye, "NightEye", S::Status, 0x0, D::None },
            { Turbo, "Turbo", S::Status, 0x0, D::None },
            { FireResist, "FireResist", S::Resistance, 0x0, D::None },
            { WaterBreathing, "WaterBreathing", S::Status, 0x1, D::None },
            { RadiationRads, "RadiationRads", S::Status, 0x220, D::None },
            { BloodyMess, "BloodyMess", S::Status, 0x0, D::None },
            { UnarmedDamage, "UnarmedDamage", S::Derived, 0x800, D::UnarmedDamage },
            { Assistance, "Assistance", S::AI, 0x101, D::None, 3 },
            { ElectricResist, "ElectricResist", S::Resistance, 0x0, D::None },
            { FrostResist, "FrostResist", S::Resistance, 0x0, D::None },
            { EnergyResist, "EnergyResist", S::Resistance, 0x0, D::None },
            { EmpResist, "EmpResist", S::Resistance, 0x0, D::None },
            { Code(62), "Variable01", S::Variable, 0x0, D::None },
            { Code(63), "Variable02", S::Variable, 0x0, D::None },
            { Code(64), "Variable03", S::Variable, 0x0, D::None },
            { Code(65), "Variable04", S::Variable, 0x0, D::None },
            { Code(66), "Variable05", S::Variable, 0x0, D::None },
            { Code(67), "Variable06", S::Variable, 0x0, D::None },
            { Code(68), "Variable07", S::Variable, 0x0, D::None },
            { Code(69), "Variable08", S::Variable, 0x0, D::None },
            { Code(70), "Variable09", S::Variable, 0x0, D::None },
            { Code(71), "Variable10", S::Variable, 0x0, D::None },
            { IgnoreCrippledLimbs, "IgnoreCrippledLimbs", S::Variable, 0x1, D::None },
            { Dehydration, "Dehydration", S::Status, 0x221, D::None },
            { Hunger, "Hunger", S::Status, 0x221, D::None },
            // The game spells it this way, and scripts have to as well.
            { SleepDeprivation, "SleepDeprevation", S::Status, 0x221, D::None },
            { DamageThreshold, "DamageThreshold", S::Resistance, 0x800, D::ArmorDamageThreshold },
        } };

        constexpr bool checkOrder()
        {
            for (int i = 0; i < sCount; ++i)
                if (sTable[i].mCode != i)
                    return false;
            return true;
        }
        static_assert(checkOrder(), "the table is indexed by code");
    }

    const Info* getInfo(int code)
    {
        if (code < 0 || code >= sCount)
            return nullptr;
        return &sTable[code];
    }

    std::optional<Code> findByName(std::string_view name)
    {
        for (const Info& info : sTable)
            if (Misc::StringUtils::ciEqual(info.mName, name))
                return info.mCode;
        return std::nullopt;
    }

    std::string_view getName(int code)
    {
        const Info* info = getInfo(code);
        return info == nullptr ? std::string_view() : info->mName;
    }

    bool hasFlag(int code, std::uint32_t flag)
    {
        const Info* info = getInfo(code);
        return info != nullptr && (info->mFlags & flag) != 0;
    }

    float clampValue(int code, float value)
    {
        if (hasFlag(code, Flag::Skill))
            return std::clamp(value, 0.f, 100.f);
        if (hasFlag(code, Flag::Attribute))
            return std::clamp(value, hasFlag(code, Flag::MinimumOne) ? 1.f : 0.f, 10.f);
        return value;
    }

    std::uint32_t getAvifFormId(int code)
    {
        // The FormId's section is not the table's: everything that is not an
        // attribute, a derived value (12-31), a skill or an AI value counts as
        // the "status" section, resistances and variables included.
        int section = 5;
        int index = code - InventoryWeight;
        if (isAttribute(code))
        {
            section = 0;
            index = code - sFirstAttribute;
        }
        else if (code >= ActionPoints && code <= BrainCondition)
        {
            section = 1;
            index = code - ActionPoints;
        }
        else if (isSkill(code))
        {
            section = 2;
            index = code - sFirstSkill;
        }
        else if (code >= Aggression && code <= Mood)
        {
            section = 3;
            index = code;
        }
        return static_cast<std::uint32_t>(1000 + 100 * section + index);
    }
}
