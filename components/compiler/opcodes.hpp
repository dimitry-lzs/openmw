#ifndef COMPILER_OPCODES_H
#define COMPILER_OPCODES_H

namespace Compiler
{
    namespace Ai
    {
        const int opcodeAiTravel = 0x20000;
        const int opcodeAiTravelExplicit = 0x20001;
        const int opcodeAiEscort = 0x20002;
        const int opcodeAiEscortExplicit = 0x20003;
        const int opcodeGetAiPackageDone = 0x200007c;
        const int opcodeGetAiPackageDoneExplicit = 0x200007d;
        const int opcodeGetCurrentAiPackage = 0x20001ef;
        const int opcodeGetCurrentAiPackageExplicit = 0x20001f0;
        const int opcodeGetDetected = 0x20001f1;
        const int opcodeGetDetectedExplicit = 0x20001f2;
        const int opcodeAiWander = 0x20010;
        const int opcodeAiWanderExplicit = 0x20011;
        const int opcodeAIActivate = 0x2001e;
        const int opcodeAIActivateExplicit = 0x2001f;
        const int opcodeAiEscortCell = 0x20020;
        const int opcodeAiEscortCellExplicit = 0x20021;
        const int opcodeAiFollow = 0x20022;
        const int opcodeAiFollowExplicit = 0x20023;
        const int opcodeAiFollowCell = 0x20024;
        const int opcodeAiFollowCellExplicit = 0x20025;
        const int opcodeSetHello = 0x200015c;
        const int opcodeSetHelloExplicit = 0x200015d;
        const int opcodeSetFight = 0x200015e;
        const int opcodeSetFightExplicit = 0x200015f;
        const int opcodeSetFlee = 0x2000160;
        const int opcodeSetFleeExplicit = 0x2000161;
        const int opcodeSetAlarm = 0x2000162;
        const int opcodeSetAlarmExplicit = 0x2000163;
        const int opcodeModHello = 0x20001b7;
        const int opcodeModHelloExplicit = 0x20001b8;
        const int opcodeModFight = 0x20001b9;
        const int opcodeModFightExplicit = 0x20001ba;
        const int opcodeModFlee = 0x20001bb;
        const int opcodeModFleeExplicit = 0x20001bc;
        const int opcodeModAlarm = 0x20001bd;
        const int opcodeModAlarmExplicit = 0x20001be;
        const int opcodeGetHello = 0x20001bf;
        const int opcodeGetHelloExplicit = 0x20001c0;
        const int opcodeGetFight = 0x20001c1;
        const int opcodeGetFightExplicit = 0x20001c2;
        const int opcodeGetFlee = 0x20001c3;
        const int opcodeGetFleeExplicit = 0x20001c4;
        const int opcodeGetAlarm = 0x20001c5;
        const int opcodeGetAlarmExplicit = 0x20001c6;
        const int opcodeGetLineOfSight = 0x2000222;
        const int opcodeGetLineOfSightExplicit = 0x2000223;
        const int opcodeToggleAI = 0x2000224;
        const int opcodeGetTarget = 0x2000238;
        const int opcodeGetTargetExplicit = 0x2000239;
        const int opcodeStartCombat = 0x200023a;
        const int opcodeStartCombatExplicit = 0x200023b;
        const int opcodeStopCombat = 0x200023c;
        const int opcodeStopCombatExplicit = 0x200023d;
        const int opcodeFace = 0x200024c;
        const int opcodeFaceExplicit = 0x200024d;
    }

    namespace Animation
    {
        const int opcodeSkipAnim = 0x2000138;
        const int opcodeSkipAnimExplicit = 0x2000139;
        const int opcodePlayAnim = 0x20006;
        const int opcodePlayAnimExplicit = 0x20007;
        const int opcodeLoopAnim = 0x20008;
        const int opcodeLoopAnimExplicit = 0x20009;
    }

    namespace Cell
    {
        const int opcodeCellChanged = 0x2000000;
        const int opcodeTestCells = 0x200030e;
        const int opcodeTestInteriorCells = 0x200030f;
        const int opcodeCOC = 0x2000026;
        const int opcodeCOE = 0x2000226;
        const int opcodeGetInterior = 0x2000131;
        const int opcodeGetPCCell = 0x2000136;
        const int opcodeGetWaterLevel = 0x2000141;
        const int opcodeSetWaterLevel = 0x2000142;
        const int opcodeModWaterLevel = 0x2000143;
    }

    namespace Console
    {

    }

    namespace Container
    {
        const int opcodeAddItem = 0x2000076;
        const int opcodeAddItemExplicit = 0x2000077;
        const int opcodeGetItemCount = 0x2000078;
        const int opcodeGetItemCountExplicit = 0x2000079;
        const int opcodeRemoveItem = 0x200007a;
        const int opcodeRemoveItemExplicit = 0x200007b;
        const int opcodeEquip = 0x20001b3;
        const int opcodeEquipExplicit = 0x20001b4;
        const int opcodeGetArmorType = 0x20001d1;
        const int opcodeGetArmorTypeExplicit = 0x20001d2;
        const int opcodeHasItemEquipped = 0x20001d5;
        const int opcodeHasItemEquippedExplicit = 0x20001d6;
        const int opcodeHasSoulGem = 0x20001de;
        const int opcodeHasSoulGemExplicit = 0x20001df;
        const int opcodeGetWeaponType = 0x20001e0;
        const int opcodeGetWeaponTypeExplicit = 0x20001e1;
    }

    namespace Control
    {
        const int numberOfControls = 7;

        inline constexpr const char* controls[numberOfControls] = {
            "playercontrols",
            "playerfighting",
            "playerjumping",
            "playerlooking",
            "playermagic",
            "playerviewswitch",
            "vanitymode",
        };

        const int opcodeEnable = 0x200007e;
        const int opcodeDisable = 0x2000085;
        const int opcodeToggleCollision = 0x2000130;
        const int opcodeClearForceRun = 0x2000154;
        const int opcodeClearForceRunExplicit = 0x2000155;
        const int opcodeForceRun = 0x2000156;
        const int opcodeForceRunExplicit = 0x2000157;
        const int opcodeClearForceJump = 0x2000258;
        const int opcodeClearForceJumpExplicit = 0x2000259;
        const int opcodeForceJump = 0x200025a;
        const int opcodeForceJumpExplicit = 0x200025b;
        const int opcodeClearForceMoveJump = 0x200025c;
        const int opcodeClearForceMoveJumpExplicit = 0x200025d;
        const int opcodeForceMoveJump = 0x200025e;
        const int opcodeForceMoveJumpExplicit = 0x200025f;
        const int opcodeClearForceSneak = 0x2000158;
        const int opcodeClearForceSneakExplicit = 0x2000159;
        const int opcodeForceSneak = 0x200015a;
        const int opcodeForceSneakExplicit = 0x200015b;
        const int opcodeGetDisabled = 0x2000175;
        const int opcodeGetPcRunning = 0x20001c9;
        const int opcodeGetPcSneaking = 0x20001ca;
        const int opcodeGetForceRun = 0x20001cb;
        const int opcodeGetForceSneak = 0x20001cc;
        const int opcodeGetForceRunExplicit = 0x20001cd;
        const int opcodeGetForceSneakExplicit = 0x20001ce;
        const int opcodeGetForceJump = 0x2000260;
        const int opcodeGetForceMoveJump = 0x2000262;
        const int opcodeGetForceJumpExplicit = 0x2000261;
        const int opcodeGetForceMoveJumpExplicit = 0x2000263;
    }

    namespace Dialogue
    {
        const int opcodeJournal = 0x2000133;
        const int opcodeJournalExplicit = 0x200030b;
        const int opcodeSetJournalIndex = 0x2000134;
        const int opcodeGetJournalIndex = 0x2000135;
        const int opcodeFillJournal = 0x2000326;
        const int opcodeAddTopic = 0x200013a;
        const int opcodeChoice = 0x2000a;
        const int opcodeForceGreeting = 0x200014f;
        const int opcodeForceGreetingExplicit = 0x2000150;
        const int opcodeGoodbye = 0x2000152;
        const int opcodeSetReputation = 0x20001ad;
        const int opcodeModReputation = 0x20001ae;
        const int opcodeSetReputationExplicit = 0x20001af;
        const int opcodeModReputationExplicit = 0x20001b0;
        const int opcodeGetReputation = 0x20001b1;
        const int opcodeGetReputationExplicit = 0x20001b2;
        const int opcodeSameFaction = 0x20001b5;
        const int opcodeSameFactionExplicit = 0x20001b6;
        const int opcodeModFactionReaction = 0x2000242;
        const int opcodeSetFactionReaction = 0x20002ff;
        const int opcodeGetFactionReaction = 0x2000243;
        const int opcodeClearInfoActor = 0x2000245;
        const int opcodeClearInfoActorExplicit = 0x2000246;
    }

    namespace Gui
    {
        const int opcodeEnableBirthMenu = 0x200000e;
        const int opcodeEnableClassMenu = 0x200000f;
        const int opcodeEnableNameMenu = 0x2000010;
        const int opcodeEnableRaceMenu = 0x2000011;
        const int opcodeEnableStatsReviewMenu = 0x2000012;
        const int opcodeEnableInventoryMenu = 0x2000013;
        const int opcodeEnableMagicMenu = 0x2000014;
        const int opcodeEnableMapMenu = 0x2000015;
        const int opcodeEnableStatsMenu = 0x2000016;
        const int opcodeEnableRest = 0x2000017;
        const int opcodeEnableLevelupMenu = 0x2000300;
        const int opcodeShowRestMenu = 0x2000018;
        const int opcodeShowRestMenuExplicit = 0x2000234;
        const int opcodeGetButtonPressed = 0x2000137;
        const int opcodeToggleFogOfWar = 0x2000145;
        const int opcodeToggleFullHelp = 0x2000151;
        const int opcodeShowMap = 0x20001a0;
        const int opcodeFillMap = 0x20001a1;
        const int opcodeMenuTest = 0x2002c;
        const int opcodeToggleMenus = 0x200024b;
    }

    namespace Misc
    {
        const int opcodeXBox = 0x200000c;
        const int opcodeOnActivate = 0x200000d;
        const int opcodeOnActivateExplicit = 0x2000306;
        const int opcodeActivate = 0x2000075;
        const int opcodeActivateExplicit = 0x2000244;
        const int opcodeLock = 0x20004;
        const int opcodeLockExplicit = 0x20005;
        const int opcodeUnlock = 0x200008c;
        const int opcodeUnlockExplicit = 0x200008d;
        const int opcodeToggleCollisionDebug = 0x2000132;
        const int opcodeToggleCollisionBoxes = 0x20001ac;
        const int opcodeToggleWireframe = 0x200013b;
        const int opcodeFadeIn = 0x200013c;
        const int opcodeFadeOut = 0x200013d;
        const int opcodeFadeTo = 0x200013e;
        const int opcodeToggleWater = 0x2000144;
        const int opcodeToggleWorld = 0x20002f5;
        const int opcodeTogglePathgrid = 0x2000146;
        const int opcodeDontSaveObject = 0x2000153;
        const int opcodePcForce1stPerson = 0x20002f6;
        const int opcodePcForce3rdPerson = 0x20002f7;
        const int opcodePcGet3rdPerson = 0x20002f8;
        const int opcodeToggleVanityMode = 0x2000174;
        const int opcodeGetPcSleep = 0x200019f;
        const int opcodeGetPcJumping = 0x2000233;
        const int opcodeWakeUpPc = 0x20001a2;
        const int opcodeGetLocked = 0x20001c7;
        const int opcodeGetLockedExplicit = 0x20001c8;
        const int opcodeGetEffect = 0x20001cf;
        const int opcodeGetEffectExplicit = 0x20001d0;
        const int opcodeBetaComment = 0x2002d;
        const int opcodeBetaCommentExplicit = 0x2002e;
        const int opcodeAddSoulGem = 0x20001f3;
        const int opcodeAddSoulGemExplicit = 0x20001f4;
        const int opcodeRemoveSoulGem = 0x20027;
        const int opcodeRemoveSoulGemExplicit = 0x20028;
        const int opcodeDrop = 0x20001f8;
        const int opcodeDropExplicit = 0x20001f9;
        const int opcodeDropSoulGem = 0x20001fa;
        const int opcodeDropSoulGemExplicit = 0x20001fb;
        const int opcodeGetAttacked = 0x20001d3;
        const int opcodeGetAttackedExplicit = 0x20001d4;
        const int opcodeGetWeaponDrawn = 0x20001d7;
        const int opcodeGetWeaponDrawnExplicit = 0x20001d8;
        const int opcodeGetSpellReadied = 0x2000231;
        const int opcodeGetSpellReadiedExplicit = 0x2000232;
        const int opcodeGetSpellEffects = 0x20001db;
        const int opcodeGetSpellEffectsExplicit = 0x20001dc;
        const int opcodeGetCurrentTime = 0x20001dd;
        const int opcodeSetDelete = 0x20001e5;
        const int opcodeSetDeleteExplicit = 0x20001e6;
        const int opcodeGetSquareRoot = 0x20001e7;
        const int opcodeFall = 0x200020a;
        const int opcodeFallExplicit = 0x200020b;
        const int opcodeGetStandingPc = 0x200020c;
        const int opcodeGetStandingPcExplicit = 0x200020d;
        const int opcodeGetStandingActor = 0x200020e;
        const int opcodeGetStandingActorExplicit = 0x200020f;
        const int opcodeGetCollidingPc = 0x2000250;
        const int opcodeGetCollidingPcExplicit = 0x2000251;
        const int opcodeGetCollidingActor = 0x2000252;
        const int opcodeGetCollidingActorExplicit = 0x2000253;
        const int opcodeHurtStandingActor = 0x2000254;
        const int opcodeHurtStandingActorExplicit = 0x2000255;
        const int opcodeHurtCollidingActor = 0x2000256;
        const int opcodeHurtCollidingActorExplicit = 0x2000257;
        const int opcodeGetWindSpeed = 0x2000212;
        const int opcodePlayBink = 0x20001f7;
        const int opcodeGoToJail = 0x2000235;
        const int opcodePayFine = 0x2000236;
        const int opcodePayFineThief = 0x2000237;
        const int opcodeHitOnMe = 0x2000213;
        const int opcodeHitOnMeExplicit = 0x2000214;
        const int opcodeHitAttemptOnMe = 0x20002f9;
        const int opcodeHitAttemptOnMeExplicit = 0x20002fa;
        const int opcodeDisableTeleporting = 0x2000215;
        const int opcodeEnableTeleporting = 0x2000216;
        const int opcodeShowVars = 0x200021d;
        const int opcodeShowVarsExplicit = 0x200021e;
        const int opcodeShow = 0x2000304;
        const int opcodeShowExplicit = 0x2000305;
        const int opcodeToggleGodMode = 0x200021f;
        const int opcodeToggleScripts = 0x2000301;
        const int opcodeDisableLevitation = 0x2000220;
        const int opcodeEnableLevitation = 0x2000221;
        const int opcodeCast = 0x2000227;
        const int opcodeCastExplicit = 0x2000228;
        const int opcodeExplodeSpell = 0x2000229;
        const int opcodeExplodeSpellExplicit = 0x200022a;
        const int opcodeGetPcInJail = 0x200023e;
        const int opcodeGetPcTraveling = 0x200023f;
        const int opcodeAddToLevCreature = 0x20002fb;
        const int opcodeRemoveFromLevCreature = 0x20002fc;
        const int opcodeAddToLevItem = 0x20002fd;
        const int opcodeRemoveFromLevItem = 0x20002fe;
        const int opcodeShowSceneGraph = 0x2002f;
        const int opcodeShowSceneGraphExplicit = 0x20030;
        const int opcodeToggleBorders = 0x2000307;
        const int opcodeToggleNavMesh = 0x2000308;
        const int opcodeToggleActorsPaths = 0x2000309;
        const int opcodeSetNavMeshNumberToRender = 0x200030a;
        const int opcodeRepairedOnMe = 0x200030c;
        const int opcodeRepairedOnMeExplicit = 0x200030d;
        const int opcodeToggleRecastMesh = 0x2000310;
        const int opcodeMenuMode = 0x2000311;
        const int opcodeRandom = 0x2000312;
        const int opcodeScriptRunning = 0x2000313;
        const int opcodeStartScript = 0x2000314;
        const int opcodeStopScript = 0x2000315;
        const int opcodeGetSecondsPassed = 0x2000316;
        const int opcodeEnable = 0x2000317;
        const int opcodeDisable = 0x2000318;
        const int opcodeGetDisabled = 0x2000319;
        const int opcodeEnableExplicit = 0x200031a;
        const int opcodeDisableExplicit = 0x200031b;
        const int opcodeGetDisabledExplicit = 0x200031c;
        const int opcodeStartScriptExplicit = 0x200031d;
        const int opcodeHelp = 0x2000320;
        const int opcodeReloadLua = 0x2000321;
        const int opcodeTestModels = 0x2000325;
    }

    namespace Sky
    {
        const int opcodeToggleSky = 0x2000021;
        const int opcodeTurnMoonWhite = 0x2000022;
        const int opcodeTurnMoonRed = 0x2000023;
        const int opcodeGetMasserPhase = 0x2000024;
        const int opcodeGetSecundaPhase = 0x2000025;
        const int opcodeGetCurrentWeather = 0x200013f;
        const int opcodeChangeWeather = 0x2000140;
        const int opcodeModRegion = 0x20026;
    }

    namespace Sound
    {
        const int opcodeSay = 0x2000001;
        const int opcodeSayDone = 0x2000002;
        const int opcodeStreamMusic = 0x2000003;
        const int opcodePlaySound = 0x2000004;
        const int opcodePlaySoundVP = 0x2000005;
        const int opcodePlaySound3D = 0x2000006;
        const int opcodePlaySound3DVP = 0x2000007;
        const int opcodePlayLoopSound3D = 0x2000008;
        const int opcodePlayLoopSound3DVP = 0x2000009;
        const int opcodeStopSound = 0x200000a;
        const int opcodeGetSoundPlaying = 0x200000b;

        const int opcodeSayExplicit = 0x2000019;
        const int opcodeSayDoneExplicit = 0x200001a;
        const int opcodePlaySound3DExplicit = 0x200001b;
        const int opcodePlaySound3DVPExplicit = 0x200001c;
        const int opcodePlayLoopSound3DExplicit = 0x200001d;
        const int opcodePlayLoopSound3DVPExplicit = 0x200001e;
        const int opcodeStopSoundExplicit = 0x200001f;
        const int opcodeGetSoundPlayingExplicit = 0x2000020;
    }

    namespace Stats
    {
        const int numberOfAttributes = 8;
        const int numberOfDynamics = 3;
        const int numberOfSkills = 27;

        const int numberOfMagicEffects = 24;

        const int opcodeGetAttribute = 0x2000027;
        const int opcodeGetAttributeExplicit = 0x200002f;
        const int opcodeSetAttribute = 0x2000037;
        const int opcodeSetAttributeExplicit = 0x200003f;
        const int opcodeModAttribute = 0x2000047;
        const int opcodeModAttributeExplicit = 0x200004f;

        const int opcodeGetDynamic = 0x2000057;
        const int opcodeGetDynamicExplicit = 0x200005a;
        const int opcodeSetDynamic = 0x200005d;
        const int opcodeSetDynamicExplicit = 0x2000060;
        const int opcodeModDynamic = 0x2000063;
        const int opcodeModDynamicExplicit = 0x2000066;
        const int opcodeModCurrentDynamic = 0x2000069;
        const int opcodeModCurrentDynamicExplicit = 0x200006c;
        const int opcodeGetDynamicGetRatio = 0x200006f;
        const int opcodeGetDynamicGetRatioExplicit = 0x2000072;

        const int opcodeGetSkill = 0x200008e;
        const int opcodeGetSkillExplicit = 0x20000a9;
        const int opcodeSetSkill = 0x20000c4;
        const int opcodeSetSkillExplicit = 0x20000df;
        const int opcodeModSkill = 0x20000fa;
        const int opcodeModSkillExplicit = 0x2000115;

        const int opcodeGetMagicEffect = 0x2000264;
        const int opcodeGetMagicEffectExplicit = 0x200027c;
        const int opcodeSetMagicEffect = 0x2000294;
        const int opcodeSetMagicEffectExplicit = 0x20002ac;
        const int opcodeModMagicEffect = 0x20002c4;
        const int opcodeModMagicEffectExplicit = 0x20002dc;

        const int opcodeGetPCCrimeLevel = 0x20001ec;
        const int opcodeSetPCCrimeLevel = 0x20001ed;
        const int opcodeModPCCrimeLevel = 0x20001ee;

        const int opcodeAddSpell = 0x2000147;
        const int opcodeAddSpellExplicit = 0x2000148;
        const int opcodeRemoveSpell = 0x2000149;
        const int opcodeRemoveSpellExplicit = 0x200014a;
        const int opcodeGetSpell = 0x200014b;
        const int opcodeGetSpellExplicit = 0x200014c;

        const int opcodePCRaiseRank = 0x2000b;
        const int opcodePCLowerRank = 0x2000c;
        const int opcodePCJoinFaction = 0x2000d;
        const int opcodePCRaiseRankExplicit = 0x20029;
        const int opcodePCLowerRankExplicit = 0x2002a;
        const int opcodePCJoinFactionExplicit = 0x2002b;

        const int opcodeGetPCRank = 0x2000e;
        const int opcodeGetPCRankExplicit = 0x2000f;
        const int opcodeModDisposition = 0x200014d;
        const int opcodeModDispositionExplicit = 0x200014e;
        const int opcodeSetDisposition = 0x20001a4;
        const int opcodeSetDispositionExplicit = 0x20001a5;
        const int opcodeGetDisposition = 0x20001a6;
        const int opcodeGetDispositionExplicit = 0x20001a7;

        const int opcodeGetLevel = 0x200018c;
        const int opcodeGetLevelExplicit = 0x200018d;
        const int opcodeSetLevel = 0x200018e;
        const int opcodeSetLevelExplicit = 0x200018f;

        const int opcodeGetDeadCount = 0x20001a3;

        const int opcodeGetPCFacRep = 0x20012;
        const int opcodeGetPCFacRepExplicit = 0x20013;
        const int opcodeSetPCFacRep = 0x20014;
        const int opcodeSetPCFacRepExplicit = 0x20015;
        const int opcodeModPCFacRep = 0x20016;
        const int opcodeModPCFacRepExplicit = 0x20017;

        const int opcodeGetCommonDisease = 0x20001a8;
        const int opcodeGetCommonDiseaseExplicit = 0x20001a9;
        const int opcodeGetBlightDisease = 0x20001aa;
        const int opcodeGetBlightDiseaseExplicit = 0x20001ab;

        const int opcodeGetRace = 0x20001d9;
        const int opcodeGetRaceExplicit = 0x20001da;

        const int opcodePcExpelled = 0x20018;
        const int opcodePcExpelledExplicit = 0x20019;
        const int opcodePcExpell = 0x2001a;
        const int opcodePcExpellExplicit = 0x2001b;
        const int opcodePcClearExpelled = 0x2001c;
        const int opcodePcClearExpelledExplicit = 0x2001d;
        const int opcodeRaiseRank = 0x20001e8;
        const int opcodeRaiseRankExplicit = 0x20001e9;
        const int opcodeLowerRank = 0x20001ea;
        const int opcodeLowerRankExplicit = 0x20001eb;
        const int opcodeOnDeath = 0x20001fc;
        const int opcodeOnDeathExplicit = 0x2000205;
        const int opcodeOnMurder = 0x2000249;
        const int opcodeOnMurderExplicit = 0x200024a;
        const int opcodeOnKnockout = 0x2000240;
        const int opcodeOnKnockoutExplicit = 0x2000241;

        const int opcodeBecomeWerewolf = 0x2000217;
        const int opcodeBecomeWerewolfExplicit = 0x2000218;
        const int opcodeUndoWerewolf = 0x2000219;
        const int opcodeUndoWerewolfExplicit = 0x200021a;
        const int opcodeSetWerewolfAcrobatics = 0x200021b;
        const int opcodeSetWerewolfAcrobaticsExplicit = 0x200021c;
        const int opcodeIsWerewolf = 0x20001fd;
        const int opcodeIsWerewolfExplicit = 0x20001fe;

        const int opcodeGetWerewolfKills = 0x20001e2;

        const int opcodeRemoveSpellEffects = 0x200022b;
        const int opcodeRemoveSpellEffectsExplicit = 0x200022c;
        const int opcodeRemoveEffects = 0x200022d;
        const int opcodeRemoveEffectsExplicit = 0x200022e;
        const int opcodeResurrect = 0x200022f;
        const int opcodeResurrectExplicit = 0x2000230;

        const int opcodeGetStat = 0x200024e;
        const int opcodeGetStatExplicit = 0x200024f;

        const int opcodeGetPCVisionBonus = 0x2000322;
        const int opcodeSetPCVisionBonus = 0x2000323;
        const int opcodeModPCVisionBonus = 0x2000324;
    }

    namespace Transformation
    {
        const int opcodeSetScale = 0x2000164;
        const int opcodeSetScaleExplicit = 0x2000165;
        const int opcodeSetAngle = 0x2000166;
        const int opcodeSetAngleExplicit = 0x2000167;
        const int opcodeGetScale = 0x2000168;
        const int opcodeGetScaleExplicit = 0x2000169;
        const int opcodeGetAngle = 0x200016a;
        const int opcodeGetAngleExplicit = 0x200016b;
        const int opcodeGetPos = 0x2000190;
        const int opcodeGetPosExplicit = 0x2000191;
        const int opcodeSetPos = 0x2000192;
        const int opcodeSetPosExplicit = 0x2000193;
        const int opcodeGetStartingPos = 0x2000194;
        const int opcodeGetStartingPosExplicit = 0x2000195;
        const int opcodeGetStartingAngle = 0x2000210;
        const int opcodeGetStartingAngleExplicit = 0x2000211;
        const int opcodePosition = 0x2000196;
        const int opcodePositionExplicit = 0x2000197;
        const int opcodePositionCell = 0x2000198;
        const int opcodePositionCellExplicit = 0x2000199;

        const int opcodePlaceItemCell = 0x200019a;
        const int opcodePlaceItem = 0x200019b;
        const int opcodePlaceAtPc = 0x200019c;
        const int opcodePlaceAtMe = 0x200019d;
        const int opcodePlaceAtMeExplicit = 0x200019e;
        const int opcodeModScale = 0x20001e3;
        const int opcodeModScaleExplicit = 0x20001e4;
        const int opcodeRotate = 0x20001ff;
        const int opcodeRotateExplicit = 0x2000200;
        const int opcodeRotateWorld = 0x2000201;
        const int opcodeRotateWorldExplicit = 0x2000202;
        const int opcodeSetAtStart = 0x2000203;
        const int opcodeSetAtStartExplicit = 0x2000204;
        const int opcodeMove = 0x2000206;
        const int opcodeMoveExplicit = 0x2000207;
        const int opcodeMoveWorld = 0x2000208;
        const int opcodeMoveWorldExplicit = 0x2000209;
        const int opcodeResetActors = 0x20002f4;
        const int opcodeFixme = 0x2000302;
        const int opcodeGetDistance = 0x200031e;
        const int opcodeGetDistanceExplicit = 0x200031f;
    }

    // Fallout 3/New Vegas functions. Numbered from 0x3000000 to keep them
    // clear of Morrowind's, which end at 0x2000326.
    namespace Fallout
    {
        const int opcodeMissingFunction = 0x3000000;
        const int opcodeMissingFunctionValue = 0x3000001;
        // A reference used as a value: `set rBox to SomeREF`, `if rUser == Player`
        const int opcodeReferenceValue = 0x3000002;

        const int opcodeEnable = 0x3000010;
        const int opcodeEnableExplicit = 0x3000011;
        const int opcodeDisable = 0x3000012;
        const int opcodeDisableExplicit = 0x3000013;
        const int opcodeGetDisabled = 0x3000014;
        const int opcodeGetDisabledExplicit = 0x3000015;
        const int opcodeGetDead = 0x3000016;
        const int opcodeGetDeadExplicit = 0x3000017;
        const int opcodeGetSelf = 0x3000018;
        const int opcodeGetIsReference = 0x3000019;
        const int opcodeGetIsReferenceExplicit = 0x300001a;
        const int opcodeGetActionRef = 0x300001b;
        const int opcodeIsActionRef = 0x300001c;
        const int opcodeGetDistance = 0x300001d;
        const int opcodeGetDistanceExplicit = 0x300001e;
        const int opcodeGetSecondsPassed = 0x300001f;

        const int opcodeGetLinkedRef = 0x3000022;
        const int opcodeGetLinkedRefExplicit = 0x3000023;
        const int opcodeGetInCell = 0x3000024;
        const int opcodeGetInCellExplicit = 0x3000025;
        const int opcodeMarkForDelete = 0x3000026;
        const int opcodeMarkForDeleteExplicit = 0x3000027;
        const int opcodeGetRandomPercent = 0x300002a;
        const int opcodeUnlock = 0x300002b;
        const int opcodeUnlockExplicit = 0x300002c;

        // Actor values and character progression (0x3000200-0x30002ff)
        const int opcodeGetActorValue = 0x3000200;
        const int opcodeGetActorValueExplicit = 0x3000201;
        const int opcodeGetBaseActorValue = 0x3000202;
        const int opcodeGetBaseActorValueExplicit = 0x3000203;
        const int opcodeGetPermanentActorValue = 0x3000204;
        const int opcodeGetPermanentActorValueExplicit = 0x3000205;
        const int opcodeSetActorValue = 0x3000206;
        const int opcodeSetActorValueExplicit = 0x3000207;
        const int opcodeModActorValue = 0x3000208;
        const int opcodeModActorValueExplicit = 0x3000209;
        const int opcodeForceActorValue = 0x300020a;
        const int opcodeForceActorValueExplicit = 0x300020b;
        const int opcodeDamageActorValue = 0x300020c;
        const int opcodeDamageActorValueExplicit = 0x300020d;
        const int opcodeRestoreActorValue = 0x300020e;
        const int opcodeRestoreActorValueExplicit = 0x300020f;
        const int opcodeGetLevel = 0x3000210;
        const int opcodeGetLevelExplicit = 0x3000211;
        const int opcodeRewardXP = 0x3000212;
        const int opcodeRewardXPExplicit = 0x3000213;
        const int opcodeRewardKarma = 0x3000214;
        const int opcodeRewardKarmaExplicit = 0x3000215;
        const int opcodeGetXPForNextLevel = 0x3000216;
        const int opcodeGetXPForNextLevelExplicit = 0x3000217;
        const int opcodeGetHealthPercentage = 0x3000218;
        const int opcodeGetHealthPercentageExplicit = 0x3000219;
        const int opcodeGetWeaponHealthPerc = 0x300021a;
        const int opcodeGetWeaponHealthPercExplicit = 0x300021b;

        // Calls that take an optional argument live in segment 3, whose
        // opcodes are 17 bits wide. Morrowind's own end at 0x20030.
        const int opcodeActivate = 0x22000;
        const int opcodeActivateExplicit = 0x22001;
        const int opcodeMoveTo = 0x22002;
        const int opcodeMoveToExplicit = 0x22003;
        const int opcodeLock = 0x22004;
        const int opcodeLockExplicit = 0x22005;

        // Dialogue (segment 5 0x3000500-0x30005ff, segment 3 0x22500-0x225ff)
        const int opcodeSayTo = 0x22500;
        const int opcodeSayToExplicit = 0x22501;
        const int opcodeSay = 0x22502;
        const int opcodeSayExplicit = 0x22503;
        const int opcodeStartConversation = 0x22504;
        const int opcodeStartConversationExplicit = 0x22505;
        const int opcodeAddTopic = 0x3000500;
        const int opcodeGetTalkedToPC = 0x3000501;
        const int opcodeGetTalkedToPCExplicit = 0x3000502;
        const int opcodeIsTalking = 0x3000503;
        const int opcodeIsTalkingExplicit = 0x3000504;

        // Quests: stages, objectives, running state (0x3000100-0x30001ff).
        const int opcodeSetStage = 0x3000100;
        const int opcodeGetStage = 0x3000101;
        const int opcodeGetStageDone = 0x3000102;
        const int opcodeSetObjectiveDisplayed = 0x3000103;
        const int opcodeGetObjectiveDisplayed = 0x3000104;
        const int opcodeSetObjectiveCompleted = 0x3000105;
        const int opcodeGetObjectiveCompleted = 0x3000106;
        const int opcodeStartQuest = 0x3000107;
        const int opcodeStopQuest = 0x3000108;
        const int opcodeCompleteQuest = 0x3000109;
        const int opcodeGetQuestRunning = 0x300010a;
        const int opcodeGetQuestCompleted = 0x300010b;
        const int opcodeSetQuestDelay = 0x300010c;
        const int opcodeCompleteAllObjectives = 0x300010d;
        const int opcodeResetQuest = 0x300010e;
        const int opcodeForceActiveQuest = 0x300010f;
        // Queries quest scripts branch on, answered while unimplemented as 0.
        const int opcodeGetCurrentTime = 0x3000110;
        const int opcodeGetDayOfWeek = 0x3000111;
        const int opcodeIsInInterior = 0x3000112;
        const int opcodeIsInInteriorExplicit = 0x3000113;
        const int opcodeGetInWorldspace = 0x3000114;
        const int opcodeGetInWorldspaceExplicit = 0x3000115;
        const int opcodeGetInSameCell = 0x3000116;
        const int opcodeGetInSameCellExplicit = 0x3000117;
        const int opcodeGetGlobalValue = 0x3000118;
        const int opcodeIsInCombat = 0x3000119;
        const int opcodeIsInCombatExplicit = 0x300011a;
        const int opcodeGetButtonPressed = 0x300011b;

        // Messages and notes (segment 5 0x3000800-0x30008ff, segment 3
        // 0x22800-0x228ff). ShowMessage's variables and duration are optional.
        const int opcodeShowMessage = 0x22800;
        const int opcodeShowMessageExplicit = 0x22801;
        const int opcodeAddNote = 0x3000800;
        const int opcodeAddNoteExplicit = 0x3000801;
        const int opcodeRemoveNote = 0x3000802;
        const int opcodeRemoveNoteExplicit = 0x3000803;
        const int opcodeGetHasNote = 0x3000804;
        const int opcodeGetHasNoteExplicit = 0x3000805;
        // Character creation and level-up menus (segment 5 0x3000b00-0x3000bff,
        // segment 3 0x22b00-0x22bff)
        const int opcodeGetPlayerName = 0x3000b00;
        const int opcodeShowRaceMenu = 0x3000b01;
        const int opcodeSetSpecialPoints = 0x3000b02;
        const int opcodeAddSpecialPoints = 0x3000b03;
        const int opcodeAddTagSkills = 0x3000b04;
        const int opcodeShowTraitMenu = 0x3000b05;
        const int opcodeShowLoveTesterMenu = 0x22b00;
        const int opcodeSetTagSkills = 0x22b01;
        const int opcodeSexChange = 0x22b02;
        const int opcodeSexChangeExplicit = 0x22b03;
        // Factions and reputation (0x3000700-0x30007ff)
        const int opcodeAddToFaction = 0x3000700;
        const int opcodeAddToFactionExplicit = 0x3000701;
        const int opcodeRemoveFromFaction = 0x3000702;
        const int opcodeRemoveFromFactionExplicit = 0x3000703;
        const int opcodeRemoveFromAllFactions = 0x3000704;
        const int opcodeRemoveFromAllFactionsExplicit = 0x3000705;
        const int opcodeSetFactionRank = 0x3000706;
        const int opcodeSetFactionRankExplicit = 0x3000707;
        const int opcodeModFactionRank = 0x3000708;
        const int opcodeModFactionRankExplicit = 0x3000709;
        const int opcodeGetFactionRank = 0x300070a;
        const int opcodeGetFactionRankExplicit = 0x300070b;
        const int opcodeGetInFaction = 0x300070c;
        const int opcodeGetInFactionExplicit = 0x300070d;
        const int opcodeGetPCInFaction = 0x300070e;
        const int opcodeGetFactionReaction = 0x300070f;
        const int opcodeSetFactionReaction = 0x3000710;
        const int opcodeModFactionReaction = 0x3000711;
        const int opcodeGetFactionRelation = 0x3000712;
        const int opcodeGetFactionRelationExplicit = 0x3000713;
        const int opcodeGetFactionCombatReaction = 0x3000714;
        const int opcodeSameFaction = 0x3000715;
        const int opcodeSameFactionExplicit = 0x3000716;
        const int opcodeSameFactionAsPC = 0x3000717;
        const int opcodeSameFactionAsPCExplicit = 0x3000718;
        const int opcodeGetFactionRankDifference = 0x3000719;
        const int opcodeGetFactionRankDifferenceExplicit = 0x300071a;
        const int opcodeSetPCEnemyofFaction = 0x300071b;
        const int opcodeGetPCEnemyofFaction = 0x300071c;
        const int opcodeClearFactionPlayerEnemyFlag = 0x300071d;
        const int opcodeSetPCExpelled = 0x300071e;
        const int opcodeGetPCExpelled = 0x300071f;
        const int opcodeSetPCFactionAttack = 0x3000720;
        const int opcodeGetPCFactionAttack = 0x3000721;
        const int opcodeSetPCFactionMurder = 0x3000722;
        const int opcodeGetPCFactionMurder = 0x3000723;
        const int opcodeGetActorFactionPlayerEnemy = 0x3000724;
        const int opcodeGetActorFactionPlayerEnemyExplicit = 0x3000725;
        const int opcodeGetActorCrimePlayerEnemy = 0x3000726;
        const int opcodeGetActorCrimePlayerEnemyExplicit = 0x3000727;
        const int opcodeGetMajorCrimeCount = 0x3000728;
        const int opcodeGetMajorCrimeCountExplicit = 0x3000729;
        const int opcodeGetMinorCrimeCount = 0x300072a;
        const int opcodeGetMinorCrimeCountExplicit = 0x300072b;
        const int opcodeSendTrespassAlarm = 0x300072c;
        const int opcodeSendTrespassAlarmExplicit = 0x300072d;
        const int opcodeAddReputation = 0x300072e;
        const int opcodeAddReputationExact = 0x300072f;
        const int opcodeRemoveReputation = 0x3000730;
        const int opcodeRemoveReputationExact = 0x3000731;
        const int opcodeSetReputation = 0x3000732;
        const int opcodeGetReputation = 0x3000733;
        const int opcodeGetReputationPct = 0x3000734;
        const int opcodeGetReputationThreshold = 0x3000735;
        // Perks, tag skills and levelling (segment 5, 0x3000a00-0x3000aff;
        // with optional arguments segment 3, 0x22a00-0x22aff)
        const int opcodeAddPerk = 0x22a00;
        const int opcodeAddPerkExplicit = 0x22a01;
        const int opcodeRemovePerk = 0x22a02;
        const int opcodeRemovePerkExplicit = 0x22a03;
        const int opcodeHasPerk = 0x22a04;
        const int opcodeHasPerkExplicit = 0x22a05;
        const int opcodeSetPlayerTagSkill = 0x3000a00;
        const int opcodeSetPlayerTagSkillExplicit = 0x3000a01;
        const int opcodeIsPlayerTagSkill = 0x3000a02;
        const int opcodeIsPlayerTagSkillExplicit = 0x3000a03;
        const int opcodeAddSpecialPoints = 0x3000a04;
        const int opcodeAddSpecialPointsExplicit = 0x3000a05;
        const int opcodeAddTagSkills = 0x3000a06;
        const int opcodeAddTagSkillsExplicit = 0x3000a07;
        // ... and those with optional arguments (segment 3, 0x22700-0x227ff)
        const int opcodeSetEnemy = 0x22700;
        const int opcodeSetAlly = 0x22701;
        const int opcodeSendAssaultAlarm = 0x22702;
        const int opcodeSendAssaultAlarmExplicit = 0x22703;
        // Inventories (0x3000600-0x30006ff; optional arguments 0x22600-0x226ff)
        const int opcodeGetItemCount = 0x3000600;
        const int opcodeGetItemCountExplicit = 0x3000601;
        const int opcodeGetEquipped = 0x3000602;
        const int opcodeGetEquippedExplicit = 0x3000603;
        const int opcodeDrop = 0x3000604;
        const int opcodeDropExplicit = 0x3000605;
        const int opcodeAddItem = 0x22600;
        const int opcodeAddItemExplicit = 0x22601;
        const int opcodeRemoveItem = 0x22602;
        const int opcodeRemoveItemExplicit = 0x22603;
        const int opcodeEquipItem = 0x22604;
        const int opcodeEquipItemExplicit = 0x22605;
        const int opcodeUnequipItem = 0x22606;
        const int opcodeUnequipItemExplicit = 0x22607;
        const int opcodeAddItemHealthPercent = 0x22608;
        const int opcodeAddItemHealthPercentExplicit = 0x22609;
        const int opcodeRemoveAllItems = 0x2260a;
        const int opcodeRemoveAllItemsExplicit = 0x2260b;
        // World and actor commands (segment 5 0x3000c00-0x3000cff, segment 3
        // 0x22c00-0x22cff).
        // An expression with operands left over: the script stops there.
        const int opcodeExpressionError = 0x3000c00;
        const int opcodeAbs = 0x3000c01;
        const int opcodeSetDestroyed = 0x3000c02;
        const int opcodeSetDestroyedExplicit = 0x3000c03;
        const int opcodeGetDestroyed = 0x3000c04;
        const int opcodeGetDestroyedExplicit = 0x3000c05;
        const int opcodeSetOpenState = 0x3000c06;
        const int opcodeSetOpenStateExplicit = 0x3000c07;
        const int opcodeGetOpenState = 0x3000c08;
        const int opcodeGetOpenStateExplicit = 0x3000c09;
        const int opcodePlayIdle = 0x3000c0a;
        const int opcodePlayIdleExplicit = 0x3000c0b;
        const int opcodePlaySound3D = 0x3000c0c;
        const int opcodePlaySound3DExplicit = 0x3000c0d;
        const int opcodeSetPlayerTeammate = 0x3000c0e;
        const int opcodeSetPlayerTeammateExplicit = 0x3000c0f;
        const int opcodeGetPlayerTeammate = 0x3000c10;
        const int opcodeGetPlayerTeammateExplicit = 0x3000c11;
        const int opcodeGetPlayerTeammateCount = 0x3000c12;
        const int opcodeSetUnconscious = 0x3000c13;
        const int opcodeSetUnconsciousExplicit = 0x3000c14;
        const int opcodeGetUnconscious = 0x3000c15;
        const int opcodeGetUnconsciousExplicit = 0x3000c16;
        const int opcodeSetGhost = 0x3000c17;
        const int opcodeSetGhostExplicit = 0x3000c18;
        const int opcodeGetIsGhost = 0x3000c19;
        const int opcodeGetIsGhostExplicit = 0x3000c1a;
        const int opcodeGetIsID = 0x3000c1b;
        const int opcodeGetIsIDExplicit = 0x3000c1c;
        const int opcodeGetGameSetting = 0x3000c1d;
        const int opcodeSwapTexture = 0x3000c1e;
        // ... with optional arguments
        const int opcodeDisablePlayerControls = 0x22c00;
        const int opcodeDisablePlayerControlsExplicit = 0x22c01;
        const int opcodeEnablePlayerControls = 0x22c02;
        const int opcodeEnablePlayerControlsExplicit = 0x22c03;
        const int opcodeGetPlayerControlsDisabled = 0x22c04;
        const int opcodeGetPlayerControlsDisabledExplicit = 0x22c05;
        const int opcodePlaceAtMe = 0x22c06;
        const int opcodePlaceAtMeExplicit = 0x22c07;
        const int opcodeRemoveMe = 0x22c08;
        const int opcodeRemoveMeExplicit = 0x22c09;
        const int opcodeMoveToMarkerWithFade = 0x22c0a;
        const int opcodeMoveToMarkerWithFadeExplicit = 0x22c0b;
        const int opcodePlayGroup = 0x22c0c;
        const int opcodePlayGroupExplicit = 0x22c0d;
        const int opcodeIsAnimPlaying = 0x22c0e;
        const int opcodeIsAnimPlayingExplicit = 0x22c0f;
        const int opcodePlaySound = 0x22c10;
        const int opcodePlaySoundExplicit = 0x22c11;
        const int opcodeShowMap = 0x22c12;
        const int opcodeEnableFastTravel = 0x22c13;
        // AI packages (0x3000900-0x30009ff; optional arguments 0x22900-0x229ff)
        const int opcodeResetAI = 0x3000900;
        const int opcodeResetAIExplicit = 0x3000901;
        const int opcodeAddScriptPackage = 0x3000902;
        const int opcodeAddScriptPackageExplicit = 0x3000903;
        const int opcodeGetIsCurrentPackage = 0x3000904;
        const int opcodeGetIsCurrentPackageExplicit = 0x3000905;
        const int opcodeGetCurrentAIPackage = 0x3000906;
        const int opcodeGetCurrentAIPackageExplicit = 0x3000907;
        const int opcodeGetCurrentAIProcedure = 0x3000908;
        const int opcodeGetCurrentAIProcedureExplicit = 0x3000909;
        const int opcodeSetRestrained = 0x300090a;
        const int opcodeSetRestrainedExplicit = 0x300090b;
        const int opcodeGetRestrained = 0x300090c;
        const int opcodeGetRestrainedExplicit = 0x300090d;
        const int opcodeGetSitting = 0x300090e;
        const int opcodeGetSittingExplicit = 0x300090f;
        const int opcodeGetSleeping = 0x3000910;
        const int opcodeGetSleepingExplicit = 0x3000911;
        const int opcodeGetFurnitureMarkerID = 0x3000912;
        const int opcodeGetFurnitureMarkerIDExplicit = 0x3000913;
        const int opcodeIsCurrentFurnitureRef = 0x3000914;
        const int opcodeIsCurrentFurnitureRefExplicit = 0x3000915;
        const int opcodeIsCurrentFurnitureObj = 0x3000916;
        const int opcodeIsCurrentFurnitureObjExplicit = 0x3000917;
        const int opcodeEvaluatePackage = 0x22900;
        const int opcodeEvaluatePackageExplicit = 0x22901;
        const int opcodeRemoveScriptPackage = 0x22902;
        const int opcodeRemoveScriptPackageExplicit = 0x22903;
        const int opcodeLook = 0x22904;
        const int opcodeLookExplicit = 0x22905;
        const int opcodeStopLook = 0x22906;
        const int opcodeStopLookExplicit = 0x22907;
    }

    // Console-only debug access to the Fallout script runtime. Console
    // commands are compiled in the Morrowind dialect, so these are ordinary
    // Morrowind-shaped instructions that reach into the FNV side.
    namespace FalloutDebug
    {
        const int opcodeSetVar = 0x2000180;
        const int opcodeGetVar = 0x2000181;
        const int opcodeScriptStats = 0x2000182;
        const int opcodeActivate = 0x2000183;
        // conditions (CTDA)
        const int opcodeConditions = 0x3000420;
        const int opcodeConditionStats = 0x3000421;
        const int opcodeConditionsAll = 0x3000422;
        // Actor values (0x3000410-0x300041f)
        const int opcodeActorValues = 0x3000410;
        const int opcodeActorValueCall = 0x3000411;
        // Quests (0x3000400-0x300040f)
        const int opcodeQuestState = 0x3000400;
        const int opcodeQuestSetStage = 0x3000401;
        const int opcodeQuestList = 0x3000402;
        // AI packages (0x3000470-0x300047f)
        const int opcodePackages = 0x3000470;
        const int opcodePackageEvaluate = 0x3000471;
        const int opcodePackageAdd = 0x3000472;
        const int opcodePackageRemove = 0x3000473;
        // Messages and notes (0x3000460-0x300046f)
        const int opcodeShowMessage = 0x3000460;
        const int opcodePressButton = 0x3000461;
        const int opcodeNotes = 0x3000462;
        const int opcodeAddNote = 0x3000463;
        const int opcodeNotify = 0x3000464;
        const int opcodeMessages = 0x3000465;
        // Factions and reputation (0x3000450-0x300045f)
        const int opcodeFactions = 0x3000450;
        const int opcodeFactionState = 0x3000451;
        const int opcodeFactionCall = 0x3000452;
        const int opcodeReputations = 0x3000453;
        const int opcodeReputationCall = 0x3000454;
        const int opcodeFactionRelation = 0x3000455;
        // Inventories (0x3000440-0x300044f)
        const int opcodeInventory = 0x3000440;
        const int opcodeInventoryCall = 0x3000441;
        // Perks (0x3000480-0x300048f)
        const int opcodePerks = 0x3000480;
        const int opcodePerkChoices = 0x3000481;
        const int opcodePerkCall = 0x3000482;
        const int opcodePerkEntryPoint = 0x3000483;
        const int opcodeLevelUp = 0x3000484;
        const int opcodeTagSkill = 0x3000485;
        // Dialogue (0x3000430-0x300043f)
        const int opcodeDialogueTalk = 0x3000430;
        const int opcodeDialogueChoices = 0x3000431;
        const int opcodeDialogueChoose = 0x3000432;
        const int opcodeDialogueExplain = 0x3000433;
        const int opcodeDialogueSayTo = 0x3000434;
        const int opcodeDialogueBye = 0x3000435;
        // World and actor commands (0x30004a0-0x30004af)
        const int opcodeCommandState = 0x30004a0;
        const int opcodeControls = 0x30004a1;
        const int opcodePlaceAtMe = 0x30004a2;
        // Character creation menus (0x3000490-0x300049f)
        const int opcodeChargenState = 0x3000490;
        const int opcodeChargenOpen = 0x3000491;
        const int opcodeChargenText = 0x3000492;
        const int opcodeChargenSelect = 0x3000493;
        const int opcodeChargenIncrease = 0x3000494;
        const int opcodeChargenDecrease = 0x3000495;
        const int opcodeChargenSet = 0x3000496;
        const int opcodeChargenConfirm = 0x3000497;
        const int opcodeChargenBack = 0x3000498;
        const int opcodeChargenReset = 0x3000499;
        const int opcodeChargenCancel = 0x300049a;
        const int opcodeChargenWhen = 0x300049b;
    }

    namespace User
    {
        const int opcodeUser1 = 0x200016c;
        const int opcodeUser2 = 0x200016d;
        const int opcodeUser3 = 0x200016e;
        const int opcodeUser3Explicit = 0x200016f;
        const int opcodeUser4 = 0x2000170;
        const int opcodeUser4Explicit = 0x2000171;
    }
}

#endif
