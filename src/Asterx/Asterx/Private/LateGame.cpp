#include "pch.h"
#include "../Public/LateGame.h"
#include "../Public/Bots.h"
#include "../../FortniteGame/Public/FortInventory.h"
#include "../Public/Utils.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
struct FOGGunEntry
{
    const wchar_t* Name;
    EOGGunCategory Category;
};

// 24.20 ranged item definitions named by the supplied OG item list. Mythic-only
// entries are omitted; the runtime item rarity decides the roll bucket.
constexpr FOGGunEntry OGGunEntries[] = {
        { L"WID_Assault_Auto_Athena_C_Ore_T02", EOGGunCategory::Assault },
        { L"WID_Assault_AutoHigh_Athena_C_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Heavy_Athena_C_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Infantry_Athena_C", EOGGunCategory::Assault },
        { L"WID_Assault_SemiAuto_Athena_C_Ore_T02", EOGGunCategory::Assault },
        { L"WID_Assault_Auto_Athena_UC_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_AutoHigh_Athena_UC_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Heavy_Athena_UC_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Infantry_Athena_UC", EOGGunCategory::Assault },
        { L"WID_Assault_SemiAuto_Athena_UC_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Auto_Athena_R_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_AutoHigh_Athena_R_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Heavy_Athena_R_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Infantry_Athena_R", EOGGunCategory::Assault },
        { L"WID_Assault_LMG_Athena_R_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_SemiAuto_Athena_R_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Suppressed_Athena_R_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Auto_Athena_VR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_AutoHigh_Athena_VR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Heavy_Athena_VR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Infantry_Athena_VR", EOGGunCategory::Assault },
        { L"WID_Assault_LMG_Athena_VR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_SemiAuto_Athena_VR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Suppressed_Athena_VR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Auto_Athena_SR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_AutoHigh_Athena_SR_GoldWrap", EOGGunCategory::Assault },
        { L"WID_Assault_AutoHigh_Athena_SR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Heavy_Athena_SR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Infantry_Athena_SR", EOGGunCategory::Assault },
        { L"WID_Assault_LMG_Athena_SR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_SemiAuto_Athena_SR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Assault_Suppressed_Athena_SR_Ore_T03", EOGGunCategory::Assault },
        { L"WID_Shotgun_Charge_Athena_C_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Combat_Athena_C_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Heavy_Athena_C", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_SemiAuto_Athena_UC_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Standard_Athena_Common", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Charge_Athena_UC_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Combat_Athena_UC_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Heavy_Athena_UC", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_SemiAuto_Athena_R_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Standard_Athena_C_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Charge_Athena_R_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Combat_Athena_R_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Heavy_Athena_R", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_SemiAuto_Athena_VR_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Standard_Athena_UC_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Charge_Athena_VR_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Combat_Athena_VR_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Heavy_Athena_VR", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_HighSemiAuto_Athena_VR_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_SlugFire_Athena_VR", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Standard_Athena_VR_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Charge_Athena_SR_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Combat_Athena_SR_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Heavy_Athena_SR", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_HighSemiAuto_Athena_SR_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_SlugFire_Athena_SR", EOGGunCategory::Shotgun },
        { L"WID_Shotgun_Standard_Athena_SR_Ore_T03", EOGGunCategory::Shotgun },
        { L"WID_Pistol_AutoHeavyPDW_Athena_C_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_AutoHeavySuppressed_Athena_C_Ore_T02", EOGGunCategory::SMG },
        { L"WID_Pistol_AutoHeavyPDW_Athena_UC_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_AutoHeavySuppressed_Athena_UC_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_Scavenger_Athena_UC_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_AutoHeavyPDW_Athena_R_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_AutoHeavySuppressed_Athena_R_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_Scavenger_Athena_R_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_AutoHeavyPDW_Athena_VR_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_AutoHeavySuppressed_Athena_VR_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_Scavenger_Athena_VR_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_AutoHeavyPDW_Athena_SR_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_AutoHeavySuppressed_Athena_SR_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Pistol_Scavenger_Athena_SR_Ore_T03", EOGGunCategory::SMG },
        { L"WID_Sniper_BoltAction_Scope_Athena_C_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_BoltAction_Scope_Athena_UC_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_NoScope_Athena_UC_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_Standard_Scope_Athena_VR_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_BoltAction_Scope_Athena_R_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_Heavy_Athena_R_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_NoScope_Athena_R_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_Standard_Scope_Athena_SR_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_Suppressed_Scope_Athena_R_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_BoltAction_Scope_Athena_VR_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_Heavy_Athena_VR_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_NoScope_Athena_VR_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_Standard_Scope_Athena_VeryRare_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_Suppressed_Scope_Athena_VR_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_BoltAction_Scope_Athena_SR_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_Heavy_Athena_SR_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_NoScope_Athena_SR_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_Standard_Scope_Athena_SuperRare_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Sniper_Suppressed_Scope_Athena_SR_Ore_T03", EOGGunCategory::Sniper },
        { L"WID_Pistol_Flintlock_Athena_C", EOGGunCategory::Pistol },
        { L"WID_Pistol_SemiAuto_Athena_C_Ore_T02", EOGGunCategory::Pistol },
        { L"WID_Pistol_Flintlock_Athena_UC", EOGGunCategory::Pistol },
        { L"WID_Pistol_SemiAuto_Athena_UC_Ore_T03", EOGGunCategory::Pistol },
        { L"WID_Pistol_HandCannon_Athena_R_Ore_T03", EOGGunCategory::Pistol },
        { L"WID_Pistol_SemiAuto_Athena_R_Ore_T03", EOGGunCategory::Pistol },
        { L"WID_Pistol_SemiAuto_Athena_VR_Ore_T03", EOGGunCategory::Pistol },
        { L"WID_Pistol_HandCannon_Athena_VR_Ore_T03", EOGGunCategory::Pistol },
        { L"WID_Pistol_SemiAuto_Athena_SR_Ore_T03", EOGGunCategory::Pistol },
        { L"WID_Pistol_Standard_Athena_VR", EOGGunCategory::Pistol },
        { L"WID_Pistol_HandCannon_Athena_SR_Ore_T03", EOGGunCategory::Pistol },
        { L"WID_Pistol_Standard_Athena_SR", EOGGunCategory::Pistol },
        { L"WID_Launcher_Rocket_Athena_C_Ore_T03", EOGGunCategory::Launcher },
        { L"WID_Launcher_Rocket_Athena_UC_Ore_T03", EOGGunCategory::Launcher },
        { L"WID_Launcher_Grenade_Athena_R_Ore_T03", EOGGunCategory::Launcher },
        { L"WID_Launcher_Rocket_Athena_R_Ore_T03", EOGGunCategory::Launcher },
        { L"WID_Launcher_Grenade_Athena_VR_Ore_T03", EOGGunCategory::Launcher },
        { L"WID_Launcher_Rocket_Athena_VR_Ore_T03", EOGGunCategory::Launcher },
        { L"WID_Launcher_Grenade_Athena_SR_Ore_T03", EOGGunCategory::Launcher },
        { L"WID_Launcher_Rocket_Athena_SR_Ore_T03", EOGGunCategory::Launcher },
};
} // namespace

FLateGameItem LateGame::GetShotgun()
{
    static UEAllocatedVector<FLateGameItem> Shotguns{};

    if (Shotguns.size() == 0)
    {
        if (VersionInfo.FortniteVersion < 6.31)
        {
            Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_UC_Ore_T03.WID_Shotgun_Standard_Athena_UC_Ore_T03")));
            Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_C_Ore_T03.WID_Shotgun_Standard_Athena_C_Ore_T03")));
        }
        else if (VersionInfo.FortniteVersion >= 19.00 && VersionInfo.FortniteVersion <= 22.40)
        {
            if (VersionInfo.FortniteVersion >= 21.30)
            {
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/DaisyWeaponGameplay/Items/Weapons/Shotguns/OverLoadShotgun/WID_Shotgun_OverLoad_Athena_SR.WID_Shotgun_OverLoad_Athena_SR")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/DaisyWeaponGameplay/Items/Weapons/Shotguns/OverLoadShotgun/WID_Shotgun_OverLoad_Athena_VR.WID_Shotgun_OverLoad_Athena_VR")));
            }
            if (VersionInfo.FortniteVersion <= 22)
            {
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/FlipperGameplay/Items/Weapons/BurstShotgun/WID_Shotgun_CoreBurst_Athena_SR.WID_Shotgun_CoreBurst_Athena_SR")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/FlipperGameplay/Items/Weapons/BurstShotgun/WID_Shotgun_CoreBurst_Athena_VR.WID_Shotgun_CoreBurst_Athena_VR")));
            }
            // Shotguns.push_back(FLateGameItem(1,
            // FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_VR_Ore_T03.WID_Shotgun_Standard_Athena_VR_Ore_T03")));
            // Shotguns.push_back(FLateGameItem(1,
            // FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_SR_Ore_T03.WID_Shotgun_Standard_Athena_SR_Ore_T03")));
        }
        else if (VersionInfo.FortniteVersion > 22.40 && VersionInfo.FortniteVersion <= 26.30)
        {
            if (VersionInfo.FortniteVersion < 24)
            {
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/MusterCoreWeapons/Items/Weapons/MusterPumpShotgun/WID_Shotgun_MusterPump_Athena_UC.WID_Shotgun_MusterPump_Athena_UC")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/MusterCoreWeapons/Items/Weapons/MusterPumpShotgun/WID_Shotgun_MusterPump_Athena_VR.WID_Shotgun_MusterPump_Athena_VR")));
            }
            else if (VersionInfo.FortniteVersion >= 25.11)
            {
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/ChronoWeaponGameplay/Items/ChronoShotgun/WID_Shotgun_Chrono_Athena_SR.WID_Shotgun_Chrono_Athena_SR")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/ChronoWeaponGameplay/Items/ChronoShotgun/WID_Shotgun_Chrono_Athena_VR.WID_Shotgun_Chrono_Athena_VR")));
            }

            if (VersionInfo.FortniteVersion >= 24 && VersionInfo.FortniteVersion < 26.00)
            {
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/RadicalWeaponsGameplay/Weapons/RadicalShotgunPump/WID_Shotgun_RadicalPump_Athena_SR.WID_Shotgun_RadicalPump_Athena_SR")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/RadicalWeaponsGameplay/Weapons/RadicalShotgunPump/WID_Shotgun_RadicalPump_Athena_VR.WID_Shotgun_RadicalPump_Athena_VR")));

                // Classic OG-list shotguns so the fallback pool is not just the event reskin.
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_SR_Ore_T03.WID_Shotgun_Standard_Athena_SR_Ore_T03")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_VR_Ore_T03.WID_Shotgun_Standard_Athena_VR_Ore_T03")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Combat_Athena_SR_Ore_T03.WID_Shotgun_Combat_Athena_SR_Ore_T03")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Combat_Athena_VR_Ore_T03.WID_Shotgun_Combat_Athena_VR_Ore_T03")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_HighSemiAuto_Athena_SR_Ore_T03.WID_Shotgun_HighSemiAuto_Athena_SR_Ore_T03")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_HighSemiAuto_Athena_VR_Ore_T03.WID_Shotgun_HighSemiAuto_Athena_VR_Ore_T03")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Charge_Athena_SR_Ore_T03.WID_Shotgun_Charge_Athena_SR_Ore_T03")));
                Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Heavy_Athena_SR.WID_Shotgun_Heavy_Athena_SR")));
            }

            if (VersionInfo.FortniteVersion >= 23.40)
                if (auto Breach = FindObject<UFortItemDefinition>(L"/MusterCoreWeapons/Items/Weapons/Exotics/WID_Shotgun_Breach_Athena_X.WID_Shotgun_Breach_Athena_X"))
                    Shotguns.push_back(FLateGameItem(1, Breach));

            // Shotguns.push_back(FLateGameItem(1,
            // FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_SR_Ore_T03.WID_Shotgun_Standard_Athena_VR_Ore_T03")));
            // Shotguns.push_back(FLateGameItem(1,
            // FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_VR_Ore_T03.WID_Shotgun_Standard_Athena_SR_Ore_T03")));
        }
        else if (VersionInfo.FortniteVersion >= 28.00)
        {
            Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/PaprikaCoreWeapons/Items/Weapons/PaprikaShotgun_Pump/WID_Shotgun_Pump_Paprika_Athena_SR.WID_Shotgun_Pump_Paprika_Athena_SR")));
            Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/PaprikaCoreWeapons/Items/Weapons/PaprikaShotgun_Pump/WID_Shotgun_Pump_Paprika_Athena_VR.WID_Shotgun_Pump_Paprika_Athena_VR")));

            // Shotguns.push_back(FLateGameItem(1,
            // FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_SR_Ore_T03.WID_Shotgun_Standard_Athena_VR_Ore_T03")));
            // Shotguns.push_back(FLateGameItem(1,
            // FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_VR_Ore_T03.WID_Shotgun_Standard_Athena_SR_Ore_T03")));
        }
        else
        {
            Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_SR_Ore_T03.WID_Shotgun_Standard_Athena_SR_Ore_T03")));
            Shotguns.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Shotgun_Standard_Athena_VR_Ore_T03.WID_Shotgun_Standard_Athena_VR_Ore_T03")));
        }
    }

    return Shotguns[rand() % Shotguns.size()];
}

FLateGameItem LateGame::GetAssaultRifle()
{
    static UEAllocatedVector<FLateGameItem> AssaultRifles{};

    if (AssaultRifles.size() == 0)
    {
        if (VersionInfo.FortniteVersion > 22.40 && VersionInfo.FortniteVersion <= 26.30)
        {
            if (VersionInfo.FortniteVersion < 25.00)
            {
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/MusterCoreWeapons/Items/Weapons/MusterScopedAR/WID_Assault_MusterScoped_Athena_SR.WID_Assault_MusterScoped_Athena_SR")));
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/MusterCoreWeapons/Items/Weapons/MusterScopedAR/WID_Assault_MusterScoped_Athena_VR.WID_Assault_MusterScoped_Athena_VR")));
            }
            else if (VersionInfo.FortniteVersion >= 26.00)
            {
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/HopscotchWeaponsGameplay/Items/FlipmagAR/WID_Assault_FlipMag_Athena_SR.WID_Assault_FlipMag_Athena_SR")));
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/HopscotchWeaponsGameplay/Items/FlipmagAR/WID_Assault_FlipMag_Athena_VR.WID_Assault_FlipMag_Athena_VR")));
            }
            else if (VersionInfo.FortniteVersion >= 25.00)
            {
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/ChronoWeaponGameplay/Items/PanRifle/WID_Assault_Chrono_Pan_Rifle_Athena_SR.WID_Assault_Chrono_Pan_Rifle_Athena_SR")));
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/ChronoWeaponGameplay/Items/PanRifle/WID_Assault_Chrono_Pan_Rifle_Athena_VR.WID_Assault_Chrono_Pan_Rifle_Athena_VR")));
            }

            AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_AutoHigh_Athena_SR_Ore_T03.WID_Assault_AutoHigh_Athena_SR_Ore_T03")));
            AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_AutoHigh_Athena_VR_Ore_T03.WID_Assault_AutoHigh_Athena_VR_Ore_T03")));

            if (VersionInfo.FortniteVersion >= 24.00 && VersionInfo.FortniteVersion < 25.00)
            {
                // Extra verified 24.20 guns from the attached OG Fortnite item list.
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_Auto_Athena_SR_Ore_T03.WID_Assault_Auto_Athena_SR_Ore_T03")));
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_Auto_Athena_VR_Ore_T03.WID_Assault_Auto_Athena_VR_Ore_T03")));
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_SemiAuto_Athena_SR_Ore_T03.WID_Assault_SemiAuto_Athena_SR_Ore_T03")));
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_Suppressed_Athena_SR_Ore_T03.WID_Assault_Suppressed_Athena_SR_Ore_T03")));
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_Infantry_Athena_SR.WID_Assault_Infantry_Athena_SR")));
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_Heavy_Athena_SR_Ore_T03.WID_Assault_Heavy_Athena_SR_Ore_T03")));
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_LMG_Athena_SR_Ore_T03.WID_Assault_LMG_Athena_SR_Ore_T03")));
            }
        }
        else if (VersionInfo.FortniteVersion >= 19.00 && VersionInfo.FortniteVersion <= 22.40)
        {
            if (VersionInfo.FortniteVersion < 21 && VersionInfo.FortniteVersion != 20.00)
            {
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/FlipperGameplay/Items/Weapons/RedDotAR/WID_Assault_RedDotAR_Athena_SR.WID_Assault_RedDotAR_Athena_SR")));
                AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/FlipperGameplay/Items/Weapons/RedDotAR/WID_Assault_RedDotAR_Athena_VR.WID_Assault_RedDotAR_Athena_VR")));
            }

            AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/FlipperGameplay/Items/Weapons/CoreAR/WID_Assault_CoreAR_Athena_SR.WID_Assault_CoreAR_Athena_SR")));
            AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/FlipperGameplay/Items/Weapons/CoreAR/WID_Assault_CoreAR_Athena_VR.WID_Assault_CoreAR_Athena_VR")));
        }
        else
        {
            AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_AutoHigh_Athena_SR_Ore_T03.WID_Assault_AutoHigh_Athena_SR_Ore_T03")));
            AssaultRifles.push_back(FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Assault_AutoHigh_Athena_VR_Ore_T03.WID_Assault_AutoHigh_Athena_VR_Ore_T03")));
        }
    }

    return AssaultRifles[rand() % AssaultRifles.size()];
}

FLateGameItem LateGame::GetUtility()
{
    static UEAllocatedVector<FLateGameItem> Utilities{
        FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Sniper_BoltAction_Scope_Athena_SR_Ore_T03.WID_Sniper_BoltAction_Scope_Athena_SR_Ore_T03")), // bolt
        FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Pistol_Scavenger_Athena_VR_Ore_T03.WID_Pistol_Scavenger_Athena_VR_Ore_T03")),     // tac smg
        FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Pistol_AutoHeavyPDW_Athena_SR_Ore_T03.WID_Pistol_AutoHeavyPDW_Athena_SR_Ore_T03")), // submachine gun
        FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Pistol_AutoHeavySuppressed_Athena_SR_Ore_T03.WID_Pistol_AutoHeavySuppressed_Athena_SR_Ore_T03")), // suppressed smg
        FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Sniper_NoScope_Athena_SR_Ore_T03.WID_Sniper_NoScope_Athena_SR_Ore_T03")),          // hunting rifle
        FLateGameItem(1, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Weapons/WID_Sniper_Suppressed_Scope_Athena_SR_Ore_T03.WID_Sniper_Suppressed_Scope_Athena_SR_Ore_T03")) // suppressed sniper
    };

    static bool bAdded = false;
    if (!bAdded)
    {
        bAdded = true;

        if (VersionInfo.FortniteVersion >= 24.20 && VersionInfo.FortniteVersion < 25)
        {
            auto ODMGear = FLateGameItem(3, FindObject<UFortWeaponRangedItemDefinition>(L"/DryBox/Items/NyxGlass/AGID_NyxGlass.AGID_NyxGlass"));
            if (ODMGear.Item)
                Utilities.push_back(ODMGear);
        }
    }

    return Utilities[rand() % Utilities.size()];
}

const UFortItemDefinition* LateGame::GetOGGun(EOGGunCategory Category, uint8 Rarity)
{
    if ((uint8)Category >= (uint8)EOGGunCategory::Count || Rarity > 4 || !(VersionInfo.FortniteVersion >= 24.00 && VersionInfo.FortniteVersion < 25.00))
        return nullptr;

    constexpr size_t EntryCount = sizeof(OGGunEntries) / sizeof(OGGunEntries[0]);
    static const UFortItemDefinition* Resolved[EntryCount]{};
    static bool bPrepared = false;

    if (!bPrepared)
    {
        bPrepared = true;

        FName EntryNames[EntryCount]{};
        std::unordered_map<int32, int32> ByIndex;
        ByIndex.reserve(EntryCount * 2);
        for (size_t i = 0; i < EntryCount; i++)
        {
            EntryNames[i] = FName(OGGunEntries[i].Name);
            if (EntryNames[i].ComparisonIndex > 0)
                ByIndex[EntryNames[i].ComparisonIndex] = (int32)i;
        }

        // First collect copies the running game already has resident; loot calls
        // happen after the match starts, so most weapon definitions are loaded.
        const UClass* RangedClass = FindClass("FortWeaponRangedItemDefinition");
        int32 Loaded = 0;
        if (RangedClass)
        {
            const int32 Num = TUObjectArray::Num();
            for (int32 ObjectIndex = 0; ObjectIndex < Num; ObjectIndex++)
            {
                const UObject* Object = TUObjectArray::GetObjectByIndex(ObjectIndex);
                if (!Object || Object->Class != RangedClass)
                    continue;
                auto Found = ByIndex.find(Object->Name.ComparisonIndex);
                if (Found == ByIndex.end() || Resolved[Found->second])
                    continue;
                Resolved[Found->second] = (const UFortItemDefinition*)Object;
                Loaded++;
            }
        }

        // Anything not resident is requested by its canonical 24.20 asset path once.
        for (size_t i = 0; i < EntryCount; i++)
        {
            if (Resolved[i])
                continue;
            std::wstring Path = std::wstring(L"/Game/Athena/Items/Weapons/") + OGGunEntries[i].Name + L"." + OGGunEntries[i].Name;
            Resolved[i] = FindObject<UFortItemDefinition>(Path.c_str());
            if (Resolved[i])
                Loaded++;
        }

        Bots::Log("[Loot] OG gun table: %d of %d definitions loaded\n", Loaded, (int32)EntryCount);
    }

    const UFortItemDefinition* Choices[EntryCount];
    int32 ChoiceCount = 0;
    for (size_t i = 0; i < EntryCount; i++)
    {
        const auto* Definition = Resolved[i];
        if (Definition && OGGunEntries[i].Category == Category && Definition->Rarity == Rarity)
            Choices[ChoiceCount++] = Definition;
    }

    if (ChoiceCount == 0)
        return nullptr;
    return Choices[rand() % ChoiceCount];
}

FLateGameItem LateGame::GetHeal()
{
    static UEAllocatedVector<FLateGameItem> Heals{
        FLateGameItem(3, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Consumables/Shields/Athena_Shields.Athena_Shields")),            // big pots
        FLateGameItem(6, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Consumables/ShieldSmall/Athena_ShieldSmall.Athena_ShieldSmall")) // minis
    };

    static bool bAdded = false;
    if (!bAdded)
    {
        bAdded = true;

        auto ChugSplash = FLateGameItem(6, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Consumables/ChillBronco/Athena_ChillBronco.Athena_ChillBronco"));
        auto SlurpJuice = FLateGameItem(2, FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Consumables/PurpleStuff/Athena_PurpleStuff.Athena_PurpleStuff"));

        if (ChugSplash.Item)
            Heals.push_back(ChugSplash);

        if (SlurpJuice.Item)
            Heals.push_back(SlurpJuice);

        if (VersionInfo.FortniteVersion >= 19 && VersionInfo.FortniteVersion < 27)
        {
            auto MedMist = FLateGameItem(2, FindObject<UFortItemDefinition>(L"/FlipperGameplay/Items/HealSpray/WID_Athena_HealSpray.WID_Athena_HealSpray"));

            Heals.push_back(MedMist);
        }
    }

    return Heals[rand() % Heals.size()];
}

const UFortItemDefinition* LateGame::GetAmmo(EAmmoType AmmoType)
{
    static UEAllocatedVector<const UFortItemDefinition*> Ammos{ FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Ammo/AthenaAmmoDataBulletsLight.AthenaAmmoDataBulletsLight"),
                                                                FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Ammo/AthenaAmmoDataShells.AthenaAmmoDataShells"),
                                                                FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Ammo/AthenaAmmoDataBulletsMedium.AthenaAmmoDataBulletsMedium"),
                                                                FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Ammo/AmmoDataRockets.AmmoDataRockets"),
                                                                FindObject<UFortItemDefinition>(L"/Game/Athena/Items/Ammo/AthenaAmmoDataBulletsHeavy.AthenaAmmoDataBulletsHeavy") };

    return Ammos[(uint8)AmmoType];
}

const UFortItemDefinition* LateGame::GetResource(EFortResourceType ResourceType)
{
    static UEAllocatedVector<const UFortItemDefinition*> Resources{ FindObject<UFortItemDefinition>(L"/Game/Items/ResourcePickups/WoodItemData.WoodItemData"),
                                                                    FindObject<UFortItemDefinition>(L"/Game/Items/ResourcePickups/StoneItemData.StoneItemData"),
                                                                    FindObject<UFortItemDefinition>(L"/Game/Items/ResourcePickups/MetalItemData.MetalItemData") };

    return Resources[(uint8)ResourceType];
}
