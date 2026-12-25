#pragma once
#include "../../pch.h"

// Arena HUD, bounty card and weapon charges
class ClientOverlay
{
public:
    static bool Install();
    static void Prepare();
    // Live Solo Cash Cup total fetched from the backend (CashCup/points.json), applied to the HUD counter.
    static void SetSyncedTotal(int32 Value);
};

void ClientLog(const char* Text);
