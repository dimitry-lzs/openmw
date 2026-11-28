#include "falloutcommandextensions.hpp"

#include "extensions.hpp"
#include "opcodes.hpp"

namespace Compiler
{
    void registerFalloutCommandExtensions(Extensions& extensions)
    {
        using namespace Fallout;

        // Call sites in FalloutNV.esm's SCPT sources, quest stage, INFO, PACK
        // and TERM result scripts (workspace tools/fnv-commands-census.py
        // --calls). Argument forms are the game's own command table: an
        // optional argument is one the game gives a default.

        // Seven optional 0/1 flags each: movement, Pip-Boy, fighting, POV,
        // looking, rollover text, sneaking (the game's help text for the
        // command). Disable's default is 1 1 1 0 0 0 0, Enable's and the
        // query's all 1 (Script::DisablePlayerControlsFunction 0x005cae30,
        // EnablePlayerControlsFunction 0x005cad20,
        // GetPlayerControlsDisabledFunction 0x005caf40).
        extensions.registerInstruction("disableplayercontrols", "/lllllll", opcodeDisablePlayerControls,
            opcodeDisablePlayerControlsExplicit); // 151
        extensions.registerInstruction("enableplayercontrols", "/lllllll", opcodeEnablePlayerControls,
            opcodeEnablePlayerControlsExplicit); // 137
        extensions.registerFunction("getplayercontrolsdisabled", 'l', "/lllllll", opcodeGetPlayerControlsDisabled,
            opcodeGetPlayerControlsDisabledExplicit); // 3

        extensions.registerInstruction("setdestroyed", "l", opcodeSetDestroyed, opcodeSetDestroyedExplicit); // 267
        extensions.registerFunction("getdestroyed", 'l', "", opcodeGetDestroyed, opcodeGetDestroyedExplicit); // 26

        // PlaceAtMe <object> [count] [distance] [direction]; the new reference
        // is the value, for `set rRef to PlaceAtMe ...`.
        extensions.registerFunction("placeatme", 'l', "c/lll", opcodePlaceAtMe, opcodePlaceAtMeExplicit); // 263
        extensions.registerInstruction("removeme", "/l", opcodeRemoveMe, opcodeRemoveMeExplicit); // 92
        extensions.registerInstruction("movetomarkerwithfade", "c/fff", opcodeMoveToMarkerWithFade,
            opcodeMoveToMarkerWithFadeExplicit); // 236

        extensions.registerInstruction("setopenstate", "l", opcodeSetOpenState, opcodeSetOpenStateExplicit); // 161
        extensions.registerFunction("getopenstate", 'l', "", opcodeGetOpenState, opcodeGetOpenStateExplicit); // 41

        // PlayGroup <group> [flags]: the group is a name of the game's animation
        // group table (Forward, Left, ...); IsAnimPlaying's group is optional.
        extensions.registerInstruction("playgroup", "c/l", opcodePlayGroup, opcodePlayGroupExplicit); // 520
        extensions.registerFunction("isanimplaying", 'l', "/c", opcodeIsAnimPlaying, opcodeIsAnimPlayingExplicit); // 69
        extensions.registerInstruction("playidle", "c", opcodePlayIdle, opcodePlayIdleExplicit); // 198

        // PlaySound <sound> [attenuate]; PlaySound3D <sound> at its reference.
        extensions.registerInstruction("playsound", "c/l", opcodePlaySound, opcodePlaySoundExplicit); // 188
        extensions.registerInstruction("playsound3d", "c", opcodePlaySound3D, opcodePlaySound3DExplicit); // 70

        extensions.registerInstruction(
            "setplayerteammate", "l", opcodeSetPlayerTeammate, opcodeSetPlayerTeammateExplicit); // 139
        extensions.registerFunction(
            "getplayerteammate", 'l', "", opcodeGetPlayerTeammate, opcodeGetPlayerTeammateExplicit); // 20
        extensions.registerFunction("getplayerteammatecount", 'l', "", opcodeGetPlayerTeammateCount);
        extensions.registerInstruction(
            "setunconscious", "l", opcodeSetUnconscious, opcodeSetUnconsciousExplicit); // 107
        extensions.registerFunction(
            "getunconscious", 'l', "", opcodeGetUnconscious, opcodeGetUnconsciousExplicit); // 13
        extensions.registerInstruction("setghost", "l", opcodeSetGhost, opcodeSetGhostExplicit); // 42
        extensions.registerFunction("getisghost", 'l', "", opcodeGetIsGhost, opcodeGetIsGhostExplicit);

        extensions.registerFunction("getisid", 'l', "c", opcodeGetIsID, opcodeGetIsIDExplicit); // 87
        extensions.registerFunction("getgamesetting", 'f', "c", opcodeGetGameSetting); // 2
        extensions.registerFunction("getgs", 'f', "c", opcodeGetGameSetting); // 85
        // Abs <value>: twenty INFO results read `abs VFreeformSSHQ.TempTotal`.
        extensions.registerFunction("abs", 'f', "f", opcodeAbs);

        // Map markers and fast travel wait for a map; the end slides for the
        // end-game slide show. Registered so the scripts compile their
        // arguments rather than skipping them, and so the runs log the calls.
        extensions.registerInstruction("showmap", "c/l", opcodeShowMap); // 173
        extensions.registerInstruction("enablefasttravel", "/lll", opcodeEnableFastTravel); // 66
        extensions.registerInstruction("swaptexture", "cSS", opcodeSwapTexture); // 242
    }
}
