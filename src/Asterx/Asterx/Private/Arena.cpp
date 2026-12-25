#include "pch.h"
#include "../Public/Arena.h"
#include "../Public/Bots.h"
#include "../Public/Configuration.h"
#include "../Public/Console.h"
#include "../Public/Overlay.h"
#include "../Plugins/CrashReporter/Public/CrashReporter.h"
#include "../../FortniteGame/Public/BattleRoyaleGamePhaseLogic.h"
#include "../../FortniteGame/Public/FortGameMode.h"
#include "../../FortniteGame/Public/FortPlayerControllerAthena.h"
#include <algorithm>
#pragma comment(lib, "Advapi32.lib")
#pragma comment(lib, "winhttp.lib")
#include <winhttp.h>
#include <cstdio>
#include <map>
#include <share.h>
#include <string>
#include <vector>

static double Now()
{
    return UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());
}

static AFortGameMode* GetGameMode()
{
    auto World = UWorld::GetWorld();
    return World ? (AFortGameMode*)World->AuthorityGameMode : nullptr;
}

// Backend HTTP (WinHTTP, short timeouts so a stopped backend never stalls the game thread)

static std::wstring Widen(const std::string& Text)
{
    if (Text.empty())
        return L"";
    int Size = MultiByteToWideChar(CP_UTF8, 0, Text.c_str(), (int)Text.size(), nullptr, 0);
    std::wstring Out((size_t)Size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, Text.c_str(), (int)Text.size(), Out.data(), Size);
    return Out;
}

static int BackendPort()
{
    static int Port = []() -> int
    {
        wchar_t Value[16]{};
        if (GetEnvironmentVariableW(L"ASTERX_BACKEND_PORT", Value, 16) > 0)
        {
            int Parsed = _wtoi(Value);
            if (Parsed > 0 && Parsed < 65536)
                return Parsed;
        }
        return FConfiguration::BackendPort;
    }();
    return Port;
}

static bool BackendRequest(const wchar_t* Method, const wchar_t* Path, const std::string& Body, std::string& Response, int32* OutStatus = nullptr)
{
    Response.clear();
    if (OutStatus)
        *OutStatus = 0;
    HINTERNET Session = WinHttpOpen(L"Asterx/24.20", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!Session)
        return false;
    WinHttpSetTimeouts(Session, 500, 500, 1000, 1500);
    HINTERNET Connect = WinHttpConnect(Session, FConfiguration::BackendHost, (INTERNET_PORT)BackendPort(), 0);
    if (!Connect)
    {
        WinHttpCloseHandle(Session);
        return false;
    }
    HINTERNET Request = WinHttpOpenRequest(Connect, Method, Path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!Request)
    {
        WinHttpCloseHandle(Connect);
        WinHttpCloseHandle(Session);
        return false;
    }
    static const wchar_t* Headers = L"Content-Type: application/json\r\n";
    LPVOID BodyPtr = Body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)Body.data();
    DWORD BodySize = (DWORD)Body.size();
    BOOL Sent = WinHttpSendRequest(Request, Headers, (DWORD)-1L, BodyPtr, BodySize, BodySize, 0);
    bool bOk = false;
    if (Sent && WinHttpReceiveResponse(Request, nullptr))
    {
        DWORD Status = 0, StatusSize = sizeof(Status);
        WinHttpQueryHeaders(Request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &Status, &StatusSize, WINHTTP_NO_HEADER_INDEX);
        if (OutStatus)
            *OutStatus = (int32)Status;
        DWORD Available = 0;
        while (WinHttpQueryDataAvailable(Request, &Available) && Available > 0)
        {
            std::string Chunk((size_t)Available, '\0');
            DWORD Read = 0;
            if (!WinHttpReadData(Request, Chunk.data(), Available, &Read) || Read == 0)
                break;
            Chunk.resize((size_t)Read);
            if (Response.size() + Chunk.size() > 65536)
                break;
            Response += Chunk;
        }
        bOk = Status >= 200 && Status < 300;
    }
    WinHttpCloseHandle(Request);
    WinHttpCloseHandle(Connect);
    WinHttpCloseHandle(Session);
    return bOk;
}

struct FBackendQueueState
{
    bool bCashCup = false;
    std::string playlist;
    std::string accountId;
};

static std::string JsonStringValue(const std::string& Json, const char* Key)
{
    const std::string Needle = std::string("\"") + Key + "\":\"";
    auto Start = Json.find(Needle);
    if (Start == std::string::npos)
        return "";
    Start += Needle.size();
    auto End = Json.find('"', Start);
    return End == std::string::npos ? "" : Json.substr(Start, End - Start);
}

static bool JsonTrueValue(const std::string& Json, const char* Key)
{
    const std::string Needle = std::string("\"") + Key + "\"";
    size_t Pos = Json.find(Needle);
    if (Pos == std::string::npos)
        return false;
    Pos += Needle.size();
    while (Pos < Json.size() && (Json[Pos] == ' ' || Json[Pos] == '\t' || Json[Pos] == '\r' || Json[Pos] == '\n'))
        ++Pos;
    if (Pos >= Json.size() || Json[Pos] != ':')
        return false;
    ++Pos;
    while (Pos < Json.size() && (Json[Pos] == ' ' || Json[Pos] == '\t' || Json[Pos] == '\r' || Json[Pos] == '\n'))
        ++Pos;
    return Json.compare(Pos, 4, "true") == 0;
}

static bool BackendQueueState(FBackendQueueState& Out)
{
    std::string Response;
    if (!BackendRequest(L"GET", L"/cashcup/api/queue-state", "", Response))
        return false;
    Out.playlist = JsonStringValue(Response, "playlist");
    Out.accountId = JsonStringValue(Response, "accountId");
    Out.bCashCup = JsonTrueValue(Response, "isCashCup")
                   || Out.playlist == "Playlist_ShowdownAlt_Solo" || Out.playlist == "Playlist_Showdown_Solo";
    return true;
}

static bool BackendWantsShowdown()
{
    FBackendQueueState State;
    return BackendQueueState(State) && State.bCashCup;
}

static bool IsAccountId(const std::string& Value)
{
    if (Value.empty() || Value.size() > 128)
        return false;
    for (char Letter : Value)
        if (!((Letter >= 'a' && Letter <= 'z') || (Letter >= 'A' && Letter <= 'Z') || (Letter >= '0' && Letter <= '9') || Letter == '_' || Letter == '.' || Letter == '-'))
            return false;
    return true;
}

static bool LooksLikeAccountId(const std::string& Value)
{
    if (Value.size() != 32)
        return false;
    for (char Letter : Value)
        if (!((Letter >= 'a' && Letter <= 'f') || (Letter >= 'A' && Letter <= 'F') || (Letter >= '0' && Letter <= '9')))
            return false;
    return true;
}

static std::string ResolveAccountId(const std::string& Name)
{
    // The ticket request records the accountId that queued for the Cash Cup; prefer it over the display name.
    FBackendQueueState State;
    if (BackendQueueState(State) && IsAccountId(State.accountId))
        return State.accountId;
    if (LooksLikeAccountId(Name))
        return Name;
    return IsAccountId(Name) ? Name : "";
}

static int BackendCashCupPoints(const std::string& AccountId)
{
    if (AccountId.empty())
        return -1;
    std::wstring Path = L"/cashcup/api/points/" + Widen(AccountId);
    std::string Response;
    if (!BackendRequest(L"GET", Path.c_str(), "", Response))
        return -1;
    const std::string Key = "\"pointsEarned\":";
    auto Start = Response.find(Key);
    if (Start == std::string::npos)
        return -1;
    return atoi(Response.c_str() + Start + Key.size());
}

static std::string CurrentMatchId;

static std::string MakeMatchId()
{
    char Text[96];
    snprintf(Text, sizeof(Text), "asterx-%lu-%llu", (unsigned long)GetCurrentProcessId(), (unsigned long long)GetTickCount64());
    return Text;
}

static int32 GetKills(AFortPlayerStateAthena* PlayerState)
{
    if (!PlayerState)
        return 0;
    return PlayerState->HasKillScore() ? PlayerState->KillScore : PlayerState->Kills;
}

// entry fee by division
struct FDivision
{
    int32 From, Fee;
};
static const FDivision Divisions[] = { { 0, 0 }, { 1000, 20 }, { 1500, 30 }, { 2500, 40 }, { 4000, 60 }, { 6000, 80 }, { 9000, 100 } };

static int32 GetFee(int32 Points)
{
    int32 Fee = 0;
    for (auto& Division : Divisions)
        if (Points >= Division.From)
            Fee = Division.Fee;
    return Fee;
}

// Saved points

static std::map<std::string, int32> Saved;
static bool bRead = false;
static bool bLoadedTournament = false;

static std::wstring GetFile(const wchar_t* Name)
{
    HMODULE Module = nullptr;
    wchar_t Path[MAX_PATH]{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&GetFile, &Module) || !GetModuleFileNameW(Module, Path, MAX_PATH))
        return L"";
    std::wstring Full = Path;
    return Full.substr(0, Full.find_last_of(L"\\/") + 1) + Name;
}

static std::wstring GetPointsFile()
{
    return GetFile(FConfiguration::bTournament ? L"Asterx-24.20-Tournament.txt" : L"Asterx-24.20-Arena.txt");
}

static std::string GetPc()
{
    wchar_t Guid[64]{};
    DWORD Size = sizeof(Guid);
    RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, Guid, &Size);
    uint64_t Hash = 14695981039346656037ull;
    for (auto Letter = Guid; *Letter; Letter++)
        Hash = (Hash ^ (uint64_t)*Letter) * 1099511628211ull;
    char Text[24];
    sprintf_s(Text, "%016llx", Hash);
    return Text;
}

static void Read()
{
    // Arena and Cash Cup keep separate files; reload when a match starts in the other mode so
    // one mode's points are never written into the other's file.
    const bool bTournament = FConfiguration::bTournament;
    if (bRead && bLoadedTournament == bTournament)
        return;
    Saved.clear();
    bRead = true;
    bLoadedTournament = bTournament;
    auto Path = GetPointsFile();
    auto File = Path.empty() ? nullptr : _wfsopen(Path.c_str(), L"r", _SH_DENYNO);
    if (!File)
        return;
    char Line[512];
    while (fgets(Line, sizeof(Line), File))
    {
        std::string Text = Line;
        if (Text.rfind("#pc ", 0) == 0)
        {
            if (Text.compare(4, 16, GetPc()) == 0)
                continue;
            Bots::Log("[Arena] these points were made on another PC: starting from 0\n");
            Saved.clear();
            break;
        }
        auto Space = Text.find(' ');
        if (Space == std::string::npos)
            continue;
        auto Name = Text.substr(Space + 1);
        while (!Name.empty() && (Name.back() == '\n' || Name.back() == '\r'))
            Name.pop_back();
        if (!Name.empty())
            Saved[Name] = (std::max)(0, atoi(Text.c_str()));
    }
    fclose(File);
}

static void Write()
{
    auto Path = GetPointsFile();
    auto File = Path.empty() ? nullptr : _wfsopen(Path.c_str(), L"w", _SH_DENYNO);
    if (!File)
        return;
    fprintf(File, "#pc %s\n", GetPc().c_str());
    for (auto& Player : Saved)
        fprintf(File, "%d %s\n", Player.second, Player.first.c_str());
    fclose(File);
}

// Mode

void Arena::AskMode()
{
    FBackendQueueState Queue;
    bool bQueuedShowdown = BackendQueueState(Queue) && Queue.bCashCup;
    if (bQueuedShowdown)
    {
        FConfiguration::bTournament = true;
        Bots::Log("[CashCup] Matchmaking playlist=%ls\n", FConfiguration::TournamentPlaylistName);
    }
    else if (FConfiguration::bAskMode && GetConsoleWindow())
    {
        const wchar_t* Question = L"\n\n   1 = ARENA\n\n   2 = TOURNAMENT\n";
        printf("%ls", Question);
        fflush(stdout);
        Console::Show(Question);
        if (auto Key = Console::AskKey(L"12", FConfiguration::AskModeTime))
            FConfiguration::bTournament = Key == L'2';
    }
    if (FConfiguration::bTournament)
        FConfiguration::Playlist = FConfiguration::TournamentPlaylist;
    Console::Show(FConfiguration::bTournament ? L"\n\n   TOURNAMENT\n\n   Loading...\n" : L"\n\n   ARENA\n\n   Loading...\n");

    auto Path = GetFile(L"Asterx-24.20-Mode.txt");
    if (auto File = Path.empty() ? nullptr : _wfsopen(Path.c_str(), L"w", _SH_DENYNO))
    {
        fputs(FConfiguration::bTournament ? "2 tournament\n" : "1 arena\n", File);
        fclose(File);
    }
}

void Arena::ShowReady()
{
    Console::Show(FConfiguration::bTournament ? L"\n\n   TOURNAMENT\n\n   Press F5 to join a game\n" : L"\n\n   ARENA\n\n   Press F5 to join a game\n");
}

// Current match

struct FEntrant
{
    FWeakObjectPtr Controller;
    std::string Name;
    std::string AccountId;
    bool bBot = false;
    bool bReported = false;
    size_t Places = 0;
    double NextSend = 0;
};
static std::vector<FEntrant> Entrants;
static bool bStarted = false, bWon = false;
static int32 MostPlayers = 0;

static std::string GetName(AFortPlayerControllerAthena* Controller)
{
    auto PlayerState = (AActor*)Controller->PlayerState;
    auto Function = PlayerState ? PlayerState->GetFunction("GetPlayerName") : nullptr;
    return Function ? std::string(PlayerState->Call<FString>(Function).ToString().c_str()) : std::string();
}

static void Show(FEntrant& Entrant, int32 Points = 0, int32 Count = 0, const wchar_t* Kind = L"-")
{
    auto Controller = (AActor*)Entrant.Controller.Get();
    if (!Controller)
        return;
    Overlay::Send(Controller, EOverlay::Score, std::to_wstring(Saved[Entrant.Name]) + L" " + std::to_wstring(Points) + L" " + std::to_wstring(Count) + L" " + Kind + (FConfiguration::bTournament ? L" tournament" : L" arena"));
    Entrant.NextSend = Now() + 20.0;
}

static void Add(FEntrant& Entrant, int32 Points, int32 Count, const wchar_t* Kind)
{
    Read();
    int32 Before = Saved[Entrant.Name];
    int32 After = (std::max)(0, Before + Points);
    Saved[Entrant.Name] = After;
    Show(Entrant, After - Before, Count, Kind);
    Write();
    Bots::Log("[Arena] %+d points (%ls), %d now\n", After - Before, Kind, After);
}

static FEntrant* Find(const AActor* Controller)
{
    for (auto& Entrant : Entrants)
        if (Entrant.Controller.Get() == Controller)
            return &Entrant;
    return nullptr;
}

static void Enter(AFortPlayerControllerAthena* Controller)
{
    FEntrant Entrant;
    Entrant.Controller = FWeakObjectPtr(Controller);
    Entrant.Name = GetName(Controller);
    if (Entrant.Name.empty())
        return;
        auto PlayerState = Controller->PlayerState;
    Entrant.bBot = PlayerState && PlayerState->HasbIsABot() && PlayerState->bIsABot;
    if (FConfiguration::bTournament && !Entrant.bBot)
    {
        // Load the local points file before seeding the live total, otherwise the first
        // `Add` reloads a stale file over the backend total.
        Read();
        Entrant.AccountId = ResolveAccountId(Entrant.Name);
        int32 Total = BackendCashCupPoints(Entrant.AccountId);
        if (Total >= 0)
        {
            Saved[Entrant.Name] = Total;
            Write();
        }
    }
    Entrants.push_back(Entrant);
    if (int32 Fee = FConfiguration::bTournament ? 0 : GetFee(Saved[Entrant.Name]))
        Add(Entrants.back(), -Fee, 1, L"MatchEntryFee");
    else
        Show(Entrants.back());
}

void SetupPlaylist(AFortGameMode* GameMode, AFortGameStateAthena* GameState);

static void TickMatch(double Time)
{
    auto GameMode = GetGameMode();
    if (!GameMode || !GameMode->GameState)
        return;
    auto Phase = (EAthenaGamePhase)GameMode->GameState->GamePhase;

    // A restarted map/mode returns to warmup: clear last match so a new matchId and reports are used.
    if (bStarted && Phase < EAthenaGamePhase::Aircraft)
    {
        bStarted = false;
        bWon = false;
        MostPlayers = 0;
        Entrants.clear();
        CurrentMatchId.clear();
    }

    // Follow the playlist the client queued for (Compete -> Solo Cash Cup sends Playlist_ShowdownAlt_Solo).
    // Only switch while the match has not started, so a live match keeps its ruleset.
    static double NextQueuePoll = 0;
    if (Time >= NextQueuePoll)
    {
        NextQueuePoll = Time + 2.0;
        FBackendQueueState Queue;
        if (BackendQueueState(Queue) && Queue.bCashCup != FConfiguration::bTournament && Phase < EAthenaGamePhase::Aircraft)
        {
            FConfiguration::bTournament = Queue.bCashCup;
            FConfiguration::Playlist = Queue.bCashCup ? FConfiguration::TournamentPlaylist : FConfiguration::DefaultPlaylist;
            SetupPlaylist(GameMode, GameMode->GameState);
            if (Queue.bCashCup)
                Bots::Log("[CashCup] Matchmaking playlist=%ls\n", FConfiguration::TournamentPlaylistName);
            Bots::Log("[Arena] queue state changed: playlist -> %ls\n", FConfiguration::Playlist);
        }
    }

    if (Phase < EAthenaGamePhase::Aircraft)
        return;
    if (!bStarted)
    {
        bStarted = true;
        Read();
        CurrentMatchId = MakeMatchId();
        Bots::Log("[Arena] mode: %s, playlist: %ls, match: %s\n", FConfiguration::bTournament ? "tournament" : "arena", FConfiguration::Playlist, CurrentMatchId.c_str());
    }
    if (!FConfiguration::bArenaPoints)
        return;

    for (auto& Player : GameMode->AlivePlayers)
        if (Player && Player->IsA<AFortPlayerControllerAthena>() && ((AFortPlayerControllerAthena*)Player)->PlayerState && !Find(Player))
            Enter((AFortPlayerControllerAthena*)Player);

    // Solo Cash Cup shows the backend-persisted total live; points arrive through the end-of-match report.
    if (FConfiguration::bTournament)
    {
        for (auto& Entrant : Entrants)
            if (Time >= Entrant.NextSend)
                Show(Entrant);
        return;
    }

    int32 Left = Bots::GetTotalPlayersLeft();
    MostPlayers = (std::max)(MostPlayers, Left);
    constexpr size_t Count = sizeof(FConfiguration::ArenaPlaces) / sizeof(FConfiguration::ArenaPlaces[0]);
    for (auto& Entrant : Entrants)
    {
        auto Controller = (AFortPlayerControllerAthena*)Entrant.Controller.Get();
        if (!Controller)
            continue;
        bool bAlive = Controller->MyFortPawn && Bots::IsAlivePawn(Controller->MyFortPawn);
        while (bAlive && !bWon && Phase >= EAthenaGamePhase::SafeZones && Entrant.Places < Count && Left > 0 && Left <= FConfiguration::ArenaPlaces[Entrant.Places])
        {
            int32 Place = FConfiguration::ArenaPlaces[Entrant.Places];
            int32 Points = FConfiguration::ArenaPlacePoints[Entrant.Places];
            Entrant.Places++;
            if (!FConfiguration::bTournament && MostPlayers > Place)
                Add(Entrant, Points, Place, L"Placement");
        }
        if (Time >= Entrant.NextSend)
            Show(Entrant);
    }
}

enum class EEvent
{
    Tick,
    Elimination,
    Victory,
    PlayerEliminated,
    PlayerLeft
};

static int32 CashCupPlacementPoints(int32 Place)
{
    constexpr int32 Count = (int32)(sizeof(FConfiguration::CashCupPlacementPoints) / sizeof(FConfiguration::CashCupPlacementPoints[0]));
    if (Place < 1 || Place > Count)
        return 0;
    return FConfiguration::CashCupPlacementPoints[Place - 1];
}

static int32 CashCupMatchPoints(int32 Place, int32 Kills)
{
    return CashCupPlacementPoints(Place) + (std::max)(0, Kills) * FConfiguration::CashCupElimination;
}

static int32 BackendPointsTotal(const std::string& Response)
{
    // The report response's record carries the persisted account total; never read the per-match pointsEarned.
    const std::string Needle = "\"pointsTotal\":";
    auto Start = Response.find(Needle);
    if (Start == std::string::npos)
        return -1;
    return atoi(Response.c_str() + Start + Needle.size());
}

// Sends one finished Solo Cash Cup match to the backend. The backend scores it, persists it to
// CashCup/points.json and the client's Compete tab / leaderboard pick it up on the next refresh.
static void ReportTournamentResult(AFortPlayerControllerAthena* Player, int32 Place, int32 Kills)
{
    if (!FConfiguration::bReportTournament || !FConfiguration::bTournament || !Player)
        return;
    auto Entrant = Find(Player);
    auto PlayerState = Player->PlayerState;
    if (!Entrant && PlayerState && PlayerState->HasbIsABot() && PlayerState->bIsABot)
        return;
    if (Entrant && (Entrant->bBot || Entrant->bReported))
        return;

    std::string Name = Entrant ? Entrant->Name : GetName(Player);
    std::string AccountId = Entrant && !Entrant->AccountId.empty() ? Entrant->AccountId : ResolveAccountId(Name);
    if (AccountId.empty())
    {
        Bots::Log("[CashCup] report skipped: no account id for '%s'\n", Name.c_str());
        return;
    }
    if (Place < 1)
        Place = 1;
    if (Kills < 0)
        Kills = 0;
    if (CurrentMatchId.empty())
        CurrentMatchId = MakeMatchId();
    int32 PointsEarned = CashCupMatchPoints(Place, Kills);

    char Body[768];
    snprintf(Body, sizeof(Body),
        "{\"accountId\":\"%s\",\"eventId\":\"epicgames_S24_SoloCashCup\",\"placement\":%d,\"eliminations\":%d,\"pointsEarned\":%d,\"matchId\":\"%s\"}",
        AccountId.c_str(), Place, Kills, PointsEarned, CurrentMatchId.c_str());
    if (Entrant)
        Entrant->bReported = true;

    std::string Response;
    int32 HttpStatus = 0;
    bool bOk = BackendRequest(L"POST", L"/fortnite/api/game/v2/events/reporttournamentstats", Body, Response, &HttpStatus);
    // The backend owns the 10-match cap. A 409 capReached is a terminal rejection:
    // never add points locally or pretend the match counted.
    const bool bCapReached = !bOk && (HttpStatus == 409 || Response.find("\"capReached\":true") != std::string::npos);
    if (bCapReached)
    {
        Bots::Log("[CashCup] Match 11+ rejected (409 capReached) \xE2\x80\x94 local total unchanged\n");
        return;
    }
    int32 Total = bOk ? BackendPointsTotal(Response) : -1;
    int32 Before = Saved[Name];
    if (Total < 0)
        Total = Before + PointsEarned;
    Saved[Name] = Total;
    Write();
    if (Entrant)
        Show(*Entrant, Total - Before, Place, L"CashCup");
    Bots::Log("[CashCup] MatchEnd account=%s placement=%d elims=%d +%d -> total=%d\n", AccountId.c_str(), Place, Kills, PointsEarned, Total);
    if (!bOk)
        Bots::Log("[CashCup] report failed: backend did not accept match %s (HTTP %d)\n", CurrentMatchId.c_str(), HttpStatus);
}

static void Handle(EEvent Event, AActor* Controller, uint8 Team)
{
    if (Event == EEvent::Tick)
        return TickMatch(Now());
    if (Event == EEvent::Elimination)
    {
        auto Entrant = Controller ? Find(Controller) : nullptr;
        if (!Entrant)
            return;
        if (FConfiguration::bTournament)
        {
            // Solo Cash Cup: feed the Showdown HUD +2 per kill live. Bots never own a HUD and
            // their names must not leak into the local points file. The match-end report still
            // sends placement + eliminations; the backend stays the source of the total.
            if (!Entrant->bBot)
                Add(*Entrant, FConfiguration::CashCupElimination, 1, L"Eliminations");
            return;
        }
        Add(*Entrant, FConfiguration::ArenaElimination, 1, L"Eliminations");
        return;
    }
    if (Event == EEvent::PlayerEliminated)
    {
        auto Player = (AFortPlayerControllerAthena*)Controller;
        auto PlayerState = Player ? Player->PlayerState : nullptr;
        if (PlayerState)
            ReportTournamentResult(Player, PlayerState->HasPlace() ? PlayerState->Place : 0, GetKills(PlayerState));
        return;
    }
    if (Event == EEvent::PlayerLeft)
    {
        auto Player = (AFortPlayerControllerAthena*)Controller;
        auto PlayerState = Player ? Player->PlayerState : nullptr;
        int32 Place = PlayerState && PlayerState->HasPlace() && PlayerState->Place > 0 ? PlayerState->Place : Bots::GetTotalPlayersLeft();
        ReportTournamentResult(Player, Place, PlayerState ? GetKills(PlayerState) : 0);
        return;
    }
    if (bWon)
        return;
    bWon = true;
    for (auto& Entrant : Entrants)
    {
        auto Player = (AFortPlayerControllerAthena*)Entrant.Controller.Get();
        if (Player && Player->PlayerState && Player->PlayerState->TeamIndex == Team)
        {
            if (FConfiguration::bArenaPoints && !FConfiguration::bTournament)
                Add(Entrant, FConfiguration::ArenaVictory, 1, L"Placement");
            ReportTournamentResult(Player, 1, GetKills(Player->PlayerState));
        }
    }
}

static void Guarded(EEvent Event, AActor* Controller, uint8 Team)
{
    static int Faults = 0;
    if (Faults >= 5 || !UWorld::GetWorld())
        return;
    bool bOk = true;
    GCrashGuardDepth++;
    __try
    {
        Handle(Event, Controller, Team);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        bOk = false;
    }
    GCrashGuardDepth--;
    if (!bOk)
        Bots::Log("[Arena] Event %d faulted (%d)\n", (int)Event, ++Faults);
}

void Arena::OnElimination(AActor* KillerController)
{
    if (FConfiguration::bArenaPoints && KillerController)
        Guarded(EEvent::Elimination, KillerController, 0);
}

void Arena::OnPlayerEliminated(AActor* VictimController)
{
    if (VictimController && FConfiguration::bTournament && FConfiguration::bReportTournament)
        Guarded(EEvent::PlayerEliminated, VictimController, 0);
}

void Arena::OnPlayerLeft(AActor* Controller)
{
    if (Controller && FConfiguration::bTournament && FConfiguration::bReportTournament)
        Guarded(EEvent::PlayerLeft, Controller, 0);
}

void Arena::OnVictory(uint8 Team)
{
    if (FConfiguration::bArenaPoints)
        Guarded(EEvent::Victory, nullptr, Team);
    else if (FConfiguration::bTournament && FConfiguration::bReportTournament)
        Guarded(EEvent::Victory, nullptr, Team);
}

void Arena::Tick()
{
    static double NextTime = 0;
    if (!UWorld::GetWorld())
        return;
    auto Time = Now();
    if (Time < NextTime)
        return;
    NextTime = Time + 0.5;
    Guarded(EEvent::Tick, nullptr, 0);
}
