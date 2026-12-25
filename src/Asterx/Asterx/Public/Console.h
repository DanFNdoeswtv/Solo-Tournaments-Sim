#pragma once
#include <Windows.h>
#include <cstdio>

// Server console: mode selection, and no freeze when someone clicks in the window
namespace Console
{
    // Create or attach a real console window and make sure it is visible. Used
    // by the GUI build so the Asterx window and a dedicated gameserver log
    // console can run side by side in two separate windows.
    inline HWND EnsureLogWindow(const wchar_t* Title)
    {
        HWND Window = GetConsoleWindow();
        if (!Window)
        {
            if (!AllocConsole())
                return nullptr;
            Window = GetConsoleWindow();
        }
        if (!Window)
            return nullptr;

        SetConsoleOutputCP(CP_UTF8);
        SetConsoleTitleW(Title ? Title : L"Asterx 24.20 - Gameserver Log");
        ShowWindow(Window, SW_SHOWNORMAL);
        return Window;
    }

    // Keep the gameserver log title distinct from the Asterx GUI title while
    // still carrying the live server state (Setting up / Joinable / Match started).
    inline void SetTitle(const char* Status)
    {
        char Buffer[160];
        snprintf(Buffer, sizeof(Buffer), "Gameserver Log | %s", Status ? Status : "Asterx 24.20");
        SetConsoleTitleA(Buffer);
    }

    // Dock the gameserver log console beside the Asterx window so both stay
    // readable on the same monitor without overlapping. Never steals focus.
    inline void PlaceLogWindowBeside(HWND Anchor, int Width = 760, int Height = 560)
    {
        HWND Window = GetConsoleWindow();
        if (!Window || !Anchor || Window == Anchor || !IsWindow(Window) || !IsWindow(Anchor))
            return;

        RECT AnchorRect{};
        if (!GetWindowRect(Anchor, &AnchorRect))
            return;

        int X = AnchorRect.right + 16;
        int Y = AnchorRect.top;

        MONITORINFO Info{};
        Info.cbSize = sizeof(Info);
        HMONITOR Monitor = MonitorFromWindow(Anchor, MONITOR_DEFAULTTONEAREST);
        if (Monitor && GetMonitorInfoW(Monitor, &Info))
        {
            const RECT& Work = Info.rcWork;
            if (X + Width > Work.right)
            {
                const int LeftSide = AnchorRect.left - Width - 16;
                X = LeftSide >= Work.left ? LeftSide : Work.left;
            }
            if (Y + Height > Work.bottom)
                Y = Work.bottom - Height >= Work.top ? Work.bottom - Height : Work.top;
            if (Y < Work.top)
                Y = Work.top;
        }

        SetWindowPos(Window, HWND_TOP, X, Y, Width, Height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    inline DWORD WINAPI KeepRunning(LPVOID)
    {
        while (true)
        {
            auto Input = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (Input != INVALID_HANDLE_VALUE)
            {
                DWORD Mode = 0;
                if (GetConsoleMode(Input, &Mode) && (Mode & (ENABLE_QUICK_EDIT_MODE | ENABLE_MOUSE_INPUT | ENABLE_INSERT_MODE)))
                    SetConsoleMode(Input, (Mode & ~(ENABLE_QUICK_EDIT_MODE | ENABLE_MOUSE_INPUT | ENABLE_INSERT_MODE)) | ENABLE_EXTENDED_FLAGS);
                CloseHandle(Input);
            }
            Sleep(1000);
        }
    }

    inline HANDLE Page = INVALID_HANDLE_VALUE;

    inline void OpenPage()
    {
        Page = CreateConsoleScreenBuffer(GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CONSOLE_TEXTMODE_BUFFER, nullptr);
        if (Page != INVALID_HANDLE_VALUE && !SetConsoleActiveScreenBuffer(Page))
        {
            CloseHandle(Page);
            Page = INVALID_HANDLE_VALUE;
        }
        if (Page == INVALID_HANDLE_VALUE)
            Page = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        CONSOLE_CURSOR_INFO Cursor{ 25, FALSE };
        SetConsoleCursorInfo(Page, &Cursor);
    }

    inline void Show(const wchar_t* Text)
    {
        CONSOLE_SCREEN_BUFFER_INFO Info{};
        if (Page == INVALID_HANDLE_VALUE || !GetConsoleScreenBufferInfo(Page, &Info))
            return;
        DWORD Done = 0;
        FillConsoleOutputCharacterW(Page, L' ', (DWORD)Info.dwSize.X * Info.dwSize.Y, COORD{ 0, 0 }, &Done);
        SetConsoleCursorPosition(Page, COORD{ 0, 0 });
        WriteConsoleW(Page, Text, (DWORD)wcslen(Text), &Done, nullptr);
    }

    inline wchar_t AskKey(const wchar_t* Keys, int Seconds)
    {
        auto Input = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (Input == INVALID_HANDLE_VALUE)
            return 0;
        FlushConsoleInputBuffer(Input);
        wchar_t Pressed = 0;
        auto End = GetTickCount64() + Seconds * 1000ull;
        while (!Pressed && GetTickCount64() < End)
        {
            if (WaitForSingleObject(Input, 250) != WAIT_OBJECT_0)
                continue;
            INPUT_RECORD Record{};
            DWORD Read = 0;
            if (!ReadConsoleInputW(Input, &Record, 1, &Read))
                break;
            if (!Read || Record.EventType != KEY_EVENT || !Record.Event.KeyEvent.bKeyDown)
                continue;
            auto& Key = Record.Event.KeyEvent;
            for (auto Wanted = Keys; *Wanted && !Pressed; Wanted++)
                if (Key.uChar.UnicodeChar == *Wanted || Key.wVirtualKeyCode == *Wanted || Key.wVirtualKeyCode == *Wanted - L'0' + VK_NUMPAD0)
                    Pressed = *Wanted;
        }
        CloseHandle(Input);
        return Pressed;
    }

    inline void NeverFreeze()
    {
        if (auto Thread = CreateThread(nullptr, 0, KeepRunning, nullptr, 0, nullptr))
            CloseHandle(Thread);
    }
}
