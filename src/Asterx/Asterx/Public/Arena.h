#pragma once
#include "../../pch.h"

// Arena and tournament points, saved per player
class Arena
{
public:
    static void OnElimination(AActor* KillerController);
    static void OnPlayerEliminated(AActor* VictimController);
    static void OnPlayerLeft(AActor* Controller);
    static void OnVictory(uint8 Team);
    static void Tick();
    static void AskMode();
    static void ShowReady();
};
