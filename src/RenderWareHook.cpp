#include "../include/LibertyLife.h"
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
    uintptr_t g_resolvedMaxPedsAddr = 0;
    uintptr_t g_resolvedPedDensAddr = 0;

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

    // 2. Initialize ghost pedestrian pool with dynamic crowd scaling
    size_t citizensToSeed = m_config.ghostPoolCapacity > 0 ? m_config.ghostPoolCapacity : 1024;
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
            }

            // Reconstitute nearby ghost pedestrians up to the dynamic street quota
            std::vector<GhostPedestrian16> pedsToSpawn;
            m_ghostPool.CheckReconstitution(camX, camY, targetLoad, pedsToSpawn);

            // Periodic live status log (~every 2 seconds)
            static uint32_t s_logCounter = 0;
            if ((++s_logCounter % 40) == 1) {
                std::ofstream status("LibertyLife_Status.log", std::ios::trunc);
                if (status.is_open()) {
                    status << "Street: " << m_currentStreetName << "\n"
                           << "TargetLoad: " << m_currentTargetStreetLoad << "\n"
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
