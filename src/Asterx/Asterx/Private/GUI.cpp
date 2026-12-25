#include "pch.h"
#include "../Public/GUI.h"
#include "../../FortniteGame/Public/BattleRoyaleGamePhaseLogic.h"
#include "../../FortniteGame/Public/BuildingSMActor.h"
#include "../../ImGui/imgui.h"
#include "../../ImGui/imgui_impl_dx11.h"
#include "../../ImGui/imgui_impl_win32.h"
#include "../Public/Configuration.h"
#include "../Public/Console.h"
#include "../Public/Events.h"
#include "../Public/Bots.h"
#include "../Public/StormSurge.h"
#include <d3d11.h>
#include <fstream>
#include <sstream>
#pragma comment(lib, "d3d11.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

UINT g_ResizeWidth = 0, g_ResizeHeight = 0;

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg)
    {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
            return 0;
        g_ResizeWidth = (UINT)LOWORD(lParam);
        g_ResizeHeight = (UINT)HIWORD(lParam);
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU)
            return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hWnd, msg, wParam, lParam);
}

auto WindowWidth = 533;
auto WindowHeight = 400;

static const char* SurgeStateName(uint8 State)
{
    switch (State)
    {
    case 0: return "None";
    case 1: return "Clear";
    case 2: return "Warning";
    case 3: return "Damaging";
    default: return "Pending";
    }
}

static const char* SurgeZoneStateName(int State)
{
    if (State == 2) return "Holding";
    if (State == 3) return "Shrinking";
    return "Other";
}

// Storm Surge tab. Everything here is lock/queue safe and never calls a game
// function or mutates game state on the GUI thread; StormSurge::Tick applies it.
static void DrawStormSurgeTab(float main_scale)
{
    FStormSurgeStatus Status = StormSurge::GetStatus();

    bool bEnabled = Status.bEnabled;
    if (ImGui::Checkbox("Enable Storm Surge", &bEnabled))
        StormSurge::RequestEnabled(bEnabled);

    ImGui::SeparatorText("Status");
    if (!Status.bGameReady)
        ImGui::TextUnformatted("Waiting for an active match...");
    else
    {
        ImGui::Text("Native: %s%s   %s", SurgeStateName(Status.NativeState),
                    Status.bActive ? " (ACTIVE)" : "", Status.bEnabled ? "ARMED" : "DISARMED");
        ImGui::Text("Zone: %s   Phase: %d   Target Phase: %d",
                    SurgeZoneStateName(Status.ZoneState), Status.Phase, Status.TargetPhase);

        const char* Mode = Status.bTrios ? "Trios"
                           : (Status.SquadSize <= 1 ? "Solo"
                              : (Status.SquadSize == 2 ? "Duos" : "Squad"));
        ImGui::Text("Squad: %s (%d)   Alive: %d   Cap: %d   At Risk: %d",
                    Mode, Status.SquadSize, Status.AliveCount, Status.Cap, Status.AtRiskCount);

        char NextHit[32];
        if (Status.bActive)
            sprintf_s(NextHit, "%.1fs", Status.NextTickIn);
        else
            strcpy_s(NextHit, "-");
        ImGui::Text("Surge Threshold: %.0f   Next Hit: %s", Status.Cutoff, NextHit);

        // Live whole-match tracker: stays active while Damaging and refreshes
        // every frame from the game-thread snapshot as damage is dealt.
        ImGui::SeparatorText("Your Surge Score (whole match)");
        const char* ScoreLabel = Status.bTeamMode ? "Team damage" : "Your damage";
        if (!Status.bYouValid)
            ImGui::TextDisabled("Waiting for your player state...");
        else if (Status.bOverCap)
        {
            if (Status.bYouAtRisk)
            {
                ImGui::TextColored(ImVec4(1.f, 0.35f, 0.35f, 1.f),
                                   "BELOW THRESHOLD  -  %s %.0f  /  threshold %.0f  (need +%.0f)",
                                   ScoreLabel, Status.YourDamage, Status.Cutoff, -Status.YourDelta);
                if (Status.bActive)
                    ImGui::TextColored(ImVec4(1.f, 0.35f, 0.35f, 1.f),
                                       "STORM STRIKE IN %.1fs  -  deal damage or get zapped for %.0f HP",
                                       Status.NextTickIn, Status.DamagePerTick);
                else
                    ImGui::TextColored(ImVec4(1.f, 0.55f, 0.30f, 1.f),
                                       "At risk: climb above %.0f before the countdown ends.", Status.Cutoff);
            }
            else
            {
                ImGui::TextColored(ImVec4(0.45f, 1.f, 0.55f, 1.f),
                                   "SAFE  -  %s %.0f  /  threshold %.0f  (+%.0f above)",
                                   ScoreLabel, Status.YourDamage, Status.Cutoff, Status.YourDelta);
                ImGui::TextDisabled("Keep dealing damage if the threshold climbs past you.");
            }
        }
        else
        {
            ImGui::Text("%s %.0f   (alive %d <= cap %d, surge inactive)",
                        ScoreLabel, Status.YourDamage, Status.AliveCount, Status.Cap);
            ImGui::TextDisabled("Whole-match tracking continues; the threshold appears when alive > cap.");
        }

        if (Status.bWarningCountdown)
        {
            ImGui::TextColored(ImVec4(1.f, 0.75f, 0.30f, 1.f),
                               "Warning Countdown: %.1fs left before %.0f shield-first hits (%.1fs apart)",
                               Status.WarningRemaining, Status.DamagePerTick, Status.Interval);
        }

        if (!Status.bInSafeZones)
            ImGui::TextDisabled("Not in safe-zone phase.");
        if (Status.bManualWarning)
        {
            ImGui::TextColored(ImVec4(1.f, 0.75f, 0.30f, 1.f),
                               "Warning Preview: Phase %d  Cap %d  Cutoff %.0f  %.1fs left",
                               Status.ManualWarningPhase, Status.ManualWarningCap,
                               Status.ManualWarningCutoff, Status.ManualWarningRemaining);
        }
    }

    ImGui::SeparatorText("Tuning");
    float Damage = Status.DamagePerTick;
    float Interval = Status.Interval;
    ImGui::SetNextItemWidth(180 * main_scale);
    bool bTuningChanged = ImGui::SliderFloat("Damage / Hit", &Damage, 1.f, 100.f, "%.0f HP");
    ImGui::SetNextItemWidth(180 * main_scale);
    bTuningChanged |= ImGui::SliderFloat("Hit Interval", &Interval, 1.f, 30.f, "%.1f s");
    if (bTuningChanged)
        StormSurge::RequestTuning(Damage, Interval);
    if (ImGui::Button("Reset Standard (25 HP / 5s / 30s warning)"))
        StormSurge::RequestTuning(25.f, 5.f);

    ImGui::SeparatorText("Warning Preview (No Damage)");
    static int PreviewPhase = 0;
    static float PreviewSeconds = 10.f;
    ImGui::SetNextItemWidth(150 * main_scale);
    if (ImGui::InputInt("Phase (0 = auto)", &PreviewPhase))
        PreviewPhase = (std::max)(0, (std::min)(12, PreviewPhase));
    ImGui::SetNextItemWidth(150 * main_scale);
    if (ImGui::SliderFloat("Seconds", &PreviewSeconds, 1.f, 120.f, "%.0f s"))
        PreviewSeconds = (std::max)(1.f, (std::min)(120.f, PreviewSeconds));
    if (ImGui::Button("Trigger Surge Warning"))
        StormSurge::RequestWarning(PreviewPhase, PreviewSeconds);
    ImGui::SameLine();
    if (ImGui::Button("Clear Warning"))
        StormSurge::RequestCancelWarning();

    ImGui::SeparatorText("Match Tracking");
    if (ImGui::Button("Reset Tracking & State"))
        StormSurge::RequestReset();
    ImGui::SameLine();
    ImGui::TextDisabled("clears cumulative player/team damage");

    ImGui::SeparatorText("Phase Caps");
    if (ImGui::BeginTable("SurgeCaps", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
    {
        ImGui::TableSetupColumn("Phase");
        ImGui::TableSetupColumn("Solos / Duos");
        ImGui::TableSetupColumn("Trios");
        ImGui::TableHeadersRow();

        for (int Phase = 2; Phase <= 12; ++Phase)
        {
            const bool bCurrent = (Phase == Status.TargetPhase);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (bCurrent)
                ImGui::TextColored(ImVec4(1.f, 0.55f, 0.65f, 1.f), "%d *", Phase);
            else
                ImGui::Text("%d", Phase);
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%d", StormSurge::GetCapForPhase(Phase, false));
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%d", StormSurge::GetCapForPhase(Phase, true));
        }

        ImGui::EndTable();
    }
    ImGui::TextDisabled("Phases 0-1 are off. First opportunity: wait phase of Phase 2.");

    ImGui::SeparatorText("Surge Log");
    static bool bAutoScroll = true;
    ImGui::Checkbox("Auto-scroll", &bAutoScroll);
    ImGui::SameLine();
    std::vector<std::string> Lines = StormSurge::GetLogLines();
    if (ImGui::Button("Copy Log"))
    {
        std::string All;
        for (auto& Line : Lines)
        {
            All += Line;
            All += '\n';
        }
        ImGui::SetClipboardText(All.c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear Log"))
        StormSurge::ClearLogLines();
    ImGui::SameLine();
    ImGui::TextDisabled("%d line(s)", (int)Lines.size());

    ImGui::BeginChild("SurgeLog", ImVec2(0, 180 * main_scale), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysVerticalScrollbar);
    for (auto& Line : Lines)
        ImGui::TextUnformatted(Line.c_str());
    if (bAutoScroll && !Lines.empty())
        ImGui::SetScrollHereY(1.f);
    ImGui::EndChild();
}

void GUI::Init()
{
    ImGui_ImplWin32_EnableDpiAwareness();
    float main_scale = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY));

    WNDCLASS wc{};
    wc.lpszClassName = L"AsterxWC";
    wc.lpfnWndProc = WndProc;
    RegisterClass(&wc);

    wchar_t buffer[67];
    swprintf_s(buffer,
               VersionInfo.EngineVersion >= 5.0 ? L"Asterx 24.20 (FN %.2f, UE %.1f)"
                                                : (VersionInfo.FortniteVersion >= 5.00 || VersionInfo.FortniteVersion < 1.2 ? L"Asterx 24.20 (FN %.2f, UE %.2f)" : L"Asterx 24.20 (FN %.1f, UE %.2f)"),
               VersionInfo.FortniteVersion, VersionInfo.EngineVersion);
    auto hWnd = CreateWindow(wc.lpszClassName, buffer, WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX & ~WS_THICKFRAME, 100, 100, (int)(WindowWidth * main_scale), (int)(WindowHeight * main_scale), nullptr, nullptr, nullptr,
                             nullptr);

    IDXGISwapChain* g_pSwapChain = nullptr;
    ID3D11Device* g_pd3dDevice = nullptr;
    ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;

    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    // createDeviceFlags |= D3D11_CREATE_DEVICE_DEBUG;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_0,
    };
    HRESULT res =
        D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res == DXGI_ERROR_UNSUPPORTED)
        res =
            D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res != S_OK)
        return;

    ID3D11RenderTargetView* g_mainRenderTargetView;

    ID3D11Texture2D* pBackBuffer;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
    pBackBuffer->Release();

    ShowWindow(hWnd, SW_SHOWDEFAULT);
    UpdateWindow(hWnd);
    if constexpr (FConfiguration::bGUI && FConfiguration::bServerLogWindow)
        Console::PlaceLogWindowBeside(hWnd);
    DWORD dwMyID = ::GetCurrentThreadId();
    DWORD dwCurID = ::GetWindowThreadProcessId(hWnd, NULL);
    AttachThreadInput(dwCurID, dwMyID, TRUE);
    SetWindowPos(hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
    SetWindowPos(hWnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOSIZE | SWP_NOMOVE);
    SetForegroundWindow(hWnd);
    SetFocus(hWnd);
    SetActiveWindow(hWnd);
    AttachThreadInput(dwCurID, dwMyID, FALSE);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    (void)io;
    io.IniFilename = NULL;
    // io.DisplaySize = ImGui::GetMainViewport()->Size;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

    ImFontConfig FontConfig;
    FontConfig.FontDataOwnedByAtlas = false;
    ImGui::GetIO().Fonts->AddFontFromMemoryTTF((void*)font, sizeof(font), 17.f, &FontConfig);

    auto& mStyle = ImGui::GetStyle();
    mStyle.WindowRounding = 0.f;
    mStyle.ItemSpacing = ImVec2(20, 6);
    mStyle.ItemInnerSpacing = ImVec2(8, 4);
    mStyle.FrameRounding = 4.5f;
    mStyle.GrabMinSize = 14.0f;
    mStyle.GrabRounding = 16.0f;
    mStyle.ScrollbarSize = 12.0f;
    mStyle.ScrollbarRounding = 16.0f;
    mStyle.ChildRounding = 8.f;

    ImGuiStyle& style = mStyle;
    style.Colors[ImGuiCol_Text] = ImVec4(0.85f, 0.95f, 0.90f, 0.80f);
    style.Colors[ImGuiCol_TextDisabled] = ImVec4(0.85f, 0.95f, 0.90f, 0.30f);
    style.Colors[ImGuiCol_TitleBg] = ImVec4(0.29f, 0.29f, 0.29f, 1.00f);
    style.Colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.20f, 0.22f, 0.27f, 0.75f);
    style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.29f, 0.29f, 0.29f, 1.00f);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.29f, 0.29f, 0.29f, 1.00f);
    style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.43f, 0.43f, 0.43f, 0.85f);
    style.Colors[ImGuiCol_FrameBgActive] = ImVec4(0.46f, 0.46f, 0.46f, 1.00f);
    style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.20f, 0.22f, 0.27f, 0.47f);
    style.Colors[ImGuiCol_CheckMark] = ImVec4(0.67f, 0.67f, 0.67f, 1.00f);
    style.Colors[ImGuiCol_SliderGrab] = ImVec4(0.20f, 0.20f, 0.20f, 0.67f);
    style.Colors[ImGuiCol_SliderGrabActive] = ImVec4(0.59f, 0.59f, 0.59f, 1.00f);
    style.Colors[ImGuiCol_Button] = ImVec4(0.25f, 0.25f, 0.25f, 0.75f);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.43f, 0.43f, 0.43f, 0.85f);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.46f, 0.46f, 0.46f, 1.00f);
    style.Colors[ImGuiCol_Header] = ImVec4(0.92f, 0.18f, 0.29f, 0.76f);
    style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.92f, 0.18f, 0.29f, 0.86f);
    style.Colors[ImGuiCol_HeaderActive] = ImVec4(0.92f, 0.18f, 0.29f, 1.00f);
    style.Colors[ImGuiCol_TextSelectedBg] = ImVec4(0.92f, 0.18f, 0.29f, 0.43f);
    style.Colors[ImGuiCol_PopupBg] = ImVec4(0.20f, 0.22f, 0.27f, 0.9f);
    style.Colors[ImGuiCol_Tab] = ImVec4(0.25f, 0.25f, 0.25f, 1.0f);
    style.Colors[ImGuiCol_TabSelected] = ImVec4(0.29f, 0.29f, 0.29f, 1.0f);
    style.Colors[ImGuiCol_TabHovered] = ImVec4(0.32f, 0.32f, 0.32f, 1.0f);
    // ImGui::StyleColorsDark();

    // ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(main_scale);
    style.FontScaleDpi = main_scale;

    ImGui_ImplWin32_Init(hWnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    ImVec4 clear_color = ImVec4(0.45f, 0.55f, 0.60f, 1.00f);
    bool done = false;
    bool g_SwapChainOccluded = false;

    while (!done)
    {
        MSG msg;

        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
                done = true;
        }

        if (done)
            break;

        if (g_SwapChainOccluded && g_pSwapChain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED)
        {
            Sleep(10);
            continue;
        }

        if (g_ResizeWidth != 0 && g_ResizeHeight != 0)
        {
            g_mainRenderTargetView->Release();

            g_pSwapChain->ResizeBuffers(0, g_ResizeWidth, g_ResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_ResizeWidth = g_ResizeHeight = 0;

            ID3D11Texture2D* pBackBuffer;
            g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
            g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
            pBackBuffer->Release();
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        main_scale = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY));
        ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(WindowWidth * main_scale, WindowHeight * main_scale), ImGuiCond_Always);

        ImGui::Begin("Asterx 24.20", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar);

        static int SelectedUI = 0;
        static int hasEvent = 0;

        if (hasEvent == 0)
        {
            hasEvent = 1;
            for (auto& Event : Events::EventsArray)
            {
                if (Event.EventVersion != VersionInfo.FortniteVersion)
                    continue;

                hasEvent = 2;
            }
        }
        if (ImGui::BeginTabBar(""))
        {
            if (ImGui::BeginTabItem("Main"))
            {
                SelectedUI = 0;
                ImGui::EndTabItem();
            }

            if (gsStatus == StartedMatch)
            {
                if (ImGui::BeginTabItem("Zones"))
                {
                    SelectedUI = 1;
                    ImGui::EndTabItem();
                }

                if (hasEvent == 2 && ImGui::BeginTabItem("Events"))
                {
                    SelectedUI = 2;
                    ImGui::EndTabItem();
                }
            }

            if (ImGui::BeginTabItem("Dump"))
            {
                SelectedUI = 4;
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Misc"))
            {
                SelectedUI = 3;
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Storm Surge"))
            {
                SelectedUI = 5;
                ImGui::EndTabItem();
            }

            // do not remove
            if (ImGui::TabItemButton("jinx_on_reboot — base  |  danfn1234 — surge"))
                ImGui::EndTabItem();

            ImGui::EndTabBar();
        }

        static char commandBuffer[1024] = { 0 };
        auto GameMode = UWorld::GetWorld() ? (AFortGameMode*)UWorld::GetWorld()->AuthorityGameMode : nullptr;
        switch (SelectedUI)
        {
        case 0:
        {
            if (gsStatus >= Joinable)
                ImGui::BeginChild("ServerInfo", ImVec2(245 * main_scale, 150 * main_scale), ImGuiChildFlags_Borders /*, ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_AlwaysHorizontallScrollbar */);
            ImGui::Text((std::string("Status: ") + (gsStatus == NotReady ? "Setting up the server..." : (gsStatus == Joinable ? "Joinable!" : "Match Started"))).c_str());
            if (gsStatus >= Joinable)
            {
                ImGui::Text((std::string("Bots Alive: ") + std::to_string(Bots::GetAliveBotCount()) + " (spawned " + std::to_string(Bots::GetSpawnedBotCount()) + ")").c_str());
                ImGui::Text((std::string("Player Count: ") + std::to_string(GameMode->HasAlivePlayers() ? GameMode->AlivePlayers.Num() : 0)).c_str());
                ImGui::Text((std::string("Port: ") + std::to_string(FConfiguration::Port)).c_str());

                auto Playlist = VersionInfo.FortniteVersion >= 3.5 && GameMode->HasWarmupRequiredPlayerCount()
                                    ? (GameMode->GameState->HasCurrentPlaylistInfo() ? GameMode->GameState->CurrentPlaylistInfo.BasePlaylist : GameMode->GameState->CurrentPlaylistData)
                                    : nullptr;

                if (Playlist)
                {
                    FString Name = UKismetTextLibrary::Conv_TextToString(Playlist->UIDisplayName);
                    ImGui::Text((UEAllocatedString("Playlist: ") + Name.ToString()).c_str());
                }
                ImGui::Text((std::string("Running for ") + std::to_string((int)floor(UGameplayStatics::GetTimeSeconds(GameMode))) + "s").c_str());
            }
            if (gsStatus >= Joinable)
            {
                ImGui::EndChild();
                ImGui::Spacing();
            }

            if (gsStatus <= Joinable)
                ImGui::Checkbox("Lategame", &FConfiguration::bLateGame);

            static const char* DifficultyNames[] = { "Easy", "Normal", "Hard", "Insane" };
            int CurrentDifficulty = (int)Bots::GetDifficulty();
            ImGui::SetNextItemWidth(180 * main_scale);
            if (ImGui::Combo("Bot Difficulty", &CurrentDifficulty, DifficultyNames, IM_ARRAYSIZE(DifficultyNames)))
                Bots::SetDifficulty((EBotDifficulty)CurrentDifficulty);

            if (gsStatus == Joinable && ImGui::Button("Start Bus Early"))
            {
                if (UFortGameStateComponent_BattleRoyaleGamePhaseLogic::GetDefaultObj())
                {
                    UFortGameStateComponent_BattleRoyaleGamePhaseLogic::bStartAircraft = true;
                    // auto GamePhaseLogic = UFortGameStateComponent_BattleRoyaleGamePhaseLogic::Get();

                    // GamePhaseLogic->StartAircraftPhase();
                }
                else
                    UKismetSystemLibrary::ExecuteConsoleCommand(UWorld::GetWorld(), FString(L"startaircraft"), nullptr);
            }

            ImGui::InputText("Console Command", commandBuffer, 1024);

            if (ImGui::Button("Execute"))
            {
                std::string str = commandBuffer;
                auto wstr = std::wstring(str.begin(), str.end());

                UKismetSystemLibrary::ExecuteConsoleCommand(UWorld::GetWorld(), FString(wstr.c_str()), nullptr);
            }
            break;
        }
        case 1:
            if (ImGui::Button("Pause Safe Zone"))
            {
                UFortGameStateComponent_BattleRoyaleGamePhaseLogic::bPausedZone = true;
                if (GameMode->HasbSafeZonePaused())
                    GameMode->bSafeZonePaused = true;
                UKismetSystemLibrary::ExecuteConsoleCommand(UWorld::GetWorld(), FString(L"pausesafezone"), nullptr);
            }

            if (ImGui::Button("Resume Safe Zone"))
            {
                UFortGameStateComponent_BattleRoyaleGamePhaseLogic::bPausedZone = false;
                if (GameMode->HasbSafeZonePaused())
                    GameMode->bSafeZonePaused = false;
                UKismetSystemLibrary::ExecuteConsoleCommand(UWorld::GetWorld(), FString(L"startsafezone"), nullptr);
            }

            if (ImGui::Button("Skip Safe Zone"))
            {
                if (GameMode->HasSafeZoneIndicator())
                {
                    if (GameMode->SafeZoneIndicator)
                    {
                        GameMode->SafeZoneIndicator->SafeZoneStartShrinkTime = (float)UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());
                        GameMode->SafeZoneIndicator->SafeZoneFinishShrinkTime = GameMode->SafeZoneIndicator->SafeZoneStartShrinkTime + 0.05f;
                    }
                }
                else
                {
                    auto GamePhaseLogic = UFortGameStateComponent_BattleRoyaleGamePhaseLogic::Get(UWorld::GetWorld());

                    if (GamePhaseLogic->SafeZoneIndicator)
                    {
                        GamePhaseLogic->SafeZoneIndicator->SafeZoneStartShrinkTime = (float)UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());
                        GamePhaseLogic->SafeZoneIndicator->SafeZoneFinishShrinkTime = GamePhaseLogic->SafeZoneIndicator->SafeZoneStartShrinkTime + 0.05f;
                    }
                }

                // UKismetSystemLibrary::ExecuteConsoleCommand(UWorld::GetWorld(), FString(L"skipsafezone"), nullptr);
            }

            if (ImGui::Button("Start Shrinking Safe Zone"))
            {
                if (GameMode->HasSafeZoneIndicator())
                {
                    if (GameMode->SafeZoneIndicator)
                        GameMode->SafeZoneIndicator->SafeZoneStartShrinkTime = (float)UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());
                }
                else
                {
                    auto GamePhaseLogic = UFortGameStateComponent_BattleRoyaleGamePhaseLogic::Get(UWorld::GetWorld());

                    if (GamePhaseLogic->SafeZoneIndicator)
                        GamePhaseLogic->SafeZoneIndicator->SafeZoneStartShrinkTime = (float)UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());
                }

                // UKismetSystemLibrary::ExecuteConsoleCommand(UWorld::GetWorld(), FString(L"startshrinksafezone"), nullptr);
            }

            break;
        case 2:
            if (ImGui::Button("Start Event"))
                Events::StartEvent();

            break;
        case 3:
            ImGui::Checkbox("Infinite Materials", &FConfiguration::bInfiniteMats);
            ImGui::Checkbox("Infinite Ammo", &FConfiguration::bInfiniteAmmo);
            ImGui::Checkbox("Keep Inventory", &FConfiguration::bKeepInventory);

            ImGui::SliderInt("Siphon Amount:", &FConfiguration::SiphonAmount, 0, 200);
            ImGui::SliderInt("Tick Rate:", &FConfiguration::MaxTickRate, 30, 240);

            if (ImGui::Button("Reset Builds"))
            {
                TArray<ABuildingSMActor*> Builds;
                Utils::GetAll<ABuildingSMActor>(Builds);

                for (auto& Build : Builds)
                    if (Build->bPlayerPlaced)
                        Build->K2_DestroyActor();

                Builds.Free();
            }

            if (ImGui::Button("Destroy Floor Loot"))
            {
                TArray<AFortPickupAthena*> Pickups;
                Utils::GetAll<AFortPickupAthena>(Pickups);

                for (auto& Pickup : Pickups)
                    Pickup->K2_DestroyActor();

                Pickups.Free();
            }
            break;
        case 4:
            static auto PlaylistClass = UFortPlaylistAthena::StaticClass();

            if (ImGui::Button("Dump Items"))
            {
                std::stringstream ss;

                ss << "Generated by Asterx 24.20 (based on Erbium: https://github.com/plooshi/Erbium)\n";
                char version[6];

                sprintf_s(version, VersionInfo.FortniteVersion >= 5.00 || VersionInfo.FortniteVersion < 1.2 ? "%.2f" : "%.1f", VersionInfo.FortniteVersion);
                ss << "Fortnite version: " << version << "\n\n";

                auto RarityEnum = EFortRarity::StaticEnum();
                for (int i = 0; i < TUObjectArray::Num(); i++)
                {
                    auto Object = TUObjectArray::GetObjectByIndex(i);
                    if (!Object || !Object->Class || Object->IsDefaultObject() || !Object->IsA<UFortWorldItemDefinition>())
                        continue;
                    auto Item = (UFortWorldItemDefinition*)Object;

                    FString Name = UKismetTextLibrary::Conv_TextToString(Item->HasDisplayName() ? Item->DisplayName : Item->ItemName);

                    ss << "- " << UKismetSystemLibrary::GetPathName(Item).ToString() << "\n";
                    ss << "-     Name: " << (Name.GetData() ? Name.ToString() : "None") << "\n";

                    auto Names = *(TArray<TPair<FName, int64>>*)(__int64(RarityEnum) + 0x40);

                    for (int i = 0; i < Names.Num(); i++)
                    {
                        auto& Pair = Names[i];
                        auto& Name = Pair.Key();
                        auto& Value = Pair.Value();

                        if (Value == Item->Rarity)
                        {
                            auto str = Name.ToString();
                            auto colcolIdx = str.find_last_of("::");

                            auto RealName = colcolIdx == -1 ? str : str.substr(colcolIdx + 1);

                            ss << "-     Rarity: " << RealName << "\n";
                        }
                    }
                }

                std::ofstream of("DumpedItems.txt", std::ios::trunc);

                of << ss.str();
                of.close();
            }
            else if (PlaylistClass && ImGui::Button("Dump Playlists"))
            {
                std::stringstream ss;

                ss << "Generated by Asterx 24.20 (based on Erbium: https://github.com/plooshi/Erbium)\n";
                char version[6];

                sprintf_s(version, VersionInfo.FortniteVersion >= 5.00 || VersionInfo.FortniteVersion < 1.2 ? "%.2f" : "%.1f", VersionInfo.FortniteVersion);
                ss << "Fortnite version: " << version << "\n\n";

                auto RarityEnum = EFortRarity::StaticEnum();
                for (int i = 0; i < TUObjectArray::Num(); i++)
                {
                    auto Object = TUObjectArray::GetObjectByIndex(i);
                    if (!Object || !Object->Class || Object->IsDefaultObject() || !Object->IsA<UFortPlaylistAthena>())
                        continue;
                    auto Playlist = (UFortPlaylistAthena*)Object;

                    FString Name = UKismetTextLibrary::Conv_TextToString(Playlist->UIDisplayName);

                    ss << "- " << UKismetSystemLibrary::GetPathName(Playlist).ToString() << "\n";
                    ss << "-     Name: " << (Name.GetData() ? Name.ToString() : "None") << "\n";
                    if (Playlist->HasMaxPlayers())
                        ss << "-     Max players: " << std::to_string(Playlist->MaxPlayers) << "\n";
                    if (Playlist->HasMaxSquadSize())
                        ss << "-     Squad size: " << std::to_string(Playlist->MaxSquadSize) << "\n";
                }

                std::ofstream of("DumpedPlaylists.txt", std::ios::trunc);

                of << ss.str();
                of.close();
            }

            break;

        case 5:
            DrawStormSurgeTab(main_scale);
            break;
         }

        ImGui::End();

        ImGui::Render();
        const float clear_color_with_alpha[4] = { clear_color.x * clear_color.w, clear_color.y * clear_color.w, clear_color.z * clear_color.w, clear_color.w };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color_with_alpha);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        HRESULT hr = g_pSwapChain->Present(1, 0);
        g_SwapChainOccluded = (hr == DXGI_STATUS_OCCLUDED);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    g_pSwapChain->Release();
    g_pd3dDeviceContext->Release();
    g_pd3dDevice->Release();
    DestroyWindow(hWnd);
    UnregisterClass(wc.lpszClassName, wc.hInstance);
    TerminateProcess(GetCurrentProcess(), 0);
}
