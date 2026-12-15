#pragma once

#include <windows.h>
#include <memory>
#include "Config.h"
#include "GhostPedestrian.h"
#include "Scheduler.h"
#include "AABBCorridor.h"

// Forward GTA III memory structures and offsets (v1.0 US baseline)
namespace GTA3Engine {
    // Standard GTA III v1.0 memory addresses
    constexpr uintptr_t ADDR_GAME_MINUTES    = 0x008F2C60; // In-game minute byte
    constexpr uintptr_t ADDR_GAME_HOURS      = 0x008F2C61; // In-game hour byte
    constexpr uintptr_t ADDR_CAMERA_POS_X    = 0x006FAC08; // Frustum Camera X
    constexpr uintptr_t ADDR_CAMERA_POS_Y    = 0x006FAC0C; // Frustum Camera Y
    constexpr uintptr_t ADDR_CAMERA_POS_Z    = 0x006FAC10; // Frustum Camera Z
    constexpr uintptr_t ADDR_PED_POOL_PTR    = 0x008F2C68; // CPool<CPed>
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
    const LibertyLifeConfig& GetConfig() const { return m_config; }

    bool IsInitialized() const { return m_initialized; }

private:
    LibertyLifeCore();
    ~LibertyLifeCore();

    bool m_initialized = false;
    HMODULE m_hModule = nullptr;
    LibertyLifeConfig m_config;

    GhostPedestrianPool m_ghostPool;
    TemporalScheduler m_scheduler;
    SpatialDistrictManager m_districtManager;

    uint32_t m_currentTargetStreetLoad = 35;
    const char* m_currentStreetName = "Liberty City";
    IslandID m_activeIsland = ISLAND_PORTLAND;
};
