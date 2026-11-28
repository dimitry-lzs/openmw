#include "procedures.hpp"

#include <array>
#include <vector>

namespace FalloutAI
{
    namespace
    {
        // FalloutNV.exe 0x011a3ff0: 49 pointers, one per procedure type, each
        // to its row of step codes ending on 54 (read from the executable;
        // the reference project names the table DAT_011a3ff0).
        const std::array<std::vector<int>, 49> sSteps = { {
            { 0, 54 }, // 0 explore: travel
            { 0, 1, 54 }, // 1 explore: wander
            { 0, 2, 54 }, // 2 explore: activate
            { 0, 3, 54 }, // 3 explore: acquire
            { 0, 4, 1, 54 }, // 4 sleep
            { 0, 5, 1, 54 }, // 5 eat
            { 13, 6, 54 }, // 6 follow with escort
            { 0, 13, 6, 54 }, // 7 ambush follow
            { 17, 14, 13, 7, 54 }, // 8 escort actor
            { 3, 7, 54 }, // 9 escort object
            { 0, 49, 13, 12, 54 }, // 10 dialogue
            { 8, 15, 34, 41, 54 }, // 11 alarm
            { 9, 54 }, // 12 combat
            { 14, 2, 54 }, // 13 activate
            { 16, 54 }, // 14 greet
            { 18, 54 }, // 15 observe combat
            { 19, 54 }, // 16 observe dialogue
            { 0, 20, 54 }, // 17 talk to dead
            { 15, 9, 54 }, // 18 combat, not in high
            { 10, 54 }, // 19 flee
            { 15, 21, 54 }, // 20 trespass
            { 22, 54 }, // 21 get up
            { 0, 2, 13, 54 }, // 22 explore NPC
            { 0, 23, 54 }, // 23 mount horse
            { 24, 54 }, // 24 dismount horse
            { 25, 54 }, // 25 do nothing
            { 0, 3, 1, 54 }, // 26 explore: acquire generic
            { 14, 27, 54 }, // 27 accompany
            { 3, 0, 28, 54 }, // 28 use item at
            { 29, 54 }, // 29 sandman
            { 0, 30, 54 }, // 30 ambush
            { 31, 54 }, // 31 surface
            { 34, 54 }, // 32 flee, not combat
            { 48, 36, 54 }, // 33 search
            { 37, 54 }, // 34 clear mount position
            { 38, 54 }, // 35 summon creature defend
            { 39, 54 }, // 36 avoid radiation
            { 0, 42, 54 }, // 37 sandbox
            { 44, 54 }, // 38 patrol
            { 0, 45, 54 }, // 39 explosion reaction
            { 46, 10, 54 }, // 40 grenade/mine reaction
            { 47, 54 }, // 41 guard
            { 21, 41, 54 }, // 42 steal warning
            { 21, 41, 54 }, // 43 pickpocket warning
            { 3, 0, 50, 54 }, // 44 use weapon
            { 6, 54 }, // 45 follow without escort
            { 51, 54 }, // 46 movement blocked
            { 52, 54 }, // 47 cannibal
            { 53, 54 }, // 48 back up
        } };

        constexpr std::array<std::string_view, 17> sTypeNames
            = { "Find", "Follow", "Escort", "Eat", "Sleep", "Wander", "Travel", "Accompany", "UseItemAt", "Ambush",
                  "FleeNotCombat", "CastMagic", "Sandbox", "Patrol", "Guard", "Dialogue", "UseWeapon" };
    }

    int getProcedureType(int packageType, bool hasTarget, bool hasSecondLocation)
    {
        switch (packageType)
        {
            case 0: // Find
                return hasTarget ? 3 : 0;
            case 1: // Follow
                if (!hasTarget)
                    return -1;
                return hasSecondLocation ? 7 : 45;
            case 2: // Escort
                return hasTarget ? 8 : -1;
            case 3:
                return 5; // Eat
            case 4:
                return 4; // Sleep
            case 5:
                return 1; // Wander
            case 6:
                return 0; // Travel
            case 7:
                return 27; // Accompany
            case 8:
                return 28; // UseItemAt
            case 9:
                return 30; // Ambush
            case 10:
                return 32; // FleeNotCombat
            case 12:
                return 37; // Sandbox
            case 13:
                return 38; // Patrol
            case 14:
                return 41; // Guard
            case 15:
                return 10; // Dialogue
            case 16:
                return 44; // UseWeapon
        }
        return -1;
    }

    std::span<const int> getProcedureSteps(int procedureType)
    {
        if (procedureType < 0 || procedureType >= static_cast<int>(sSteps.size()))
            return {};
        return sSteps[procedureType];
    }

    int getCurrentAIPackageValue(int packageType)
    {
        // Script::GetCurrentAIPackageConditionFunction (tesconditionfunctions.cpp).
        switch (packageType)
        {
            case 0:
            case 1:
            case 2:
            case 3:
            case 4:
                return packageType;
            case 5:
                return 13;
            case 6:
                return 14;
            case 7:
                return 15;
            case 8:
                return 16;
            case 9:
                return 17;
            case 10:
                return 18;
            case 11:
                return 19;
            case 12:
                return 36;
            case 13:
                return 37;
            case 14:
                return 35;
            case 15:
                return 34;
            case 16:
                return 33;
        }
        return -1;
    }

    int getCurrentAIProcedureValue(int step)
    {
        // Script::GetCurrentAIProcedureConditionFunction
        // (tesconditionfunctions.cpp). The sandbox step answers 45 here; the
        // game refines it by what the sandbox is doing at the moment (not
        // traced: its two sub-tables are data the decompilation leaves
        // unnamed).
        switch (step)
        {
            case 0:
                return 0;
            case 2:
                return 1;
            case 3:
                return 2;
            case 13:
                return 3;
            case 12:
                return 4;
            case 16:
                return 5;
            case 20:
                return 6;
            case 1:
                return 7;
            case 4:
                return 8;
            case 18:
                return 9;
            case 5:
                return 10;
            case 6:
                return 11;
            case 7:
                return 12;
            case 9:
                return 13;
            case 8:
                return 14;
            case 15:
                return 15;
            case 10:
                return 16;
            case 54:
                return 17;
            case 11:
                return 18;
            case 14:
                return 19;
            case 17:
                return 20;
            case 22:
                return 21;
            case 23:
                return 22;
            case 24:
                return 23;
            case 25:
                return 24;
            case 44:
                return 41;
            case 50:
                return 42;
            case 49:
                return 43;
            case 47:
                return 44;
            case 42:
                return 45;
            case 43:
                return 46;
            case 41:
                return 47;
            case 51:
                return 49;
            case 52:
                return 50;
        }
        if (step >= 27 && step <= 40)
            return step;
        return -1;
    }

    std::string_view getPackageTypeName(int packageType)
    {
        if (packageType < 0 || packageType >= static_cast<int>(sTypeNames.size()))
            return "Unknown";
        return sTypeNames[packageType];
    }
}
