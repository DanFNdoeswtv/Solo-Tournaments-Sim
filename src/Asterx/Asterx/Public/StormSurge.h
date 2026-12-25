#pragma once
#include "../../pch.h"
#include <string>
#include <vector>

class AFortPlayerStateAthena;

// Reentrancy guard for direct bot/projectile damage paths that already credit
// Storm Surge: any nested AFortPawn::OnDamageServer event raised while these
// paths run is ignored so one hit is never counted twice.
extern thread_local int StormSurgeDirectDamageDepth;
struct FSurgeDirectDamageScope
{
    FSurgeDirectDamageScope() { ++StormSurgeDirectDamageDepth; }
    ~FSurgeDirectDamageScope() { --StormSurgeDirectDamageDepth; }
};

// Snapshot of the live Storm Surge state, safe for the GUI thread to poll.
struct FStormSurgeStatus
{
    bool bGameReady = false;
    bool bInSafeZones = false;
    bool bEnabled = false;
    bool bActive = false;
    bool bWarningCountdown = false;
    bool bManualWarning = false;
    bool bTeamMode = false;
    bool bTrios = false;
    int Phase = -1;
    int TargetPhase = -1;
    int ZoneState = 0;
    int SquadSize = 1;
    int Cap = 0;
    int AliveCount = 0;
    int AtRiskCount = 0;
    float Cutoff = 0.f;
    float DamagePerTick = 25.f;
    float Interval = 5.f;
    double NextTickIn = 0.0;
    double WarningRemaining = 0.0;
    // Live status for the human host player's whole-match damage score
    // (personal in solos, team total in team modes). Updated every tick.
    bool bYouValid = false;
    bool bOverCap = false;
    bool bYouAtRisk = false;
    float YourDamage = 0.f;
    float YourDelta = 0.f; // YourDamage - Cutoff; negative = below the surge threshold
    uint8 NativeState = 0;
    int ManualWarningPhase = 0;
    int ManualWarningCap = 0;
    float ManualWarningCutoff = 0.f;
    double ManualWarningRemaining = 0.0;
};

// Storm Surge: shield-first damage to the lowest-damage alive players while the
// lobby is above the current safe zone phase's player cap.
class StormSurge
{
public:
    static void Tick();

    // Raw damage dealt by one player to another; callers report both player and bot hits.
    static void RecordDamage(AFortPlayerStateAthena* Attacker, AFortPlayerStateAthena* Victim, float Amount);

    // Debug/cheat command: shifts a player's (solo) or team's (duos/squads)
    // whole-match surge tally by Amount (positive adds, negative removes) and
    // clamps at zero. Target is "me"/"self", "all"/"*", "humans"/"players",
    // "bots"/"bot", or a case-insensitive substring of a player name.
    // Call only on the game thread (ServerCheat). Returns the number of player
    // states affected and writes a human-readable status line.
    static int AdjustDamage(AFortPlayerStateAthena* Self, const std::string& Target, float Amount, std::wstring& OutStatus);

    static void SetEnabled(bool bEnable);
    static bool Toggle();
    static bool IsEnabled();
    static bool IsActive();

    // 0 means disabled for that phase. Table: phases 2/3 = 90, 4 = 78, 5 = 64,
    // 6 = 54, 7 = 44, 8 = 40, 9+ = 30. Trios uses 63/42/39 at 5/7/8.
    static int GetCapForPhase(int Phase, bool bTrios = false);

    // Manual native Warning preview for testing the HUD/warning state. Deals no
    // damage and clears itself after DurationSeconds or on a zone/phase change.
    // Phase 0 picks the standard target phase for the current zone state.
    static bool TriggerWarning(int Phase, float DurationSeconds, std::wstring& OutStatus);
    static void CancelWarning();

    static FStormSurgeStatus GetStatus();
    static void ResetForMatch();

    // Live surge threshold used by bot AI. A player is below surge when their
    // match/team damage score is at or under the active Warning/Damaging cutoff.
    static bool IsSurgeThreatActive();
    static bool IsBelowSurgeCutoff(AFortPlayerStateAthena* State);
    static float GetSurgeCutoff();
    // Per-player cumulative damage and recent surge-tick query used by bot AI.
    static float GetDamageForState(AFortPlayerStateAthena* State);
    static bool WasRecentlySurgeHit(AFortPlayerStateAthena* State, double MaxAgeSeconds);

    // Game-thread request queue for the Storm Surge tab. These only enqueue;
    // StormSurge::Tick processes them on the game thread, so the GUI thread never
    // mutates surge state or game objects.
    static void RequestEnabled(bool bEnable);
    static void RequestWarning(int Phase, float Seconds);
    static void RequestCancelWarning();
    static void RequestReset();
    static void RequestTuning(float Damage, float Interval);
    static void RequestRefresh();

    // Debug log ring buffer populated from [StormSurge] log lines.
    static void PushLogLine(const char* Line);
    static std::vector<std::string> GetLogLines();
    static void ClearLogLines();
};
