#include "pch.h"
#include "../Public/StormSurge.h"
#include "../Public/Bots.h"
#include "../Public/Configuration.h"
#include "../Public/Utils.h"
#include "../../FortniteGame/Public/BattleRoyaleGamePhaseLogic.h"
#include "../../FortniteGame/Public/FortGameMode.h"
#include "../../FortniteGame/Public/FortGameStateAthena.h"
#include "../../FortniteGame/Public/FortKismetLibrary.h"
#include "../../FortniteGame/Public/FortPlayerControllerAthena.h"
#include "../../FortniteGame/Public/FortPlayerPawnAthena.h"
#include "../../FortniteGame/Public/FortSafeZoneIndicator.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

thread_local int StormSurgeDirectDamageDepth = 0;

namespace
{
// Standard v24.20 Storm Surge phase caps. Phases 0-1 never run surge.
// Solos/Duos: phase 5=64, 7=44, 8=40. Trios: phase 5=63, 7=42, 8=39.
constexpr int PhaseCapsDefault[] = { 0, 0, 90, 90, 78, 64, 54, 44, 40, 30, 30, 30, 30 };
constexpr int PhaseCapsTrios[] = { 0, 0, 90, 90, 78, 63, 54, 42, 39, 30, 30, 30, 30 };
constexpr int PhaseCapCount = (int)(sizeof(PhaseCapsDefault) / sizeof(PhaseCapsDefault[0]));

// Native EAthenaStormCapState values from the v24.20 SDK.
constexpr uint8 StormCapNone = 0;
constexpr uint8 StormCapClear = 1;
constexpr uint8 StormCapWarning = 2;
constexpr uint8 StormCapDamaging = 3;

// Native EFortSafeZoneState values from the v24.20 SDK.
constexpr uint8 SafeZoneHolding = 2;
constexpr uint8 SafeZoneShrinking = 3;

struct FAlivePlayer
{
    AFortPlayerStateAthena* State = nullptr;
    AFortPlayerPawnAthena* Pawn = nullptr;
};

// Cumulative for the whole match. Entries are never erased just because a
// player leaves the safe zone or is eliminated; only ResetForMatch clears them.
std::unordered_map<AFortPlayerStateAthena*, float> DamageDealt;
std::unordered_map<uint8, float> TeamDamageDealt;
// World time of the last Storm Surge tick that touched a PlayerState. Used by
// Bloodhound target scoring to favour anyone who just took a surge tick.
std::unordered_map<AFortPlayerStateAthena*, double> LastSurgeTickTime;
double LastSurgeTickWorldTime = -1.0;

bool bSurgeEnabled = FConfiguration::bStormSurge;
double NextSurgeTime = 0.0;
uint8 LastCapState = 0xFF;
int LastCapValue = -1;
const AFortGameStateAthena* LastGameState = nullptr;
const AFortGameStateAthena* LastMarkState = nullptr;
float LastMarkThreshold = -1.f;
bool bLoggedHumanDamage = false;

// Countdown for the phase currently being warned. It starts as soon as that
// phase's cap is breached (shrink start, or a fresh enable while over cap) and
// carries through the shrink into the following wait phase without restarting.
double WarningEndTime = 0.0;
int WarningPhase = -1;

// Temporary native Warning preview triggered by the SurgeWarning command/GUI.
// It never damages, never prepares a shrink warning, and expires or cancels on
// any zone/phase transition so the standard state machine resumes untouched.
struct FManualWarning
{
    bool bActive = false;
    double ExpireTime = 0.0;
    int Phase = 0;
    int Cap = 0;
    float Cutoff = 0.f;
    int ZonePhase = -1;
    uint8 ZoneState = 0;
};
FManualWarning ManualWarning;

// Zero-initialised SRW lock: no std::mutex constructor or MSVCP140 runtime state,
// so GUI::Init can read the status before the CRT has finished static init.
struct FStaticLock
{
    SRWLOCK Lock = SRWLOCK_INIT;
    void lock() { AcquireSRWLockExclusive(&Lock); }
    void unlock() { ReleaseSRWLockExclusive(&Lock); }
};

FStormSurgeStatus CachedStatus;
FStaticLock StatusMutex;

// Active threshold published to bot AI. Warning and Damaging both mark who is
// below/at the surge cutoff; Clear/None/Disabled clears it.
float ActiveSurgeCutoff = 0.f;
bool bActiveSurgeCutoff = false;
bool bActiveSurgeTeamMode = false;
bool bRoundTeamMode = false;

// Debug log ring buffer fed by Bots::Log for every "[StormSurge]" line.
FStaticLock LogMutex;
std::deque<std::string> DebugLines;
constexpr size_t MaxDebugLines = 400;

// GUI-thread requests, drained by StormSurge::Tick on the game thread.
struct FSurgeRequest
{
    int Type = 0;
    bool bEnable = false;
    int Phase = 0;
    float A = 0.f;
    float B = 0.f;
};
FStaticLock RequestMutex;
std::deque<FSurgeRequest> PendingRequests;

void PublishStatus(const FStormSurgeStatus& Status)
{
    std::lock_guard<FStaticLock> Lock(StatusMutex);
    CachedStatus = Status;
}

struct FStatusScope
{
    FStormSurgeStatus Status;
    double Time = 0.0;

    ~FStatusScope()
    {
        Status.bEnabled = bSurgeEnabled;
        Status.bActive = bSurgeEnabled && LastCapState == StormCapDamaging;
        Status.NativeState = LastCapState;
        Status.DamagePerTick = FConfiguration::StormSurgeDamage;
        Status.Interval = FConfiguration::StormSurgeInterval;
        Status.NextTickIn = (Status.bActive && NextSurgeTime > Time) ? (NextSurgeTime - Time) : 0.0;
        Status.bWarningCountdown = bSurgeEnabled && WarningPhase >= 0 && LastCapState == StormCapWarning && WarningEndTime > Time;
        Status.WarningRemaining = Status.bWarningCountdown ? (WarningEndTime - Time) : 0.0;
        Status.bManualWarning = ManualWarning.bActive;
        Status.ManualWarningPhase = ManualWarning.Phase;
        Status.ManualWarningCap = ManualWarning.Cap;
        Status.ManualWarningCutoff = ManualWarning.Cutoff;
        Status.ManualWarningRemaining =
            (ManualWarning.bActive && ManualWarning.ExpireTime > Time) ? (ManualWarning.ExpireTime - Time) : 0.0;
        PublishStatus(Status);
    }
};

void ResetStateCache()
{
    NextSurgeTime = 0.0;
    LastCapState = 0xFF;
    LastCapValue = -1;
    LastMarkState = nullptr;
    LastMarkThreshold = -1.f;
    ActiveSurgeCutoff = 0.f;
    bActiveSurgeCutoff = false;
    bActiveSurgeTeamMode = false;
    bRoundTeamMode = false;
    WarningEndTime = 0.0;
    WarningPhase = -1;
    ManualWarning = FManualWarning();
}

// Runs only from StormSurge::Tick on the game thread. The standalone debug
// window and other threads only enqueue requests, never touch game objects.
void ProcessRequests()
{
    std::deque<FSurgeRequest> Local;
    {
        std::lock_guard<FStaticLock> Lock(RequestMutex);
        Local.swap(PendingRequests);
    }

    for (auto& Request : Local)
    {
        switch (Request.Type)
        {
        case 0:
            StormSurge::SetEnabled(Request.bEnable);
            break;
        case 1:
        {
            std::wstring Status;
            if (!StormSurge::TriggerWarning(Request.Phase, Request.A, Status))
                Bots::Log("[StormSurge][ui] warning request failed: %s\n", std::string(Status.begin(), Status.end()).c_str());
            break;
        }
        case 2:
            StormSurge::CancelWarning();
            break;
        case 3:
            StormSurge::ResetForMatch();
            Bots::Log("[StormSurge] UI reset tracking & state\n");
            break;
        case 4:
            FConfiguration::StormSurgeDamage = (std::max)(1.f, (std::min)(100.f, Request.A));
            FConfiguration::StormSurgeInterval = (std::max)(1.f, (std::min)(30.f, Request.B));
            break;
        case 5:
            // Snapshot refresh only; FStatusScope republishes status at the end of this tick.
            break;
        default:
            break;
        }
    }
}

int CapForPhase(int Phase, bool bTrios)
{
    if (Phase < 0 || Phase >= PhaseCapCount)
        return 0;
    return bTrios ? PhaseCapsTrios[Phase] : PhaseCapsDefault[Phase];
}

float ScoreOf(const FAlivePlayer& Entry, bool bTeamMode)
{
    if (!Entry.State)
        return 0.f;

    if (bTeamMode)
    {
        auto It = TeamDamageDealt.find(Entry.State->TeamIndex);
        return It != TeamDamageDealt.end() ? It->second : 0.f;
    }

    auto It = DamageDealt.find(Entry.State);
    return It != DamageDealt.end() ? It->second : 0.f;
}

void CollectAlive(AFortGameMode* GameMode, std::vector<FAlivePlayer>& Alive)
{
    Alive.clear();

    auto Add = [&Alive](AFortPlayerStateAthena* State, AFortPlayerPawnAthena* Pawn)
    {
        if (!State || !Pawn)
            return;

        for (auto& Known : Alive)
        {
            if (Known.State == State || Known.Pawn == Pawn)
                return;
        }

        Alive.push_back({ State, Pawn });
    };

    if (GameMode->HasAlivePlayers())
    {
        for (auto& Actor : GameMode->AlivePlayers)
        {
            if (!Actor || !Actor->IsA<AFortPlayerControllerAthena>())
                continue;

            auto Controller = (AFortPlayerControllerAthena*)Actor;
            auto Pawn = Controller->MyFortPawn;
            if (!Pawn || !Bots::IsAlivePawn(Pawn))
                continue;

            auto State = AFortPlayerPawnAthena::ResolvePlayerState(Pawn);
            if (!State && Controller->HasPlayerState())
                State = (AFortPlayerStateAthena*)Controller->PlayerState;
            Add(State, Pawn);
        }
    }

    // Bots: GetAlivePawns excludes bosses/guards when bBosses is false.
    std::vector<AActor*> BotPawns;
    Bots::GetAlivePawns(BotPawns, false, false);
    for (auto* Actor : BotPawns)
    {
        auto Pawn = (AFortPlayerPawnAthena*)Actor;
        if (!Pawn || !Bots::IsAlivePawn(Pawn))
            continue;

        auto State = AFortPlayerPawnAthena::ResolvePlayerState(Pawn);
        Add(State, Pawn);
    }
}

// Sort ascending by whole-match damage (player total in solo, team total in
// teams). The first (Alive - Cap) entries are the excess. The surge threshold
// is one whole point above the highest of those excess scores, so players
// strictly below the threshold are at risk and players at/above it are safe.
float ComputeCutoff(std::vector<FAlivePlayer>& Alive, int Excess, bool bTeamMode,
                    const AFortPlayerStateAthena*& OutCutoffState)
{
    std::stable_sort(Alive.begin(), Alive.end(), [bTeamMode](const FAlivePlayer& A, const FAlivePlayer& B)
    {
        return ScoreOf(A, bTeamMode) < ScoreOf(B, bTeamMode);
    });

    OutCutoffState = nullptr;
    if (Alive.empty() || Excess <= 0)
        return 0.f;

    const int Index = (std::min)(Excess, (int)Alive.size()) - 1;
    OutCutoffState = Alive[(size_t)Index].State;
    return std::floor(ScoreOf(Alive[(size_t)Index], bTeamMode) + 0.001f) + 1.f;
}

bool IsAtRisk(const FAlivePlayer& Entry, float Cutoff, bool bTeamMode)
{
    return ScoreOf(Entry, bTeamMode) + 0.001f < Cutoff;
}

// Native AthenaStormSurgeWidgetBase compares the local PlayerState's replicated
// TeamAverageDamageDealt against the GameState's DamageForStormCapMarking and
// prints "<N> BELOW" / "<N> ABOVE" under DAMAGE THRESHOLD. The native server
// path never fills that counter here, so mirror our whole-match score into it
// (client OnRep_TeamAverageDamageDealt -> TeamAverageDamageChanged -> UpdateUI).
void PublishNativeHudDamage(AFortGameStateAthena* GameState, bool bTeamMode)
{
    if (!GameState)
        return;

    const uint32 ArrayOffset = GameState->GetOffset("PlayerArray");
    if (ArrayOffset == (uint32)-1)
        return;

    auto& Players = *(TArray<AFortPlayerStateAthena*>*)((uint8*)GameState + ArrayOffset);
    for (auto& State : Players)
    {
        if (!State || !State->IsA<AFortPlayerStateAthena>())
            continue;

        // Bots have no client HUD; don't churn their replication.
        const bool bBot = State->HasbIsABot() ? State->bIsABot : false;
        if (bBot)
            continue;

        const uint32 Offset = State->GetOffset("TeamAverageDamageDealt");
        if (Offset == (uint32)-1)
            continue;

        float Score = 0.f;
        if (bTeamMode)
        {
            auto It = TeamDamageDealt.find(State->TeamIndex);
            if (It != TeamDamageDealt.end())
                Score = It->second;
        }
        else
        {
            auto It = DamageDealt.find(State);
            if (It != DamageDealt.end())
                Score = It->second;
        }

        // Flooring keeps the native Below/Above comparison identical to
        // IsAtRisk(): Cutoff is always a whole number.
        Score = (std::max)(0.f, (std::min)(65535.f, std::floor(Score)));
        const uint16 Value = (uint16)Score;
        uint16& Native = *(uint16*)((uint8*)State + Offset);
        if (Native == Value)
            continue;

        Native = Value;
        // Listen-host HUD shares the server's PlayerState instance, so its
        // RepNotify never arrives over the wire; fire it locally like the
        // StormCap marking/state writes already do.
        if (auto OnRep = State->GetFunction("OnRep_TeamAverageDamageDealt"))
            State->ProcessEvent(OnRep, nullptr);
        State->ForceNetUpdate();
    }
}

void WriteDamageMarking(AFortGameStateAthena* GameState, float Threshold)
{
    if (!GameState)
        return;

    if (LastMarkState == GameState && std::fabs(LastMarkThreshold - Threshold) < 0.001f)
        return;

    LastMarkState = GameState;
    LastMarkThreshold = Threshold;

    // FStormCapDamageThresholdInfo { float ThresholdFloor; float ThresholdCeiling; }
    // is DamageForStormCapMarking itself (0x165C on 24.20); both floats are equal.
    if (auto Offset = GameState->GetOffset("DamageForStormCapMarking"); Offset != (uint32)-1)
    {
        *(float*)((uint8*)GameState + Offset) = Threshold;
        *(float*)((uint8*)GameState + Offset + 4) = Threshold;
    }

    if (auto OnRep = GameState->GetFunction("OnRep_DamageForStormCapMarking"))
        GameState->ProcessEvent(OnRep, nullptr);
}

// Push the native replicated Storm Cap fields. RepNotifies are only sent on an
// actual state/cap transition or when the threshold marking changes.
void ApplyCapState(AFortGameStateAthena* GameState, uint8 State, int Cap, float Threshold)
{
    if (!GameState)
        return;

    if (State == StormCapNone || State == StormCapClear)
        Threshold = 0.f;

    if (State == StormCapWarning || State == StormCapDamaging)
    {
        ActiveSurgeCutoff = Threshold;
        bActiveSurgeCutoff = true;
        bActiveSurgeTeamMode = bRoundTeamMode;
    }
    else
    {
        ActiveSurgeCutoff = 0.f;
        bActiveSurgeCutoff = false;
        bActiveSurgeTeamMode = false;
    }

    const bool bStateChanged = (State != LastCapState || Cap != LastCapValue);
    const bool bMarkChanged = (LastMarkState != GameState || std::fabs(LastMarkThreshold - Threshold) >= 0.001f);

    if (auto Offset = GameState->GetOffset("StormCapState"); Offset != (uint32)-1)
        *(uint8*)((uint8*)GameState + Offset) = State;

    if (auto Offset = GameState->GetOffset("CurrentPlayerCap"); Offset != (uint32)-1)
        *(int32*)((uint8*)GameState + Offset) = Cap;

    if (bMarkChanged)
        WriteDamageMarking(GameState, Threshold);

    if (bStateChanged)
    {
        LastCapState = State;
        LastCapValue = Cap;

        if (auto OnRep = GameState->GetFunction("OnRep_StormCapState"))
        {
            GameState->ProcessEvent(OnRep, nullptr);
        }
        else
        {
            static bool bLoggedMissingPop = false;
            if (!bLoggedMissingPop)
            {
                bLoggedMissingPop = true;
                Bots::Log("[StormSurge] MISSING native symbol AFortGameStateAthena::OnRep_StormCapState "
                          "(v24.20 SDK declares it at GameState 0x1655/0x1488); Surge Pop cannot fire\n");
            }
        }
    }

    if (bStateChanged || bMarkChanged)
        GameState->ForceNetUpdate();
}

// Native v24.20 chain: PlayerState.SurgeEffectCount (Net, RepNotify) ->
// OnRep_StormSurgeEffectCount -> owning pawn OnReceivedStormSurgeDamage,
// which plays the client's Storm_Player_Damage_Zaps / lightning strike VFX+SFX.
void TriggerSurgeStrike(AFortPlayerPawnAthena* Pawn, AFortPlayerStateAthena* State)
{
    if (!Pawn || !State)
        return;

    if (auto Offset = State->GetOffset("StormSurgeEffectCount"); Offset != (uint32)-1)
        *(uint8*)((uint8*)State + Offset) = (uint8)(*(uint8*)((uint8*)State + Offset) + 1);

    if (auto OnRep = State->GetFunction("OnRep_StormSurgeEffectCount"))
    {
        State->ProcessEvent(OnRep, nullptr);
    }
    else if (auto PawnEvent = Pawn->GetFunction("OnReceivedStormSurgeDamage"))
    {
        Pawn->ProcessEvent(PawnEvent, nullptr);
    }
    else
    {
        static bool bLoggedMissingZap = false;
        if (!bLoggedMissingZap)
        {
            bLoggedMissingZap = true;
            Bots::Log("[StormSurge] MISSING native symbols AFortPlayerStateAthena::OnRep_StormSurgeEffectCount "
                      "and AFortPlayerPawnAthena::OnReceivedStormSurgeDamage (v24.20 SDK StormSurgeEffectCount 0x1218); "
                      "no GameplayCue.Athena.*Surge* tag exists in SDK/dump, Zap cue cannot fire\n");
        }
    }

    State->ForceNetUpdate();
    Pawn->ForceNetUpdate();
}

void ClearState(AFortGameStateAthena* GameState)
{
    NextSurgeTime = 0.0;
    WarningEndTime = 0.0;
    WarningPhase = -1;
    ApplyCapState(GameState, StormCapClear, 0, 0.f);
}

const UFortPlaylistAthena* GetPlaylist(AFortGameStateAthena* GameState)
{
    if (!GameState)
        return nullptr;
    if (GameState->HasCurrentPlaylistInfo() && GameState->CurrentPlaylistInfo.BasePlaylist)
        return GameState->CurrentPlaylistInfo.BasePlaylist;
    if (GameState->HasCurrentPlaylistData())
        return GameState->CurrentPlaylistData;
    return nullptr;
}

uint8 ReadSafeZoneState(AFortSafeZoneIndicator* Zone)
{
    if (!Zone)
        return 0;
    // SafeZoneState sits directly before FutureReplicator on the native class.
    return *reinterpret_cast<uint8*>(reinterpret_cast<uint8*>(&Zone->FutureReplicator) - 0x4);
}

std::string TargetLabel(AFortPlayerStateAthena* State)
{
    if (!State)
        return "unknown";

    if (auto Function = State->GetFunction("GetPlayerName"))
    {
        FString Name = State->Call<FString>(Function);
        std::string Text(Name.ToString().c_str());
        if (!Text.empty())
            return Text;
    }

    return std::string(State->Name.ToString().c_str());
}

bool ApplyStormDamage(AFortPlayerPawnAthena* Pawn, AFortPlayerStateAthena* State, float DamageAmount)
{
    if (!Pawn || !State || !Bots::IsAlivePawn(Pawn))
        return false;

    // A downed player hit by surge is eliminated immediately; surge never
    // routes a lethal hit through DBNO.
    if (Pawn->IsDBNO())
    {
        TriggerSurgeStrike(Pawn, State);
        Pawn->ForceKill(FGameplayTag(), (AActor*)nullptr, (AActor*)nullptr);
        Pawn->ForceNetUpdate();
        return true;
    }

    const float Health = Pawn->GetHealth();
    const float Shield = Pawn->GetShield();
    if (Health <= 0.f)
        return false;

    // Shield absorbs the strike first; only the overflow past a broken shield
    // reaches health. The strike overkills into elimination once health is spent.
    float Absorbed = (std::min)(Shield, DamageAmount);
    float NewShield = Shield - Absorbed;
    float Overflow = DamageAmount - Absorbed;

    if (Overflow > 0.f && Overflow >= Health)
    {
        Pawn->SetShield(NewShield);
        TriggerSurgeStrike(Pawn, State);
        Pawn->ForceKill(FGameplayTag(), (AActor*)nullptr, (AActor*)nullptr);
        if (Pawn->GetHealth() > 0.f)
            Pawn->SetHealth(0.f);
        Pawn->SetShield(NewShield);
        Pawn->ForceNetUpdate();
        return true;
    }

    Pawn->SetShield(NewShield);
    if (Overflow > 0.f)
        Pawn->SetHealth(Health - Overflow);
    TriggerSurgeStrike(Pawn, State);
    Pawn->ForceNetUpdate();
    return false;
}

// Wide version of the display name so non-ASCII player names survive into the
// ClientMessage string instead of being truncated through std::string.
std::wstring TargetLabelWide(AFortPlayerStateAthena* State)
{
    if (!State)
        return L"unknown";

    if (auto Function = State->GetFunction("GetPlayerName"))
    {
        FString Name = State->Call<FString>(Function);
        UEAllocatedWString Raw = Name.ToWString();
        std::wstring Text(Raw.begin(), Raw.end());
        if (!Text.empty())
            return Text;
    }

    const std::string Fallback(State->Name.ToString().c_str());
    return std::wstring(Fallback.begin(), Fallback.end());
}

// Broadcast the custom storm-surge death line to every human player through
// the game's system message channel (the same ClientMessage path used by
// cheat confirmations). Bots have no player controller to receive RPCs.
void AnnounceSurgeDeath(const std::wstring& WideName, const std::string& NarrowName)
{
    const std::wstring Message = (WideName.empty() ? std::wstring(L"unknown") : WideName) + L" died to storm surge!";

    int32 Sent = 0;
    TArray<AFortPlayerControllerAthena*> PlayerList;
    Utils::GetAll<AFortPlayerControllerAthena>(PlayerList);
    for (auto& PlayerController : PlayerList)
    {
        if (!PlayerController || !PlayerController->IsA<AFortPlayerControllerAthena>())
            continue;

        PlayerController->ClientMessage(FString(Message.c_str()), FName(), 3.f);
        ++Sent;
    }
    PlayerList.Free();

    Bots::Log("[StormSurge] death message: %s died to storm surge! (sent to %d player controller(s))\n",
              NarrowName.c_str(), Sent);
}

int ExecuteSurgeStrike(std::vector<FAlivePlayer>& Alive, int LiveCount, int Phase, int Cap, float Cutoff,
                       bool bTeamMode, float DamageAmount, bool& bStoppedAtCap)
{
    bStoppedAtCap = false;
    int Hits = 0;

    for (auto& Entry : Alive)
    {
        if (!Entry.Pawn || !Entry.State || !Bots::IsAlivePawn(Entry.Pawn))
            continue;
        if (!IsAtRisk(Entry, Cutoff, bTeamMode))
            continue;

        ++Hits;

        const std::string Name = TargetLabel(Entry.State);
        const std::wstring WideName = TargetLabelWide(Entry.State);
        const bool bBot = Entry.State->HasbIsABot() ? Entry.State->bIsABot : false;
        const float Score = ScoreOf(Entry, bTeamMode);
        const float HealthBefore = Entry.Pawn->GetHealth();
        const float ShieldBefore = Entry.Pawn->GetShield();
        const bool bWasDBNO = Entry.Pawn->IsDBNO();

        const bool bEliminated = ApplyStormDamage(Entry.Pawn, Entry.State, DamageAmount);
        const float ShieldAfter = bWasDBNO ? ShieldBefore : (std::max)(0.f, ShieldBefore - DamageAmount);
        const float Overflow = bWasDBNO ? 0.f : (std::max)(0.f, DamageAmount - ShieldBefore);
        const float HealthAfter = bEliminated ? 0.f : (std::max)(0.f, HealthBefore - Overflow);
        const char* Result = bWasDBNO ? "DBNO->ELIMINATED" : (bEliminated ? "ELIMINATED" : "HIT");

        LastSurgeTickTime[Entry.State] = LastSurgeTickWorldTime;
        Bots::Log("[StormSurge][strike] %s%s team=%u phase=%d cap=%d score=%.0f cutoff=%.0f HP=%.0f->%.0f shield=%.0f->%.0f %s\n",
                  Name.c_str(), bBot ? " [bot]" : "", (unsigned)Entry.State->TeamIndex,
                  Phase, Cap, Score, Cutoff, HealthBefore, HealthAfter, ShieldBefore, ShieldAfter, Result);

        if (bEliminated)
        {
            AnnounceSurgeDeath(WideName, Name);
            --LiveCount;
            if (LiveCount <= Cap)
            {
                bStoppedAtCap = true;
                break;
            }
        }
    }

    return Hits;
}

}

int StormSurge::GetCapForPhase(int Phase, bool bTrios)
{
    return CapForPhase(Phase, bTrios);
}

bool StormSurge::IsEnabled()
{
    return bSurgeEnabled;
}

bool StormSurge::IsActive()
{
    return bSurgeEnabled && LastCapState == StormCapDamaging;
}

void StormSurge::RecordDamage(AFortPlayerStateAthena* Attacker, AFortPlayerStateAthena* Victim, float Amount)
{
    if (!Attacker || !Victim || Attacker == Victim || Amount <= 0.f)
        return;

    // Storm Surge strikes do not call this, so there is no feedback loop.
    DamageDealt[Attacker] += Amount;
    TeamDamageDealt[Attacker->TeamIndex] += Amount;
    Bots::OnDamageDealt(Attacker, Victim, Amount);

    const bool bVictimBot = Victim->HasbIsABot() ? Victim->bIsABot : false;
    const bool bAttackerBot = Attacker->HasbIsABot() ? Attacker->bIsABot : false;
    // TeamAverageDamageDealt mirrors the whole-number score the native HUD
    // receives (team total in team modes, personal total in solos).
    const float ReplicatedScore = std::floor(bRoundTeamMode ? TeamDamageDealt[Attacker->TeamIndex] : DamageDealt[Attacker]);
    Bots::Log("[SurgeDmg] Attacker=%s Target=%s(%s) +dmg=%.0f total=%.0f TeamAvg=%.0f\n",
              TargetLabel(Attacker).c_str(), TargetLabel(Victim).c_str(), bVictimBot ? "BOT" : "PLAYER",
              Amount, DamageDealt[Attacker], ReplicatedScore);

    if (!bAttackerBot && !bLoggedHumanDamage)
    {
        bLoggedHumanDamage = true;
        Bots::Log("[StormSurge] tracking damage for %s: +%.0f (player total %.0f, team total %.0f)\n",
                  TargetLabel(Attacker).c_str(), Amount, DamageDealt[Attacker], TeamDamageDealt[Attacker->TeamIndex]);
    }
}

int StormSurge::AdjustDamage(AFortPlayerStateAthena* Self, const std::string& Target, float Amount, std::wstring& OutStatus)
{
    OutStatus.clear();

    auto Lower = [](std::string Text)
    {
        std::transform(Text.begin(), Text.end(), Text.begin(), [](unsigned char C) { return (char)tolower(C); });
        return Text;
    };

    // Empty target means the issuing host player.
    const std::string TargetText = Target.empty() ? std::string("me") : Target;
    const std::wstring TargetWide(TargetText.begin(), TargetText.end());

    if (std::fabs(Amount) < 0.5f)
    {
        OutStatus = L"Storm Surge tally: amount must be at least 1.";
        return 0;
    }

    auto World = UWorld::GetWorld();
    auto GameState = World ? (AFortGameStateAthena*)World->GameState : nullptr;
    if (!GameState)
    {
        OutStatus = L"Storm Surge tally: no active match.";
        return 0;
    }

    const std::string Wanted = Lower(TargetText);
    const bool bAll = Wanted == "all" || Wanted == "*";
    const bool bHumans = Wanted == "humans" || Wanted == "human" || Wanted == "players";
    const bool bBots = Wanted == "bots" || Wanted == "bot";
    const bool bSelf = Wanted == "me" || Wanted == "self";

    std::vector<AFortPlayerStateAthena*> Matched;
    const uint32 ArrayOffset = GameState->GetOffset("PlayerArray");
    if (ArrayOffset != (uint32)-1)
    {
        auto& Players = *(TArray<AFortPlayerStateAthena*>*)((uint8*)GameState + ArrayOffset);
        for (auto& State : Players)
        {
            if (!State || !State->IsA<AFortPlayerStateAthena>())
                continue;

            const bool bBot = State->HasbIsABot() ? State->bIsABot : false;
            bool bMatch = false;
            if (bAll)
                bMatch = true;
            else if (bSelf)
                bMatch = (State == Self);
            else if (bHumans)
                bMatch = !bBot;
            else if (bBots)
                bMatch = bBot;
            else
                bMatch = Lower(TargetLabel(State)).find(Wanted) != std::string::npos;

            if (bMatch)
                Matched.push_back(State);
        }
    }

    if (Matched.empty())
    {
        wchar_t Message[256];
        swprintf_s(Message, _countof(Message), L"Storm Surge tally: no player matched '%ls'.", TargetWide.c_str());
        OutStatus = Message;
        return 0;
    }

    const float Signed = (std::min)((std::max)(Amount, -1000000.f), 1000000.f);
    int Changed = 0;
    int TeamsTouched = 0;
    float FirstTotal = 0.f;

    if (bRoundTeamMode)
    {
        // Team total feeds the surge threshold and HUD, so adjust each matched
        // team once even when several of its members match the filter.
        std::vector<uint8> TouchedTeams;
        for (auto State : Matched)
        {
            if (std::find(TouchedTeams.begin(), TouchedTeams.end(), State->TeamIndex) != TouchedTeams.end())
            {
                ++Changed;
                continue;
            }
            TouchedTeams.push_back(State->TeamIndex);
            float& Score = TeamDamageDealt[State->TeamIndex];
            Score = (std::max)(0.f, Score + Signed);
            if (TeamsTouched == 0)
                FirstTotal = Score;
            ++TeamsTouched;
            ++Changed;
        }
    }
    else
    {
        for (auto State : Matched)
        {
            float& Score = DamageDealt[State];
            Score = (std::max)(0.f, Score + Signed);
            if (Changed == 0)
                FirstTotal = Score;
            ++Changed;
        }
    }

    // Refresh replicated TeamAverageDamageDealt now so the native HUD updates
    // this frame instead of waiting for the next Tick.
    PublishNativeHudDamage(GameState, bRoundTeamMode);

    wchar_t Message[512];
    const wchar_t* Action = Signed > 0.f ? L"added" : L"removed";
    if (Changed == 1)
    {
        const std::wstring Name = TargetLabelWide(Matched[0]);
        if (bRoundTeamMode)
            swprintf_s(Message, _countof(Message),
                       L"Storm Surge tally: %ls %.0f team damage on %ls -> %.0f now.",
                       Action, std::fabs(Signed), Name.c_str(), FirstTotal);
        else
            swprintf_s(Message, _countof(Message),
                       L"Storm Surge tally: %ls %.0f damage on %ls -> %.0f now.",
                       Action, std::fabs(Signed), Name.c_str(), FirstTotal);
    }
    else if (bRoundTeamMode)
        swprintf_s(Message, _countof(Message),
                   L"Storm Surge tally: %ls %.0f team damage (%d players, %d team%ls).",
                   Action, std::fabs(Signed), Changed, TeamsTouched, TeamsTouched == 1 ? L"" : L"s");
    else
        swprintf_s(Message, _countof(Message),
                   L"Storm Surge tally: %ls %.0f damage (%d players).",
                   Action, std::fabs(Signed), Changed);
    OutStatus = Message;

    Bots::Log("[StormSurge] cheat: %s %s%.0f surge damage on %d player(s) (%d team(s)) -> first tally now %.0f\n",
              bRoundTeamMode ? "team" : "solo", Signed > 0.f ? "+" : "-", std::fabs(Signed),
              Changed, TeamsTouched > 0 ? TeamsTouched : Changed, FirstTotal);
    return Changed;
}

void StormSurge::ResetForMatch()
{
    DamageDealt.clear();
    TeamDamageDealt.clear();
    LastSurgeTickTime.clear();
    LastSurgeTickWorldTime = -1.0;
    bLoggedHumanDamage = false;
    ResetStateCache();
}

void StormSurge::SetEnabled(bool bEnable)
{
    bSurgeEnabled = bEnable;
    FConfiguration::bStormSurge = bEnable;
    ResetStateCache();

    Bots::Log("[StormSurge] %s (v24.20 wait-phase state machine, %.0f shield-first damage every %.1fs)\n",
              bEnable ? "ARMED" : "DISABLED", FConfiguration::StormSurgeDamage, FConfiguration::StormSurgeInterval);
}

bool StormSurge::Toggle()
{
    SetEnabled(!bSurgeEnabled);
    return bSurgeEnabled;
}

bool StormSurge::TriggerWarning(int Phase, float DurationSeconds, std::wstring& OutStatus)
{
    auto World = UWorld::GetWorld();
    auto GameMode = World ? (AFortGameMode*)World->AuthorityGameMode : nullptr;
    auto GameState = GameMode ? GameMode->GameState : nullptr;
    if (!World || !GameMode || !GameState)
    {
        OutStatus = L"SurgeWarning: no active match/game state.";
        return false;
    }

    if ((EAthenaGamePhase)GameState->GamePhase == EAthenaGamePhase::EndGame)
    {
        OutStatus = L"SurgeWarning: the match has already ended.";
        return false;
    }

    const bool bInSafeZones = (EAthenaGamePhase)GameState->GamePhase >= EAthenaGamePhase::SafeZones;
    auto Zone = (AFortSafeZoneIndicator*)GameMode->SafeZoneIndicator;
    if (!bInSafeZones || !Zone || !Zone->HasCurrentPhase())
    {
        OutStatus = L"SurgeWarning: wait until the match is in the safe-zone phases.";
        return false;
    }

    const uint8 ZoneState = ReadSafeZoneState(Zone);
    if (ZoneState != SafeZoneShrinking && ZoneState != SafeZoneHolding)
    {
        OutStatus = L"SurgeWarning: the safe zone must be holding or shrinking.";
        return false;
    }

    if (LastGameState != GameState)
    {
        LastGameState = GameState;
        ResetForMatch();
    }

    const int CurrentPhase = Zone->CurrentPhase;
    const UFortPlaylistAthena* Playlist = GetPlaylist(GameState);
    const int SquadSize = Playlist && Playlist->HasMaxSquadSize() ? Playlist->MaxSquadSize : 1;
    const bool bTeamMode = SquadSize > 1;
    const bool bTrios = SquadSize == 3;
    bRoundTeamMode = bTeamMode;

    int TargetPhase = Phase;
    if (TargetPhase <= 0)
    {
        TargetPhase = (ZoneState == SafeZoneShrinking) ? CurrentPhase + 1 : CurrentPhase;
        if (TargetPhase < 2)
            TargetPhase = 2;
        if (TargetPhase >= PhaseCapCount)
            TargetPhase = PhaseCapCount - 1;
    }

    if (TargetPhase < 2 || TargetPhase >= PhaseCapCount)
    {
        OutStatus = L"SurgeWarning: Phase must be between 2 and 12.";
        return false;
    }

    const int Cap = CapForPhase(TargetPhase, bTrios);
    if (Cap <= 0)
    {
        OutStatus = L"SurgeWarning: Phase " + std::to_wstring(TargetPhase) + L" has no Storm Surge cap.";
        return false;
    }

    if (DurationSeconds <= 0.f)
        DurationSeconds = 10.f;
    DurationSeconds = (std::max)(1.f, (std::min)(120.f, DurationSeconds));

    const double Time = (double)UGameplayStatics::GetTimeSeconds(World);
    std::vector<FAlivePlayer> Alive;
    CollectAlive(GameMode, Alive);
    const int AliveCount = (int)Alive.size();

    // Preview always highlights at least the lowest-damage entry, even when the
    // lobby is already at or under the cap; no damage will be applied.
    const int Excess = (std::max)(1, AliveCount - Cap);
    const AFortPlayerStateAthena* CutoffState = nullptr;
    const float Cutoff = ComputeCutoff(Alive, Excess, bTeamMode, CutoffState);
    const int AtRiskCount = (int)std::count_if(Alive.begin(), Alive.end(), [Cutoff, bTeamMode](const FAlivePlayer& Entry) {
        return IsAtRisk(Entry, Cutoff, bTeamMode);
    });

    ManualWarning.bActive = true;
    ManualWarning.ExpireTime = Time + (double)DurationSeconds;
    ManualWarning.Phase = TargetPhase;
    ManualWarning.Cap = Cap;
    ManualWarning.Cutoff = Cutoff;
    ManualWarning.ZonePhase = CurrentPhase;
    ManualWarning.ZoneState = ZoneState;

    // Native Warning state only: no Surge Pop edge and no damage while previewing.
    ApplyCapState(GameState, StormCapWarning, Cap, Cutoff);

    Bots::Log("[StormSurge] manual WARNING preview phase %d (cap %d, alive %d, cutoff %.0f, %d at risk) for %.1fs\n",
              TargetPhase, Cap, AliveCount, Cutoff, AtRiskCount, DurationSeconds);
    for (auto& Entry : Alive)
    {
        if (!Entry.State)
            continue;
        Bots::Log("[SurgeDebug] %s dmg=%.0f cutoff=%.0f atRisk=%d\n",
                  TargetLabel(Entry.State).c_str(), ScoreOf(Entry, bTeamMode), Cutoff,
                  IsAtRisk(Entry, Cutoff, bTeamMode) ? 1 : 0);
    }

    OutStatus = L"SurgeWarning: previewing Phase " + std::to_wstring(TargetPhase) +
                L" Warning for " + std::to_wstring((int)std::lround(DurationSeconds)) +
                L"s (cap " + std::to_wstring(Cap) +
                L", alive " + std::to_wstring(AliveCount) +
                L", cutoff " + std::to_wstring((int)std::lround(Cutoff)) +
                L", " + std::to_wstring(AtRiskCount) + L" at risk) - no damage.";
    return true;
}

void StormSurge::CancelWarning()
{
    if (!ManualWarning.bActive)
        return;

    ManualWarning.bActive = false;
    Bots::Log("[StormSurge] manual WARNING preview cleared\n");
}

FStormSurgeStatus StormSurge::GetStatus()
{
    std::lock_guard<FStaticLock> Lock(StatusMutex);
    return CachedStatus;
}

bool StormSurge::IsSurgeThreatActive()
{
    return bSurgeEnabled && bActiveSurgeCutoff &&
           (LastCapState == StormCapWarning || LastCapState == StormCapDamaging);
}

bool StormSurge::IsBelowSurgeCutoff(AFortPlayerStateAthena* State)
{
    if (!State || !bActiveSurgeCutoff)
        return false;

    float Score = 0.f;
    if (bActiveSurgeTeamMode)
    {
        auto It = TeamDamageDealt.find(State->TeamIndex);
        Score = It != TeamDamageDealt.end() ? It->second : 0.f;
    }
    else
    {
        auto It = DamageDealt.find(State);
        Score = It != DamageDealt.end() ? It->second : 0.f;
    }
    return Score + 0.001f < ActiveSurgeCutoff;
}

float StormSurge::GetSurgeCutoff()
{
    return bActiveSurgeCutoff ? ActiveSurgeCutoff : 0.f;
}

float StormSurge::GetDamageForState(AFortPlayerStateAthena* State)
{
    if (!State)
        return 0.f;
    auto It = DamageDealt.find(State);
    return It != DamageDealt.end() ? It->second : 0.f;
}

bool StormSurge::WasRecentlySurgeHit(AFortPlayerStateAthena* State, double MaxAgeSeconds)
{
    if (!State || LastSurgeTickWorldTime < 0.0)
        return false;
    auto It = LastSurgeTickTime.find(State);
    return It != LastSurgeTickTime.end() && It->second >= 0.0 && LastSurgeTickWorldTime - It->second <= MaxAgeSeconds;
}

void StormSurge::RequestEnabled(bool bEnable)
{
    std::lock_guard<FStaticLock> Lock(RequestMutex);
    if (PendingRequests.size() >= 64)
        return;
    FSurgeRequest Request;
    Request.Type = 0;
    Request.bEnable = bEnable;
    PendingRequests.push_back(Request);
}

void StormSurge::RequestWarning(int Phase, float Seconds)
{
    std::lock_guard<FStaticLock> Lock(RequestMutex);
    if (PendingRequests.size() >= 64)
        return;
    FSurgeRequest Request;
    Request.Type = 1;
    Request.Phase = Phase;
    Request.A = Seconds;
    PendingRequests.push_back(Request);
}

void StormSurge::RequestCancelWarning()
{
    std::lock_guard<FStaticLock> Lock(RequestMutex);
    if (PendingRequests.size() >= 64)
        return;
    FSurgeRequest Request;
    Request.Type = 2;
    PendingRequests.push_back(Request);
}

void StormSurge::RequestReset()
{
    std::lock_guard<FStaticLock> Lock(RequestMutex);
    if (PendingRequests.size() >= 64)
        return;
    FSurgeRequest Request;
    Request.Type = 3;
    PendingRequests.push_back(Request);
}

void StormSurge::RequestTuning(float Damage, float Interval)
{
    std::lock_guard<FStaticLock> Lock(RequestMutex);
    if (!PendingRequests.empty() && PendingRequests.back().Type == 4)
    {
        PendingRequests.back().A = Damage;
        PendingRequests.back().B = Interval;
        return;
    }
    if (PendingRequests.size() >= 64)
        return;
    FSurgeRequest Request;
    Request.Type = 4;
    Request.A = Damage;
    Request.B = Interval;
    PendingRequests.push_back(Request);
}

void StormSurge::RequestRefresh()
{
    std::lock_guard<FStaticLock> Lock(RequestMutex);
    if (PendingRequests.size() >= 64)
        return;
    FSurgeRequest Request;
    Request.Type = 5;
    PendingRequests.push_back(Request);
}

void StormSurge::PushLogLine(const char* Line)
{
    if (!Line || !*Line)
        return;

    std::lock_guard<FStaticLock> Lock(LogMutex);
    const char* Start = Line;
    for (const char* At = Line;; ++At)
    {
        if (*At == '\n' || *At == '\0')
        {
            size_t Length = (size_t)(At - Start);
            if (Length > 0 && Start[Length - 1] == '\r')
                --Length;
            if (Length > 0)
                DebugLines.emplace_back(Start, Length);
            if (*At == '\0')
                break;
            Start = At + 1;
        }
    }

    while (DebugLines.size() > MaxDebugLines)
        DebugLines.pop_front();
}

std::vector<std::string> StormSurge::GetLogLines()
{
    std::lock_guard<FStaticLock> Lock(LogMutex);
    return std::vector<std::string>(DebugLines.begin(), DebugLines.end());
}

void StormSurge::ClearLogLines()
{
    std::lock_guard<FStaticLock> Lock(LogMutex);
    DebugLines.clear();
}

void StormSurge::Tick()
{
    ProcessRequests();
    FStatusScope Scope;
    FStormSurgeStatus& St = Scope.Status;

    auto World = UWorld::GetWorld();
    if (!World)
        return;

    auto GameMode = (AFortGameMode*)World->AuthorityGameMode;
    auto GameState = GameMode ? GameMode->GameState : nullptr;
    if (!GameMode || !GameState)
        return;

    St.bGameReady = true;

    if (LastGameState != GameState)
    {
        LastGameState = GameState;
        ResetForMatch();
    }

    const double Time = (double)UGameplayStatics::GetTimeSeconds(World);
    Scope.Time = Time;

    const bool bInSafeZones = (EAthenaGamePhase)GameState->GamePhase >= EAthenaGamePhase::SafeZones;
    St.bInSafeZones = bInSafeZones;

    auto Zone = (AFortSafeZoneIndicator*)GameMode->SafeZoneIndicator;
    const bool bZoneReady = Zone && Zone->HasCurrentPhase();

    int Phase = -1;
    uint8 ZoneState = 0;
    if (bZoneReady)
    {
        Phase = Zone->CurrentPhase;
        ZoneState = ReadSafeZoneState(Zone);
        St.Phase = Phase;
        St.ZoneState = ZoneState;
    }

    const UFortPlaylistAthena* Playlist = GetPlaylist(GameState);
    const int SquadSize = Playlist && Playlist->HasMaxSquadSize() ? Playlist->MaxSquadSize : 1;
    const bool bTeamMode = SquadSize > 1;
    const bool bTrios = SquadSize == 3;
    St.SquadSize = SquadSize;
    St.bTeamMode = bTeamMode;
    St.bTrios = bTrios;
    bRoundTeamMode = bTeamMode;

    // Whole-match score is synced every tick (armed, disarmed, under or over
    // cap) so the native DAMAGE THRESHOLD line always shows the real DELTA.
    PublishNativeHudDamage(GameState, bTeamMode);

    std::vector<FAlivePlayer> Alive;
    int AliveCount = 0;
    if (bInSafeZones && bZoneReady)
    {
        CollectAlive(GameMode, Alive);
        AliveCount = (int)Alive.size();
        St.AliveCount = AliveCount;

        St.TargetPhase = (ZoneState == SafeZoneShrinking) ? Phase + 1 : Phase;
        St.Cap = St.TargetPhase >= 0 ? CapForPhase(St.TargetPhase, bTrios) : 0;
        St.bOverCap = St.Cap > 0 && AliveCount > St.Cap;

        // Whole-match damage for the human player, shown live in the tab even
        // during phases where the lobby is under cap. Negative score means a
        // bot; anything else is treated as a human.
        for (auto& Entry : Alive)
        {
            if (!Entry.State)
                continue;
            const bool bBot = Entry.State->HasbIsABot() ? Entry.State->bIsABot : false;
            if (!bBot)
            {
                St.bYouValid = true;
                St.YourDamage = ScoreOf(Entry, bTeamMode);
                break;
            }
        }

        if (St.bOverCap)
        {
            const int DisplayExcess = AliveCount - St.Cap;
            const AFortPlayerStateAthena* CutoffState = nullptr;
            St.Cutoff = ComputeCutoff(Alive, DisplayExcess, bTeamMode, CutoffState);
            const float DisplayCutoff = St.Cutoff;
            St.AtRiskCount = (int)std::count_if(Alive.begin(), Alive.end(), [DisplayCutoff, bTeamMode](const FAlivePlayer& Entry) {
                return IsAtRisk(Entry, DisplayCutoff, bTeamMode);
            });
            St.YourDelta = St.YourDamage - St.Cutoff;
            St.bYouAtRisk = St.bYouValid && St.YourDelta + 0.001f < 0.f;
        }
    }

    // Manual Warning preview: keep the native Warning visible without damaging
    // or preparing any shrink warning. It ends on expiry or any zone transition.
    if (ManualWarning.bActive)
    {
        const bool bZoneChanged = !bZoneReady || St.ZoneState != ManualWarning.ZoneState || St.Phase != ManualWarning.ZonePhase;
        if (!bInSafeZones || bZoneChanged || Time >= ManualWarning.ExpireTime)
        {
            Bots::Log("[StormSurge] manual WARNING preview ended (%s)\n",
                      !bInSafeZones ? "left safe zones" : (bZoneChanged ? "zone changed" : "expired"));
            ManualWarning.bActive = false;
        }
        else
        {
            NextSurgeTime = 0.0;
            ApplyCapState(GameState, StormCapWarning, ManualWarning.Cap, ManualWarning.Cutoff);
            return;
        }
    }

    if (!bSurgeEnabled || !bInSafeZones)
    {
        // Damage tracking is match-long: arming/disarming or leaving safe-zone
        // phases never clears it. Only a new GameState or manual Reset does.
        NextSurgeTime = 0.0;
        WarningEndTime = 0.0;
        WarningPhase = -1;
        ApplyCapState(GameState, StormCapNone, 0, 0.f);
        return;
    }

    if (!bZoneReady)
    {
        ClearState(GameState);
        return;
    }

    // Storm Surge damages only during the wait phase (SafeZoneHolding). The
    // resize warning/shrinking phase never ticks surge: the state machine is
    // cleared there and re-arms fresh once the safe zone holds again.
    if (ZoneState != SafeZoneHolding)
    {
        ClearState(GameState);
        return;
    }

    const float Interval = (std::max)(0.25f, FConfiguration::StormSurgeInterval);
    const bool bShrinking = false;

    // Holding enforces the current phase's cap.
    const int TargetPhase = Phase;
    const int Cap = CapForPhase(TargetPhase, bTrios);
    if (Cap <= 0)
    {
        ClearState(GameState);
        return;
    }

    const bool bNewTarget = (WarningPhase != TargetPhase);
    if (bNewTarget)
    {
        if (LastCapState == StormCapDamaging)
            Bots::Log("[StormSurge] target phase changed %d -> %d; re-arming\n", WarningPhase, TargetPhase);
        NextSurgeTime = 0.0;
        WarningEndTime = 0.0;
        WarningPhase = TargetPhase;
    }

    // Reaching the cap cancels immediately at any point (Warning or Damaging).
    // ClearState resets WarningPhase so a later breach starts a fresh warning.
    if (AliveCount <= Cap)
    {
        if (LastCapState == StormCapWarning || LastCapState == StormCapDamaging)
        {
            Bots::Log("[StormSurge] clear %s phase %d: %d alive <= cap %d\n",
                      bShrinking ? "shrink" : "wait", TargetPhase, AliveCount, Cap);
        }
        ClearState(GameState);
        return;
    }

    const int Excess = AliveCount - Cap;
    const AFortPlayerStateAthena* CutoffState = nullptr;
    const float Cutoff = ComputeCutoff(Alive, Excess, bTeamMode, CutoffState);
    const int AtRiskCount = (int)std::count_if(Alive.begin(), Alive.end(), [Cutoff, bTeamMode](const FAlivePlayer& Entry) {
        return IsAtRisk(Entry, Cutoff, bTeamMode);
    });

    if (AtRiskCount <= 0)
    {
        ClearState(GameState);
        return;
    }

    const char* ModeName = bTrios ? "trios" : (bTeamMode ? "duo/squad" : "solo");
    const char* ZoneName = bShrinking ? "shrinking" : "holding";

    // Warning starts as soon as the over-cap state is detected (shrink start,
    // fresh enable, or a later phase). It is never restarted or dropped just
    // because the circle finishes shrinking, and damaging begins the instant
    // the countdown expires if the lobby is still above the cap.
    if (bNewTarget || LastCapState != StormCapDamaging)
    {
        const float WarningSeconds = (std::max)(5.f, FConfiguration::StormSurgeWarning);
        if (bNewTarget || LastCapState != StormCapWarning)
        {
            WarningEndTime = Time + (double)WarningSeconds;
            Bots::Log("[StormSurge] WARNING phase %d (%s, target phase %d): %d alive, %s cap %d, cutoff %.0f, %d at risk, %.0fs countdown\n",
                      Phase, ZoneName, TargetPhase, AliveCount, ModeName, Cap, Cutoff, AtRiskCount, WarningSeconds);
            for (auto& Entry : Alive)
            {
                if (!Entry.State)
                    continue;
                Bots::Log("[SurgeDebug] %s dmg=%.0f cutoff=%.0f atRisk=%d\n",
                          TargetLabel(Entry.State).c_str(), ScoreOf(Entry, bTeamMode), Cutoff,
                          IsAtRisk(Entry, Cutoff, bTeamMode) ? 1 : 0);
            }
        }

        // Refresh the cutoff every tick because damage during the countdown
        // moves the threshold.
        ApplyCapState(GameState, StormCapWarning, Cap, Cutoff);

        if (Time + 0.001 < WarningEndTime)
            return;

        // Countdown expired with the lobby still over cap: transition once into
        // native Damaging. The first strike lands on this tick.
        Bots::Log("[StormSurge] ACTIVE phase %d (%s, target phase %d): %d alive, %s cap %d, cutoff %.0f, %d at risk\n",
                  Phase, ZoneName, TargetPhase, AliveCount, ModeName, Cap, Cutoff, AtRiskCount);
        for (auto& Entry : Alive)
        {
            if (!Entry.State)
                continue;
            Bots::Log("[SurgeDebug] %s dmg=%.0f cutoff=%.0f atRisk=%d\n",
                      TargetLabel(Entry.State).c_str(), ScoreOf(Entry, bTeamMode), Cutoff,
                      IsAtRisk(Entry, Cutoff, bTeamMode) ? 1 : 0);
        }
        ApplyCapState(GameState, StormCapDamaging, Cap, Cutoff);
        NextSurgeTime = Time;
    }

    // Keep the native threshold marking current while active.
    ApplyCapState(GameState, StormCapDamaging, Cap, Cutoff);

    if (Time + 0.001 < NextSurgeTime)
        return;

    NextSurgeTime = Time + Interval;
    LastSurgeTickWorldTime = Time;
    const float DamageAmount = (std::max)(1.f, FConfiguration::StormSurgeDamage);
    bool bStoppedAtCap = false;
    const int HitCount = ExecuteSurgeStrike(Alive, AliveCount, TargetPhase, Cap, Cutoff, bTeamMode, DamageAmount, bStoppedAtCap);

    if (HitCount > 0)
    {
        Bots::Log("[StormSurge] hit %d %s for %.0f shield-first damage (phase %d, cap %d, alive %d, cutoff %.0f)\n",
                  HitCount, bTeamMode ? "team(s)" : "player(s)", DamageAmount, TargetPhase, Cap, AliveCount, Cutoff);
    }

    if (bStoppedAtCap)
    {
        Bots::Log("[StormSurge] STOP phase %d: alive count reached cap %d\n", TargetPhase, Cap);
        ClearState(GameState);
    }
}
