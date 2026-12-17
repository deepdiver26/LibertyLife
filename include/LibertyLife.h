#pragma once

#include <windows.h>
#include <memory>
#include "Config.h"
#include "GhostPedestrian.h"
#include "Scheduler.h"
#include "AABBCorridor.h"
#include "BusTransit.h"
#include "CityEvents.h"
#include "FootpathDB.h"

// Current LibertyLife build version
constexpr const char* LIBERTYLIFE_VERSION = "v1.0.13";

// Verified GTA III v1.0 & v1.1 memory addresses (DK22Pac plugin-sdk)
namespace GTA3Engine {
    // CClock
    constexpr uintptr_t ADDR_GAME_HOURS_V10   = 0x0095CDA6;
    constexpr uintptr_t ADDR_GAME_MINUTES_V10 = 0x0095CDC8;
    constexpr uintptr_t ADDR_GAME_HOURS_V11   = 0x0095CF5F;
    constexpr uintptr_t ADDR_GAME_MINUTES_V11 = 0x0095CF80;

    // TheCamera (0x006FACF8) -> CPlaceable::m_matrix.pos (+0x34)
    constexpr uintptr_t ADDR_CAMERA_POS_X     = 0x006FAD2C;
    constexpr uintptr_t ADDR_CAMERA_POS_Y     = 0x006FAD30;
    constexpr uintptr_t ADDR_CAMERA_POS_Z     = 0x006FAD34;

    // CPopulation
    constexpr uintptr_t ADDR_PED_DENS_V10     = 0x005FA56C;
    constexpr uintptr_t ADDR_MAX_PEDS_V10     = 0x005FA574;
    constexpr uintptr_t ADDR_ADD_PED_V10      = 0x004F5280;
    constexpr uintptr_t ADDR_REMOVE_PED_V10   = 0x004F56F0;

    constexpr uintptr_t ADDR_PED_DENS_V11     = 0x005FA354;
    constexpr uintptr_t ADDR_MAX_PEDS_V11     = 0x005FA35C;
    constexpr uintptr_t ADDR_ADD_PED_V11      = 0x004F5330;
    constexpr uintptr_t ADDR_REMOVE_PED_V11   = 0x004F57A0;

    // CStreaming::ms_aInfoForModel pointer
    constexpr uintptr_t ADDR_STREAMING_INFO_PTR = 0x0040A4AD;

    // CPed::SetObjective(eObjective, CVector)
    constexpr uintptr_t ADDR_SET_OBJECTIVE_V10  = 0x004D8A90;
    constexpr uintptr_t ADDR_SET_OBJECTIVE_V11  = 0x004D8B30;
    constexpr int       OBJECTIVE_GOTO_AREA_ON_FOOT = 21;

    // CGame::Process, CPathFind::ThePaths, CWorld::ProcessLineOfSight
    constexpr uintptr_t ADDR_GAME_PROCESS_V10   = 0x0048C850;
    constexpr uintptr_t ADDR_GAME_PROCESS_V11   = 0x0048C950;
    constexpr uintptr_t ADDR_THE_PATHS_V10      = 0x008F6754;
    constexpr uintptr_t ADDR_THE_PATHS_V11      = 0x008F690C;
    constexpr uintptr_t ADDR_FIND_NODE_CLOSEST  = 0x0042CC30;
    constexpr uintptr_t ADDR_PROCESS_LOS_V10    = 0x004AF970;
    constexpr uintptr_t ADDR_PROCESS_LOS_V11    = 0x004AFA60;

    // CPed::SetEvasiveDive & CPools::ms_pPedPool
    constexpr uintptr_t ADDR_SET_EVASIVE_DIVE_V10 = 0x004D33A0;
    constexpr uintptr_t ADDR_SET_EVASIVE_DIVE_V11 = 0x004D3440;
    constexpr uintptr_t ADDR_SET_EVASIVE_STEP_V11 = 0x004D3870;
    constexpr uintptr_t ADDR_APPLY_MOVESPEED_V11  = 0x00495BD0;
    constexpr uintptr_t ADDR_MANAGE_POP_REMOVE_RET_V11 = 0x004F4426;
    constexpr uintptr_t ADDR_ADD_TO_POP_ADD_PED_RET_V11 = 0x004F521C;
    constexpr uintptr_t ADDR_PED_POOL_V10         = 0x008F2C60;
    constexpr uintptr_t ADDR_PED_POOL_V11         = 0x008F2D14;

    // CCarCtrl::PossiblyRemoveVehicle (v1.0 & v1.1)
    constexpr uintptr_t ADDR_POSSIBLY_REMOVE_VEH  = 0x00418430;
    constexpr float     PLAYER_VEH_PROTECT_DIST_SQ = 250.0f * 250.0f;

    // Physical 3D Bus/Coach transit (v1.1 verified)
    constexpr int32_t   MODEL_BUS                 = 121;
    constexpr int32_t   MODEL_COACH               = 127;
    constexpr uintptr_t ADDR_REQUEST_MODEL_V11    = 0x00407EA0; // CStreaming::RequestModel(int32_t, int32_t) __cdecl (95 callers)
    constexpr uintptr_t ADDR_MODEL_INFO_PTRS_V11  = 0x0083D408; // CModelInfo::ms_modelInfoPtrs[]
    constexpr uintptr_t ADDR_VEHICLE_POOL_V11     = 0x00880DD8;
    constexpr uintptr_t ADDR_CHOOSE_CAR_MODEL_V11 = 0x00417EC0;
    constexpr uintptr_t CVEH_STRIDE               = 0x5A8;
    constexpr uintptr_t CVEH_OFFSET_MODEL_INDEX   = 0x5C;

    // CHud::SetHelpMessage(wchar_t* message, bool quick)
    constexpr uintptr_t ADDR_SET_HELP_MSG_V10     = 0x005051E0;
    constexpr uintptr_t ADDR_SET_HELP_MSG_V11     = 0x005052C0;

    inline bool ShouldPreservePlayerVehicle(bool hasBeenOwnedByPlayer, bool isBeingCarJacked, float distSqToCam) {
        return (hasBeenOwnedByPlayer || isBeingCarJacked) && (distSqToCam <= PLAYER_VEH_PROTECT_DIST_SQ);
    }

    // Pure 360-degree retention radius (replaces GTA III's 2001 camera-cone despawn)
    // Cap retention at 80 occupied slots (leaving 40+ forward spawn slots inside the 140-slot ped pool!)
    constexpr float    PED_360_RADIUS        = 115.0f;
    constexpr uint32_t PED_360_RETENTION_CAP = 80;
    inline bool ShouldRetainPedIn360Radius(float dx, float dy, uint32_t occupiedSlots) {
        return (occupiedSlots < PED_360_RETENTION_CAP) && ((dx * dx + dy * dy) <= (PED_360_RADIUS * PED_360_RADIUS));
    }
}

class LibertyLifeCore {
public:
    static LibertyLifeCore& Instance();

    void SetConfig(const LibertyLifeConfig& config) { m_config = config; }
    bool Initialize(HMODULE hModule);
    void Shutdown();

    void OnEngineTick(float deltaSeconds);
    void ExecuteLotteryTick();

    // Live GTA III memory sync & street-load application
    void SyncLiveGameState();
    uint32_t GetCurrentTargetStreetLoad() const { return m_currentTargetStreetLoad; }
    const char* GetCurrentStreetName() const { return m_currentStreetName; }
    IslandID GetActiveIsland() const { return m_activeIsland; }

    GhostPedestrianPool& GetGhostPool() { return m_ghostPool; }
    TemporalScheduler& GetScheduler() { return m_scheduler; }
    SpatialDistrictManager& GetDistricts() { return m_districtManager; }
    BusTransitManager& GetBusTransit() { return m_busTransit; }
    CityEventsManager& GetCityEvents() { return m_cityEvents; }
    FootpathDB& GetFootpathDB() { return m_footpathDB; }
    const LibertyLifeConfig& GetConfig() const { return m_config; }

    bool IsInitialized() const { return m_initialized; }
    bool IsGameplayActive() const;

private:
    LibertyLifeCore();
    ~LibertyLifeCore();

    bool m_initialized = false;
    HMODULE m_hModule = nullptr;
    std::string m_baseDir;
    LibertyLifeConfig m_config;

    GhostPedestrianPool m_ghostPool;
    TemporalScheduler m_scheduler;
    SpatialDistrictManager m_districtManager;
    BusTransitManager m_busTransit;
    CityEventsManager m_cityEvents;
    FootpathDB m_footpathDB;

    uint32_t m_currentTargetStreetLoad = 35;
    const char* m_currentStreetName = "Liberty City";
    IslandID m_activeIsland = ISLAND_PORTLAND;
};
