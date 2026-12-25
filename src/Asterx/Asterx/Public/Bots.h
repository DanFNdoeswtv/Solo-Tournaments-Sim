#pragma once
#include "../../pch.h"
#include <vector>

enum class EBotDifficulty : uint8
{
    Easy,
    Normal,
    Hard,
    Insane,
    Num
};

// Player bots: spawning, bus, looting, building, editing and combat
class Bots
{
public:
    static void Tick();

    static AActor* SpawnBot(FVector Location);
    static const wchar_t* TestOdm(AActor* PlayerController);

    static void OnPickup(AActor* Controller, AActor* Pawn, struct FFortItemEntry* Entry);

    static void OnPlayerShot(AActor* PlayerController, const class UFortItemDefinition* Weapon, int32 Shots);

    static void OnPlayerBuild(AActor* PlayerController, AActor* Building);
    static void OnPlayerEdit(AActor* PlayerController, AActor* NewBuilding);

    static void NoteAttacker(AActor* VictimPawn, AActor* AttackerController);

    static void OnDamageDealt(class AFortPlayerStateAthena* Attacker, class AFortPlayerStateAthena* Victim, float Amount);

    static bool IsAlivePawn(AActor* Pawn);

    static void GetAlivePawns(std::vector<AActor*>& Pawns, bool bLandedOnly, bool bBosses = false);

    static void OnInteract(AActor* PlayerController, AActor* Actor);

    static void OnPlayerEliminated(AActor* KillerPawn);

    static void Log(const char* Format, ...);

    static bool IsBotController(const UObject* Controller);
    static int32 GetAliveBotCount();
    static int32 GetSpawnedBotCount();

    static void SetPassive(bool bPassive);
    static bool TogglePassive();
    static bool IsPassive();

    static void SetDifficulty(EBotDifficulty Difficulty);
    static EBotDifficulty GetDifficulty();
    static const wchar_t* GetDifficultyName(EBotDifficulty Difficulty);

    static void AddTeamKill(AActor* KillerPlayerState);

    static int32 GetTotalPlayersLeft();
};
