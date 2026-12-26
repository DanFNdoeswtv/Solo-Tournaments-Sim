#pragma once

struct FConfiguration
{
    // Server
    static inline auto DefaultPlaylist = L"/Game/Athena/Playlists/Playlist_DefaultSquad.Playlist_DefaultSquad";
    static inline auto Playlist = L"/Game/Athena/Playlists/Playlist_DefaultSquad.Playlist_DefaultSquad";
    static inline auto Port = 7777;
    static inline auto MaxTickRate = 180;
    static inline auto bEnableIris = true;
    static inline auto bJoinInProgress = false;
    static inline auto bAutoRestart = false;
    static inline auto bForceRespawns = false; // build the client with this too
    static inline auto bKeepInventory = false;
    static inline auto bEnableCheats = true;
    static inline auto bConsoleLogs = false; // show the log in the server window
    static inline constexpr auto bGUI = true; // true = ImGui server window (false = plain console)
    static inline constexpr auto bServerLogWindow = true; // with bGUI, also spawn a separate console window for live gameserver logs
    static inline constexpr auto bCustomCrashReporter = true;
    static inline constexpr auto bUseStdoutLog = false;
    static inline auto bLogClientRequests = false;
    static inline constexpr auto WebhookURL = ""; // optional, receives the server status

    // Game mode
    static inline auto bAskMode = true; // ask for arena (1) or tournament (2) at startup
    static inline int AskModeTime = 60; // seconds before bTournament is used
    static inline bool bTournament = false;
    static inline auto bJoinWithF5 = true;
    static inline constexpr auto JoinAddress = L"127.0.0.1";

    // Solo Cash Cup (Compete tab): tournament mode boots the ShowdownAlt Solo playlist and reports real
    // match results to the backend so points, matches and rank stay in sync with CashCup/points.json.
    static inline auto TournamentPlaylist = L"/Game/Athena/Playlists/Showdown/Playlist_ShowdownAlt_Solo.Playlist_ShowdownAlt_Solo";
    static inline auto TournamentPlaylistName = L"Playlist_ShowdownAlt_Solo";
    static inline auto TournamentId = L"epicgames_S24_SoloCashCup";
    static inline auto BackendHost = L"127.0.0.1";
    static inline int BackendPort = 3551;
    static inline bool bReportTournament = true;
    static inline int CashCupMaxMatches = 10;
    static inline int CashCupElimination = 2; // points per elimination, uncapped
    // Solo Cash Cup Round 1 placement points, index 0 = 1st ... index 49 = 50th.
    static inline int CashCupPlacementPoints[50] = {
        60, 53, 49, 47, 46, 45, 44, 43, 42, 41,
        40, 39, 38, 37, 36, 35, 34, 33, 32, 31,
        30, 29, 28, 27, 26, 25, 24, 23, 22, 21,
        20, 19, 18, 17, 16, 15, 14, 13, 12, 11,
        10, 9, 8, 7, 6, 5, 4, 3, 2, 1
    };

    // Arena and tournament points
    static inline auto bArenaPoints = true;
    static inline auto bArenaHud = true;
    static inline int ArenaElimination = 20;
    static inline int ArenaPlaces[4] = { 50, 25, 10, 5 }; // players left
    static inline int ArenaPlacePoints[4] = { 30, 60, 30, 30 };
    static inline int ArenaVictory = 60;

    // Match
    static inline auto bLateGame = false;
    static inline auto LateGameZone = 3; // starting zone
    static inline auto bLateGameLongZone = false;
    static inline auto SiphonAmount = 50; // 0 = off
    static inline auto bRevealMap = true;
    static inline auto bFixIsland = true;
    static inline auto bVictorySlowMotion = true;
    static inline float VictorySlowMotionTime = 3.f; // seconds
    static inline float VictorySlowMotionSpeed = 0.1f;
    static inline auto bSpectateAfterDeath = true;
    static inline float SpectateDelay = 4.f; // seconds
    static inline float SpectateSwitchDelay = 2.f;
    static inline auto bEndOfMatchScreen = true;
    static inline auto bOverlay = true; // messages to the client DLL

    // Materials
    static inline auto bInfiniteMats = false;
    static inline int MaxMaterials = 999; // per material
    static inline float HarvestMultiplier = 2.5f;
    static inline int BotKillMaterials = 100; // dropped by an eliminated bot, per material
    static inline auto bWarmupWeakSpots = true;

    // Loot
    static inline auto LootRarityBoost = 3.f; // 1 = normal
    static inline int CashRegisterGold = 100; // 0 = default
    static inline int ChestGold = 50; // 0 = default
    static inline auto bReplaceWitchBroom = true; // witch brooms become ODM gear
    static inline float LootKatanaChance = 6.f; // % of weapons
    static inline float LootThunderShotgunChance = 35.f; // % of shotguns
    static inline float LootOGGunChance = 30.f; // % of compatible non-legendary weapons, 0 = off
    static inline float ChestMythicChance = 12.f; // % per chest to also drop a mythic
    static inline auto bInfiniteAmmo = false;
    static inline int AmmoBoxSniperChance = 45; // %
    static inline int AmmoBoxSniperMin = 4;
    static inline int AmmoBoxSniperMax = 10;
    static inline int AmmoBoxArrowChance = 40; // %
    static inline int AmmoBoxArrowMin = 5;
    static inline int AmmoBoxArrowMax = 12;

    // Weapons
    static inline auto bRechargeWeapons = true;
    static inline float KatanaDashRecharge = 6.f; // seconds per dash, 0 = default
    static inline auto bServerSideGunDamage = false; // not needed on 24.20
    static inline auto bFixThunderSpears = true;
    static inline float ThunderSpearLaunchDelay = 0.3f;
    static inline float ThunderSpearYankDelay = 0.6f;
    static inline float ThunderSpearMaxFuse = 8.f;
    static inline auto bThunderSpearDamageFallback = true;
    static inline float ThunderSpearRadius = 500.f;
    static inline float ThunderSpearDamage = 90.f;
    static inline float ThunderSpearBuildingDamage = 400.f;

    // Reality Augments
    static inline auto bAugments = true;
    static inline auto AugmentChoices = 2;
    static inline int AugmentAmmo = 100;
    static inline auto bConsoleAugments = false; // pick with "cheat augment 1/2/reroll"
    static inline auto AugmentRounds = 4;
    static inline auto AugmentChoiceTime = 30.f; // seconds
    static inline auto AugmentRerolls = 1;

    // Upgrade benches and vending machines
    static inline auto bUpgradeBenches = true;
    static inline int UpgradeBenchGoldCost[4] = { 200, 300, 400, 500 }; // from common, uncommon, rare, epic
    static inline auto bVendingMachines = true;
    static inline int VendingPrices[5] = { 40, 75, 150, 250, 400 }; // common to legendary
    static inline int VendingHealPrices[5] = { 40, 80, 120, 200, 300 };
    static inline int VendingExoticPrice = 500;
    static inline int VendingOffers = 4; // 5 at most
    static inline int VendingStock = 4;
    static inline auto bStationIcons = true;

    // Bounty boards
    static inline auto bBountyBoards = true;
    static inline int BountyReward = 150;
    static inline int BountyPoachedReward = 50; // the target died some other way
    static inline float BountyTime = 300.f; // seconds
    static inline double BountyMinDistance = 5000.0;
    static inline int BountyChoices = 5;
    static inline float BountyMarkerInterval = 1.f;
    static inline int BountyMarkerType = 2; // 1 = location, 2 = enemy
    static inline auto bBountyQuestCard = true;

    // Boss
    static inline auto bBosses = true;
    static inline auto bBossNativePawns = true; // false = bots dressed as the boss
    static inline int BossCount = 1; // 1 to 3 vaults
    static inline int BossGuards = 2;
    static inline int BossSpawnPhase = 2;
    static inline float BossHealth = 200.f;
    static inline float BossShield = 200.f;
    static inline float BossGuardHealth = 100.f;
    static inline float BossGuardShield = 150.f;
    static inline float BossSight = 5000.f;
    static inline float BossLeash = 4500.f;
    static inline float BossSpawnMinDistance = 2000.f;

    // Bot lobby
    static inline auto bBotLobby = true;
    static inline auto BotCount = 99; // 99 bots + 1 real player = full 100-player lobby
    static inline auto bBotsFillLobby = false; // true = BotCount includes the players
    static inline auto bHumansSameTeam = true;
    static inline auto bBotsWaitForHuman = true;
    static inline auto BotsPerTick = 4;
    static inline auto BotSpawnerData = L""; // empty = BP_AISpawnerData_Phoebe
    static inline auto bShowRealNames = true;
    static inline auto bBotSkins = true;
    static inline auto bBotLobbyActivities = true;
    static inline auto BotLobbyPickaxe = 30; // weights
    static inline auto BotLobbySprint = 24;
    static inline auto BotLobbyRun = 16;
    static inline auto BotLobbyDance = 25;
    static inline auto BotLobbyIdle = 5;
    static inline auto bBotsSyncPlayersLeft = true;
    static inline auto bBotStormDamage = true;

    // Storm Surge (true damage, ignores shield)
    static inline auto bStormSurge = true;
    static inline float StormSurgeWarning = 30.f; // warning countdown before damage ticks start
    static inline float StormSurgeDamage = 25.f;
    static inline float StormSurgeInterval = 5.f;

    // Bot skill (weights)
    static inline auto BotSkillStrong = 75;
    static inline auto BotSkillGood = 20;
    static inline auto BotSkillBeginner = 5;
    static inline auto BotAccuracy = 0.22f; // 0 to 1
    static inline auto BotMaxAimError = 20.f; // degrees
    static inline float BotMistakeScale = 0.5f; // 0 = none

    // Bot play styles (weights)
    static inline int BotStyleAggressive = 20;
    static inline int BotStyleBuilder = 20;
    static inline int BotStyleDefensive = 15;
    static inline int BotStyleTactical = 15;
    static inline int BotStyleCompetitive = 20;
    static inline int BotStyleUnpredictable = 10;
    static inline float BotTraitJitter = 0.2f;

    // Bot landing
    static inline auto bBotsJumpFromBus = true;
    static inline auto bBotsFastDrop = true;
    static inline auto BotMaxJumpDelay = 12.0; // seconds after the doors open
    static inline double BotDiveSpeed = 3000.0; // cm/s
    static inline auto BotMaxGlideDistance = 90000.f;
    static inline auto BotScatterRadius = 0.f; // 0 = 75% of the first zone
    static inline auto bBotsLandArmed = false;
    static inline auto bBotsNoVaultLoot = true; // no mythics, exotics or vault chests

    // Bot awareness
    static inline auto BotPlayerAttraction = 0.35f; // 0 to 1
    static inline auto BotHuntRange = 20000.f;

    // Normal bot fight chance: bots within 30m (BotCloseFightRange) always fight
    // each other; between 30m and 50m they roll to engage. Real players within
    // 50m (BotPlayerAggroRange) are always engaged immediately.
    static inline float BotFightChance = 0.15f;
    static inline float BotFightRollInterval = 1.0f;

    // Close bot fights: two bots within 30m (3000 uu) of each other always fight.
    static inline float BotCloseFightRange = 3000.f;

    // Real-player engagement: 50m (5000 uu) aggro range + 100-damage commit rule.
    static inline float BotPlayerAggroRange = 5000.f;
    static inline float BotCommitDamageThreshold = 100.f;
    static inline float BotCommitDamageWindow = 45.f;
    static inline float BotEarlyGameGraceSeconds = 60.f;

    // Hunt / attraction spread: bots approach the human on their own ring slot
    // instead of all stacking on the same spot.
    static inline float BotHuntRingMin = 1200.f;
    static inline float BotHuntRingMax = 1900.f;
    static inline float BotPullRingMin = 4000.f;
    static inline float BotPullRingMax = 9000.f;

    // Surge Farming: the bot's only proactive play. The attacker shoots a bot
    // beyond 50m (never chasing/waiting in close range), deals about 70 damage
    // total, then breaks off and runs. The victim runs too. Bots still fight
    // back when a human or bot damages them.
    static inline auto bBotSurgeFarm = true;
    static inline auto bBotStrictSurgePlay = false;         // allow 50m player aggro & 30m bot-vs-bot fights
    static inline float BotSurgeFarmChance = 0.50f;         // 50% roll chance every 5s
    static inline float BotSurgeFarmRollInterval = 5.f;     // seconds between farm rolls
    static inline float BotRetaliateSeconds = 12.f;         // keep fighting back after being hit
    static inline float BotSurgeFarmMinRange = 5000.f;      // strictly farther than 50m
    static inline float BotSurgeFarmMaxRange = 12000.f;     // max sight / range cap
    static inline float BotSurgeFarmDamage = 70.f;          // total damage before running
    static inline float BotSurgeFarmMinHealth = 25.f;       // farm hits never take a target below this total HP
    static inline float BotSurgeFarmHitDamage = 14.f;       // per landed shot (~5 hits = 70)
    static inline float BotSurgeFarmShotInterval = 0.25f;   // seconds between shots
    static inline float BotSurgeFarmMaxSeconds = 8.f;       // farming timeout before breaking off
    static inline float BotSurgeFarmRunSeconds = 6.f;       // flee duration after farming
    static inline auto BotMaxHuntersPerPlayer = 8;
    static inline float BotHearShots = 6000.f;
    static inline float BotHearBuilds = 2500.f;
    static inline auto bBotTactics = true;
    static inline auto bBotAdaptToPlayer = true;

    // Bot movement
    static inline auto bBotSmartMovement = true;
    static inline auto bBotsDodge = true;
    static inline auto bBotsBridgeWater = true;
    static inline auto bBotTacticalSprint = true;
    static inline float BotTacticalSprintSpeed = 1.3f; // x sprint speed
    static inline float BotTacticalSprintTime = 6.f; // seconds
    static inline float BotStaminaRegenDelay = 5.5f;
    static inline float BotStaminaRegenTime = 4.f;
    static inline auto bBotsUseOdm = true;
    static inline int BotOdmChance = 12; // %
    static inline int BotOdmMax = 8;
    static inline auto bBotsPickUpOdm = false;
    static inline float BotOdmRange = 5500.f;
    static inline float BotOdmSpeed = 2400.f;
    static inline float BotOdmDelayMin = 15.f;
    static inline float BotOdmDelayMax = 35.f;

    // Bot combat
    static inline auto bBotWeaponSwitch = true;
    static inline auto bBotsHeal = true;
    static inline auto bBotTaunts = true;
    static inline int BotTauntChancePlayer = 60; // %
    static inline int BotTauntChanceBot = 20;
    static inline float BotTauntTimeMin = 2.5f;
    static inline float BotTauntTimeMax = 5.f;

    // Bot building
    static inline auto bBotsBuild = true;
    static inline auto bBotsEdit = true;
    static inline auto bBotEditsRebuild = true;
    static inline auto BotMaxBuilds = 1500;
    static inline auto BotAggroWallDelay = 0.7;
    static inline auto bBotsBuildFights = true;
    static inline float BotBuildFightRate = 1.6f;
    static inline int BotMaxClimb = 4; // levels
    static inline int BotWallDefendChance = 92; // %
    static inline float BotFastRepairMin = 0.03f;
    static inline float BotFastRepairMax = 0.10f;
    static inline float BotSlowRepairMin = 0.7f;
    static inline float BotSlowRepairMax = 1.5f;
    static inline int BotBoxLossesMin = 1;
    static inline int BotBoxLossesMax = 2;
    static inline float BotBoxCalmMin = 6.f;
    static inline float BotBoxCalmMax = 7.f;
    static inline auto bBotsRaidBoxes = true;
    static inline float BotRaidPatienceMin = 1.5f;
    static inline float BotRaidPatienceMax = 2.5f;
    static inline float BotRaidHealth = 90.f;
    static inline int BotMaxRaiders = 3;
    static inline float BotRaidRange = 3000.f;

    // Bot fight range: 50m (5000 uu) max engagement/firing range (real players
    // within 50m, bots within 30m). Committed 100-dmg targets are chased beyond this.
    static inline float BotFightRange = 5000.f;

    // Bot behavior switch: aggressive (default) or passive. Passive bots roll to take
    // a fight at 0.5% every 30s (also 0.5% while Storm Surge is damaging).
    static inline auto bBotPassive = false;
    static inline float BotPassiveEngageChance = 0.005f;
    static inline float BotSurgeEngageChance = 0.005f;

    // Storm Surge threshold behavior for regular AI bots:
    // below/at the active surge cutoff = Bloodhound: aggressive hunt of the nearest
    // player/bot (extended range) to climb above the line; above it = 0% fight
    // chance and hold position inside the safe zone.
    static inline float BotBloodhoundEngageChance = 1.0f;
    static inline float BotBloodhoundPanicAimErrorMult = 3.0f;   // visible miss spread while panicking
    static inline float BotBloodhoundPanicHitChanceScale = 0.35f; // server-side hit chance under panic
    static inline float BotBloodhoundRange = 9000.f;            // hard cap: never sprint across the map
    static inline float BotSurgeRollInterval = 30.f;
    static inline float BotSurgePanicEngageChance = 0.70f;      // decision-tick fight chance below cutoff
    static inline float BotSurgePanicRollInterval = 1.0f;       // seconds between panic decision ticks
    static inline float BotSurgePanicExitMargin = 30.f;         // clear panic at cutoff + 30
    static inline float BotBloodhoundLockSeconds = 3.0f;        // brief victim lock
    static inline float BotBloodhoundSurgeHitWindow = 5.0f;     // favour targets just hit by a surge tick
};
