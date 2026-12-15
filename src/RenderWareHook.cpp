#include "../include/LibertyLife.h"
#include "../include/TelemetryHUD.h"
#include <windows.h>
#include <vector>
#include <fstream>
#include <cstring>

namespace {
    // Safe SEH-guarded memory read so mismatched .exe versions never crash the host process
    template <typename T>
    bool SafeReadMemory(uintptr_t address, T& outValue) {
        __try {
            outValue = *reinterpret_cast<const volatile T*>(address);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    template <typename T>
    bool SafeWriteMemory(uintptr_t address, T value) {
        DWORD oldProtect = 0;
        if (!VirtualProtect(reinterpret_cast<LPVOID>(address), sizeof(T), PAGE_EXECUTE_READWRITE, &oldProtect)) {
            return false;
        }
        __try {
            *reinterpret_cast<volatile T*>(address) = value;
            VirtualProtect(reinterpret_cast<LPVOID>(address), sizeof(T), oldProtect, &oldProtect);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            VirtualProtect(reinterpret_cast<LPVOID>(address), sizeof(T), oldProtect, &oldProtect);
            return false;
        }
    }

    // GTA III v1.0 & v1.1 CPopulation::MaxNumberOfPedsInUse & PedDensityMultiplier addresses
    constexpr uintptr_t ADDR_MAX_PEDS_V10 = 0x005F6008;
    constexpr uintptr_t ADDR_MAX_PEDS_V11 = 0x005F5ED8;
    constexpr uintptr_t ADDR_PED_DENS_V10 = 0x005F601C;
    constexpr uintptr_t ADDR_PED_DENS_V11 = 0x005F5EEC;
    constexpr uintptr_t ADDR_REMOVE_PED_V10 = 0x004F4FB0;
    constexpr uintptr_t ADDR_REMOVE_PED_V11 = 0x004F50B0;

    uintptr_t g_resolvedMaxPedsAddr = 0;
    uintptr_t g_resolvedPedDensAddr = 0;

    using RemovePedFn = void(__cdecl*)(void* pPed);
    RemovePedFn g_origRemovePed = nullptr;
    BYTE g_trampoline[16] = {};
    bool g_removePedHooked = false;

    void __cdecl Hooked_RemovePed(void* pPed) {
        if (pPed) {
            // CEntity -> CPlaceable::m_matrix.pos (offset 0x34 in GTA III)
            float x = 0.0f, y = 0.0f;
            uintptr_t base = reinterpret_cast<uintptr_t>(pPed);
            if (SafeReadMemory(base + 0x34, x) && SafeReadMemory(base + 0x38, y)) {
                if (x >= -2048.0f && x <= 2048.0f && y >= -2048.0f && y <= 2048.0f) {
                    auto& core = LibertyLifeCore::Instance();
                    core.GetGhostPool().DespawnAndStore(
                        x, y,
                        ARCHETYPE_CIVILIAN_MALE,
                        static_cast<uint8_t>(core.GetScheduler().GetCurrentPhase()),
                        101
                    );
                }
            }
        }
        if (g_origRemovePed) {
            g_origRemovePed(pPed);
        }
    }

    void InstallRemovePedHook() {
        if (g_removePedHooked) return;

        // Detect v1.1 or v1.0 RemovePed prologue
        uintptr_t targetAddr = 0;
        BYTE b11 = 0, b10 = 0;
        if (SafeReadMemory(ADDR_REMOVE_PED_V11, b11) && (b11 == 0x56 || b11 == 0x53 || b11 == 0x55)) {
            targetAddr = ADDR_REMOVE_PED_V11;
        } else if (SafeReadMemory(ADDR_REMOVE_PED_V10, b10) && (b10 == 0x56 || b10 == 0x53 || b10 == 0x55)) {
            targetAddr = ADDR_REMOVE_PED_V10;
        }
        if (targetAddr == 0) return;

        // Build 5-byte trampoline + JMP back
        DWORD oldProt = 0;
        VirtualProtect(g_trampoline, sizeof(g_trampoline), PAGE_EXECUTE_READWRITE, &oldProt);
        std::memcpy(g_trampoline, reinterpret_cast<void*>(targetAddr), 5);
        g_trampoline[5] = 0xE9; // JMP rel32
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 5) - (reinterpret_cast<uintptr_t>(g_trampoline) + 10));
        std::memcpy(&g_trampoline[6], &jmpBackRel, 4);
        g_origRemovePed = reinterpret_cast<RemovePedFn>(static_cast<void*>(g_trampoline));

        // Write 5-byte E9 JMP detour at targetAddr
        DWORD targetOldProt = 0;
        if (VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), 5, PAGE_EXECUTE_READWRITE, &targetOldProt)) {
            BYTE patch[5] = { 0xE9, 0, 0, 0, 0 };
            int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&Hooked_RemovePed) - (targetAddr + 5));
            std::memcpy(&patch[1], &rel, 4);
            std::memcpy(reinterpret_cast<void*>(targetAddr), patch, 5);
            VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), 5, targetOldProt, &targetOldProt);
            g_removePedHooked = true;
        }
    }

    void ApplyDynamicPopulationCap(uint32_t targetLoad) {
        if (g_resolvedMaxPedsAddr == 0) {
            int32_t val11 = 0, val10 = 0;
            if (SafeReadMemory(ADDR_MAX_PEDS_V11, val11) && val11 >= 10 && val11 <= 100) {
                g_resolvedMaxPedsAddr = ADDR_MAX_PEDS_V11;
            } else if (SafeReadMemory(ADDR_MAX_PEDS_V10, val10) && val10 >= 10 && val10 <= 100) {
                g_resolvedMaxPedsAddr = ADDR_MAX_PEDS_V10;
            }
        }
        if (g_resolvedMaxPedsAddr != 0) {
            SafeWriteMemory(g_resolvedMaxPedsAddr, static_cast<int32_t>(targetLoad));
        }

        if (g_resolvedPedDensAddr == 0) {
            float d11 = 0.0f, d10 = 0.0f;
            if (SafeReadMemory(ADDR_PED_DENS_V11, d11) && d11 >= 0.2f && d11 <= 10.0f) {
                g_resolvedPedDensAddr = ADDR_PED_DENS_V11;
            } else if (SafeReadMemory(ADDR_PED_DENS_V10, d10) && d10 >= 0.2f && d10 <= 10.0f) {
                g_resolvedPedDensAddr = ADDR_PED_DENS_V10;
            }
        }
        if (g_resolvedPedDensAddr != 0) {
            float mult = static_cast<float>(targetLoad) / 25.0f;
            if (mult < 0.4f) mult = 0.4f;
            if (mult > 4.0f) mult = 4.0f;
            SafeWriteMemory(g_resolvedPedDensAddr, mult);
        }
    }
}

LibertyLifeCore& LibertyLifeCore::Instance() {
    static LibertyLifeCore s_instance;
    return s_instance;
}

LibertyLifeCore::LibertyLifeCore() = default;
LibertyLifeCore::~LibertyLifeCore() {
    Shutdown();
}

bool LibertyLifeCore::Initialize(HMODULE hModule) {
    if (m_initialized) return true;
    m_hModule = hModule;

    // 1. Initialize districts, corridors, and street volumes
    m_districtManager.InitializeDefaultDistricts();
    m_districtManager.InitializeStreetCorridors();

    // 2. Initialize ghost pedestrian pool with per-island budget (200 3D + 600 2D = 800)
    size_t budgetTotal = m_config.island3DBudget + m_config.island2DBudget;
    size_t citizensToSeed = (budgetTotal > 0) ? budgetTotal : GhostPedestrianPool::ISLAND_TOTAL_BUDGET;
    m_ghostPool.InitializeDefaultCitizens(m_districtManager.GetDefaultWaypoints(), citizensToSeed);

    m_initialized = true;
    return true;
}

void LibertyLifeCore::Shutdown() {
    if (!m_initialized) return;
    m_initialized = false;
}

void LibertyLifeCore::SyncLiveGameState() {
    // 1. Sync in-game clock if running inside gta3.exe
    uint8_t gameHour = 0;
    uint8_t gameMinute = 0;
    if (SafeReadMemory(GTA3Engine::ADDR_GAME_HOURS, gameHour) &&
        SafeReadMemory(GTA3Engine::ADDR_GAME_MINUTES, gameMinute)) {
        if (gameHour < 24 && gameMinute < 60) {
            m_scheduler.SyncWithEngine(gameHour, gameMinute, m_scheduler.GetDayOfWeek());
        }
    }

    // 2. Read live player/camera coordinates
    float camX = 0.0f, camY = 0.0f, camZ = 0.0f;
    if (SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_X, camX) &&
        SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_Y, camY) &&
        SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_Z, camZ)) {
        // Sanity check world bounds
        if (camX >= -3000.0f && camX <= 3000.0f && camY >= -3000.0f && camY <= 3000.0f) {
            const StreetCorridor* street = m_districtManager.FindStreetByPoint(camX, camY, camZ);
            uint32_t targetLoad = m_districtManager.CalculateDynamicStreetLoad(
                street,
                m_scheduler.GetCurrentPhase(),
                m_scheduler.IsWeekend()
            );

            const char* streetName = street ? street->name : "Liberty City";
            if (std::strcmp(streetName, m_currentStreetName) != 0 || targetLoad != m_currentTargetStreetLoad) {
                m_currentStreetName = streetName;
                m_currentTargetStreetLoad = targetLoad;
                ApplyDynamicPopulationCap(targetLoad);
                if (g_resolvedMaxPedsAddr != 0) {
                    InstallRemovePedHook();
                }
            }

            m_activeIsland = DetectActiveIsland(camX, camY);

            // 95m / 115m Hysteresis bubble maintenance + 10 Hz reconstitution
            m_ghostPool.DeallocateBeyondHysteresis(camX, camY);
            std::vector<GhostPedestrian16> pedsToSpawn;
            m_ghostPool.CheckReconstitution(camX, camY, targetLoad, pedsToSpawn);

            // Periodic live status log (~every 2 seconds at 10 Hz)
            static uint32_t s_logCounter = 0;
            if ((++s_logCounter % 20) == 1) {
                std::ofstream status("LibertyLife_Status.log", std::ios::trunc);
                if (status.is_open()) {
                    status << "Island: " << GetIslandName(m_activeIsland) << "\n"
                           << "Street: " << m_currentStreetName << "\n"
                           << "TargetLoad: " << m_currentTargetStreetLoad << "\n"
                           << "3D_Bubble: " << m_ghostPool.GetReconstitutedCount() << " / " << m_config.island3DBudget << "\n"
                           << "2D_Tracked: " << m_ghostPool.GetTracked2DCount() << " / " << m_config.island2DBudget << "\n"
                           << "Classes: Working=" << m_ghostPool.GetWorkingClassCount()
                           << " | Standby=" << m_ghostPool.GetStandbyClassCount() << "\n"
                           << "WatchdogRecycled: " << m_ghostPool.GetRecycledTimeoutCount()
                           << " | HubEntries: " << m_ghostPool.GetHubDespawnCount() << "\n"
                           << "CamPos: (" << camX << ", " << camY << ", " << camZ << ")\n"
                           << "Clock: " << static_cast<int>(m_scheduler.GetHour()) << ":"
                           << static_cast<int>(m_scheduler.GetMinute()) << " (" << m_scheduler.GetDayName() << ")\n"
                           << "MaxPedsAddr: 0x" << std::hex << g_resolvedMaxPedsAddr << "\n"
                           << "PedDensAddr: 0x" << std::hex << g_resolvedPedDensAddr << std::dec << "\n";
                }
            }
        }
    }
}

void LibertyLifeCore::OnEngineTick(float deltaSeconds) {
    if (!m_initialized) return;

    TelemetryHUD::Instance().PollToggleKey();

    // 1. Advance the Modulo-7 temporal scheduler
    m_scheduler.Update(deltaSeconds);

    // 2. Sync with live GTA III memory (clock + camera + street load)
    SyncLiveGameState();

    // 3. Advance off-screen virtual transit
    m_ghostPool.UpdateVirtualTransit(
        deltaSeconds,
        m_scheduler.GetTotalInGameMinutes(),
        m_districtManager.GetDefaultWaypoints()
    );

    // 4. Check for fixed lottery evaluation interval
    if (m_scheduler.CheckLotteryTrigger(m_config.cPedTurnLNPCLott)) {
        ExecuteLotteryTick();
    }
}

void LibertyLifeCore::ExecuteLotteryTick() {
    SchedulePhase currentPhase = m_scheduler.GetCurrentPhase();
    const auto& waypoints = m_districtManager.GetDefaultWaypoints();
    if (waypoints.empty()) return;

    size_t count = m_ghostPool.GetActiveCount();
    for (size_t i = 0; i < count; ++i) {
        GhostPedestrian16* ped = m_ghostPool.GetPed(i);
        if (!ped) continue;

        ped->schedulePhase = currentPhase;

        if (ped->transitFlags & TRANSIT_SHIFT_COMPLETE) {
            size_t nextNodeIdx = (ped->targetNodeID + 3) % waypoints.size();
            ped->targetNodeID = waypoints[nextNodeIdx].id;
            ped->transitFlags &= ~TRANSIT_SHIFT_COMPLETE;
            ped->transitFlags |= TRANSIT_WALKING;
        }
    }
}
