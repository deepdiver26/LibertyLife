#include "../include/LibertyLife.h"
#include "../include/TelemetryHUD.h"
#include "../include/ProcessTelemetry.h"
#include "../include/ArchetypeSpawner.h"
#include "../include/OverDrive_VEH.h"
#ifndef LIBERTYLIFE_NO_TELEMETRY
#include "../include/DebugMenu.h"
#endif
#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <vector>
#include <mutex>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <intrin.h>

namespace {
    std::recursive_mutex g_coreMutex;
    std::mutex g_hudCacheMutex;
    std::string g_cachedHudText;

    template <typename T>
    bool SafeReadMemoryRaw(uintptr_t address, T& outValue) {
        __try {
            outValue = *reinterpret_cast<const volatile T*>(address);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    template <typename T>
    bool SafeReadMemory(uintptr_t address, T& outValue) {
        OverDriveVEH::ScopedMemoryProbe probe;
        return SafeReadMemoryRaw(address, outValue);
    }

    template <typename T>
    bool SafeWriteMemoryRaw(uintptr_t address, T value) {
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

    template <typename T>
    bool SafeWriteMemory(uintptr_t address, T value) {
        OverDriveVEH::ScopedMemoryProbe probe;
        return SafeWriteMemoryRaw(address, value);
    }

    template <typename T>
    bool SafeWriteDataRaw(uintptr_t address, T value) {
        __try {
            *reinterpret_cast<volatile T*>(address) = value;
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    // Writes a float/scalar into writable game heap memory safely under SEH
    template <typename T>
    bool SafeWriteData(uintptr_t address, T value) {
        OverDriveVEH::ScopedMemoryProbe probe;
        return SafeWriteDataRaw(address, value);
    }

    BYTE* AllocTrampoline(size_t size = 32) {
        return static_cast<BYTE*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    }

    bool PatchDetourJump(uintptr_t targetAddr, void* hookAddr, size_t prologueLen) {
        DWORD targetOldProt = 0;
        if (!VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), prologueLen, PAGE_EXECUTE_READWRITE, &targetOldProt)) {
            return false;
        }
        BYTE patch[16] = {};
        patch[0] = 0xE9;
        int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(hookAddr) - (targetAddr + 5));
        std::memcpy(&patch[1], &rel, 4);
        for (size_t i = 5; i < prologueLen; ++i) {
            patch[i] = 0x90;
        }
        std::memcpy(reinterpret_cast<void*>(targetAddr), patch, prologueLen);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<LPCVOID>(targetAddr), prologueLen);
        VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), prologueLen, targetOldProt, &targetOldProt);
        return true;
    }

    // Reads the latest GTA III save file header (UTF-16LE mission title at offset 0x04)
    std::string ReadLatestSavedMissionInfo() {
        namespace fs = std::filesystem;
        wchar_t docsPath[MAX_PATH] = {};
        if (FAILED(SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, SHGFP_TYPE_CURRENT, docsPath))) {
            return "Unavailable";
        }
        fs::path saveDir = fs::path(docsPath) / L"GTA3 User Files";
        if (!fs::exists(saveDir)) return "No Save Folder";

        fs::path latestFile;
        fs::file_time_type latestTime{};
        bool found = false;

        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(saveDir, ec)) {
            if (!entry.is_regular_file()) continue;
            std::wstring fname = entry.path().filename().wstring();
            if (fname.rfind(L"GTA3sf", 0) == 0 && entry.path().extension() == L".b") {
                auto ftime = entry.last_write_time(ec);
                if (!found || ftime > latestTime) {
                    latestTime = ftime;
                    latestFile = entry.path();
                    found = true;
                }
            }
        }
        if (!found) return "No Save Found (New Game)";

        std::ifstream f(latestFile, std::ios::binary);
        if (!f.is_open()) return "Unreadable";

        char buf[64] = {};
        f.read(buf, sizeof(buf));
        if (f.gcount() < 8) return "Empty Save";

        std::string missionAscii;
        const wchar_t* wTitle = reinterpret_cast<const wchar_t*>(buf + 4);
        for (int i = 0; i < 28 && wTitle[i] != L'\0'; ++i) {
            if (wTitle[i] >= 32 && wTitle[i] < 127) {
                missionAscii.push_back(static_cast<char>(wTitle[i]));
            }
        }
        if (missionAscii.empty()) missionAscii = "Unknown";
        return missionAscii + " (Slot: " + latestFile.filename().string() + ")";
    }

    std::string GetRealTimestampStr() {
        std::time_t now = std::time(nullptr);
        std::tm tmNow{};
        localtime_s(&tmNow, &now);
        char buf[32] = {};
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmNow);
        return std::string(buf);
    }

    // Verified GTA III v1.0 & v1.1 addresses from plugin-sdk
    uintptr_t g_resolvedMaxPedsAddr = 0;
    uintptr_t g_resolvedPedDensAddr = 0;
    uintptr_t g_resolvedHoursAddr   = 0;
    uintptr_t g_resolvedMinutesAddr = 0;
    bool      g_isVersion11         = false;

    void ResolveGTA3VersionAddresses() {
        if (g_resolvedMaxPedsAddr != 0) return;

        int32_t max11 = 0, max10 = 0;
        float dens11 = 0.0f, dens10 = 0.0f;

        if (SafeReadMemory(GTA3Engine::ADDR_MAX_PEDS_V11, max11) &&
            SafeReadMemory(GTA3Engine::ADDR_PED_DENS_V11, dens11) &&
            max11 >= 10 && max11 <= 200 && dens11 >= 0.2f && dens11 <= 10.0f) {
            g_isVersion11         = true;
            g_resolvedMaxPedsAddr = GTA3Engine::ADDR_MAX_PEDS_V11;
            g_resolvedPedDensAddr = GTA3Engine::ADDR_PED_DENS_V11;
            g_resolvedHoursAddr   = GTA3Engine::ADDR_GAME_HOURS_V11;
            g_resolvedMinutesAddr = GTA3Engine::ADDR_GAME_MINUTES_V11;
        } else if (SafeReadMemory(GTA3Engine::ADDR_MAX_PEDS_V10, max10) &&
                   SafeReadMemory(GTA3Engine::ADDR_PED_DENS_V10, dens10) &&
                   max10 >= 10 && max10 <= 200 && dens10 >= 0.2f && dens10 <= 10.0f) {
            g_isVersion11         = false;
            g_resolvedMaxPedsAddr = GTA3Engine::ADDR_MAX_PEDS_V10;
            g_resolvedPedDensAddr = GTA3Engine::ADDR_PED_DENS_V10;
            g_resolvedHoursAddr   = GTA3Engine::ADDR_GAME_HOURS_V10;
            g_resolvedMinutesAddr = GTA3Engine::ADDR_GAME_MINUTES_V10;
        }
    }

    using RemovePedFn = void(__cdecl*)(void* pPed);
    RemovePedFn g_origRemovePed = nullptr;
    bool g_removePedHooked = false;

    using AddPedFn = void*(__cdecl*)(int pedType, uint32_t modelIndex, const float* coors);
    AddPedFn g_origAddPed = nullptr;
    bool g_addPedHooked = false;
    uint64_t g_addPedCalls = 0;
    uint64_t g_addPedOverridden = 0;
    uint64_t g_addPedObjectivesSet = 0;
    uint64_t g_gangsConverted = 0;

    struct Vec3 { float x, y, z; };
    using SetObjectiveVecFn = void(__thiscall*)(void* pPed, int objective, Vec3 dest);
    using FindNodeClosestFn = int(__thiscall*)(void* pPaths, Vec3 coors, uint8_t nodeType, float distLimit, bool ignoreDisabled, bool ignoreBetweenLevels);
    using ProcessLosFn = bool(__cdecl*)(const Vec3& origin, const Vec3& target, void* outColPoint, void*& outEntity,
                                        bool buildings, bool vehicles, bool peds, bool objects, bool dummies,
                                        bool doSeeThrough, bool doCamIgnore);
    using SetHelpMsgFn = void(__cdecl*)(wchar_t* message, bool quick, bool permanent);

    using GameProcessFn = void(__cdecl*)();
    GameProcessFn g_origGameProcess = nullptr;
    bool g_gameProcessHooked = false;
    uint64_t g_mainThreadTicks = 0;
    uint64_t g_realLosRaycasts = 0;
    uint64_t g_realLosSteers = 0;
    uint64_t g_sidewalkSnaps = 0;
    uint64_t g_reconstituted3DSpawned = 0;
    uint64_t g_behindCamRetained = 0;
    bool     g_footpathDBBuilt = false;
    const char* g_mainStage = "IDLE";

    struct PendingObjectivePed {
        void* pPed;
        int objective;
        Vec3 dest;
    };
    std::vector<PendingObjectivePed> g_pendingObjectives;
    std::vector<GhostPedestrian16> g_pendingGhostSpawns;
    std::mutex g_ghostSpawnMutex;
    constexpr uintptr_t CPED_OFFSET_POS        = 0x34;  // CPlaceable::m_matrix.pos
    constexpr uintptr_t CPED_OFFSET_MODEL_IDX  = 0x5C;  // CEntity::m_nModelIndex (int16)
    constexpr uintptr_t CPED_OFFSET_MOVESPEED  = 0x78;  // CPhysical::m_vecMoveSpeed
    constexpr uintptr_t CPED_OFFSET_FLAGS_15A  = 0x15A; // CEntity flags byte (bit 7 = 0x80 fade-out removal)
    constexpr uintptr_t CPED_OFFSET_OBJECTIVE  = 0x168; // CPed::m_nObjective (int32)
    constexpr uintptr_t CPED_OFFSET_PED_STATE  = 0x224; // CPed::m_nPedState (0x30=DIE, 0x31=DEAD)
    constexpr uintptr_t CPED_OFFSET_IN_VEHICLE = 0x314; // CPed::m_bInVehicle
    constexpr uintptr_t CPED_OFFSET_PED_TYPE   = 0x32C; // CPed::m_ePedType
    constexpr uintptr_t CPED_STRIDE            = 0x5F0; // sizeof(CPlayerPed) in CPools::ms_pPedPool!

    using SetEvasiveDiveFn = void(__thiscall*)(void* pPed, void* reason, uint8_t onlyRandomJump);
    SetEvasiveDiveFn g_origSetEvasiveDive = nullptr;
    bool g_evasiveDiveHooked = false;
    uint64_t g_evasiveDivesBlocked = 0;
    uint64_t g_curbClampsApplied = 0;

    using SetEvasiveStepFn = void(__thiscall*)(void* pPed, void* reason, uint8_t onlyRandomJump, void* pDir);
    SetEvasiveStepFn g_origSetEvasiveStep = nullptr;
    bool g_evasiveStepHooked = false;

    using ApplyMoveSpeedFn = void(__thiscall*)(void* pPhysical);
    ApplyMoveSpeedFn g_origApplyMoveSpeed = nullptr;
    bool g_applyMoveSpeedHooked = false;

    uintptr_t g_pedPoolObjectsBase = 0;
    uintptr_t g_pedPoolObjectsEnd  = 0;
    uint32_t  g_cachedOccupiedPedSlots = 999;
    float     g_cachedCamX = 0.0f;
    float     g_cachedCamY = 0.0f;
    float     g_weatherDensityMult = 1.0f;
    float     g_weatherWalkMult    = 1.0f;
#ifndef LIBERTYLIFE_NO_TELEMETRY
    uint32_t  g_baselineModelInfo1 = 0;
    bool      g_modelInfo1CorruptLogged = false;
    void CheckModelInfo1Integrity(const char* checkpoint) {
        if (!g_isVersion11 || g_modelInfo1CorruptLogged) return;
        uint32_t val = 0;
        if (!SafeReadMemory(GTA3Engine::ADDR_MODEL_INFO_PTRS_V11 + 4, val) || val == 0) return;
        if (g_baselineModelInfo1 == 0) {
            if (val >= 0x00400000u && val < 0x30000000u) {
                g_baselineModelInfo1 = val;
            }
            return;
        }
        if (val != g_baselineModelInfo1) {
            g_modelInfo1CorruptLogged = true;
            char msg[512] = {};
            std::snprintf(msg, sizeof(msg),
                          "[MODELINFO1_WATCH] 0x0083D40C changed from 0x%08lX to 0x%08lX at checkpoint='%s' "
                          "stage='%s' ticks=%llu addCalls=%llu objs=%llu spawned3D=%llu retained360=%llu curbClamps=%llu\n",
                          static_cast<unsigned long>(g_baselineModelInfo1),
                          static_cast<unsigned long>(val),
                          checkpoint ? checkpoint : "?",
                          g_mainStage ? g_mainStage : "?",
                          static_cast<unsigned long long>(g_mainThreadTicks),
                          static_cast<unsigned long long>(g_addPedCalls),
                          static_cast<unsigned long long>(g_addPedObjectivesSet),
                          static_cast<unsigned long long>(g_reconstituted3DSpawned),
                          static_cast<unsigned long long>(g_behindCamRetained),
                          static_cast<unsigned long long>(g_curbClampsApplied));
            HANDLE hf = CreateFileA("OverDrive.log", FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hf != INVALID_HANDLE_VALUE) {
                DWORD w = 0;
                WriteFile(hf, msg, static_cast<DWORD>(std::strlen(msg)), &w, nullptr);
                CloseHandle(hf);
            }
        }
    }
#endif

    using PossiblyRemoveVehFn = void(__cdecl*)(void* pVehicle);
    PossiblyRemoveVehFn g_origPossiblyRemoveVeh = nullptr;
    bool g_vehicleGuardHooked = false;
    uint64_t g_vehiclesProtected = 0;

    constexpr uintptr_t CVEH_OFFSET_FLAGS3 = 0x1F7; // bHasBeenOwnedByPlayer (0x04), bIsBeingCarJacked (0x10)

    using ChooseCarModelFn = int32_t(__cdecl*)(int32_t arg0, int32_t* arg1, int32_t* arg2);
    using RequestModelFn   = void(__cdecl*)(int32_t modelId, int32_t flags);
    ChooseCarModelFn g_origChooseCarModel = nullptr;
    bool g_chooseCarModelHooked = false;
    bool g_need3DBusSpawn = false;
    DWORD g_lastBusInjectMs = 0;
    uint64_t g_bus3DSpawnedCount = 0;

    bool IsModelLoadedInStreaming(uint32_t modelId);

    void __cdecl Hooked_PossiblyRemoveVehicle(void* pVehicle) {
        if (pVehicle != nullptr) {
            uintptr_t base = reinterpret_cast<uintptr_t>(pVehicle);
            uint8_t flags3 = 0;
            float vx = 0.0f, vy = 0.0f, camX = 0.0f, camY = 0.0f;
            if (SafeReadMemory(base + CVEH_OFFSET_FLAGS3, flags3) &&
                SafeReadMemory(base + CPED_OFFSET_POS, vx) &&
                SafeReadMemory(base + CPED_OFFSET_POS + 4, vy) &&
                SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_X, camX) &&
                SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_Y, camY)) {
                const bool owned = (flags3 & 0x04) != 0;
                const bool jacked = (flags3 & 0x10) != 0;
                const float dx = vx - camX, dy = vy - camY;
                const float distSq = dx * dx + dy * dy;
                if (GTA3Engine::ShouldPreservePlayerVehicle(owned, jacked, distSq)) {
                    g_vehiclesProtected++;
                    return; // Keep carjacked / player-driven vehicle persisted within 250m
                }
                // Preserve active 3D route Bus/Coach while inside 115m hysteresis bubble
                int16_t modelId = -1;
                if (SafeReadMemory(base + GTA3Engine::CVEH_OFFSET_MODEL_INDEX, modelId) &&
                    (modelId == GTA3Engine::MODEL_BUS || modelId == GTA3Engine::MODEL_COACH) &&
                    !BusTransitManager::ShouldDeallocateBus3D(distSq)) {
                    g_vehiclesProtected++;
                    return;
                }
            }
        }
        if (g_origPossiblyRemoveVeh) {
            g_origPossiblyRemoveVeh(pVehicle);
        }
    }

    int32_t __cdecl Hooked_ChooseCarModel(int32_t arg0, int32_t* arg1, int32_t* arg2) {
        int32_t model = g_origChooseCarModel ? g_origChooseCarModel(arg0, arg1, arg2) : -1;
        if (g_need3DBusSpawn && g_isVersion11) {
            DWORD now = GetTickCount();
            if ((now - g_lastBusInjectMs) >= 5000 && IsModelLoadedInStreaming(GTA3Engine::MODEL_BUS)) {
                g_need3DBusSpawn = false;
                g_lastBusInjectMs = now;
                g_bus3DSpawnedCount++;
                return GTA3Engine::MODEL_BUS;
            }
        }
        return model;
    }

    void InstallChooseCarModelHook() {
        if (g_chooseCarModelHooked || !g_isVersion11) return;
        uintptr_t targetAddr = GTA3Engine::ADDR_CHOOSE_CAR_MODEL_V11;
        BYTE pro[5] = {};
        for (int i = 0; i < 5; ++i) {
            if (!SafeReadMemory(targetAddr + i, pro[i])) return;
        }
        // Verify 5-byte prologue: 53 55 83 EC 10
        if (pro[0] != 0x53 || pro[1] != 0x55 || pro[2] != 0x83 || pro[3] != 0xEC || pro[4] != 0x10) return;

        BYTE* tramp = AllocTrampoline(24);
        if (!tramp) return;
        std::memcpy(tramp, reinterpret_cast<void*>(targetAddr), 5);
        tramp[5] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 5) - (reinterpret_cast<uintptr_t>(tramp) + 10));
        std::memcpy(&tramp[6], &jmpBackRel, 4);
        FlushInstructionCache(GetCurrentProcess(), tramp, 16);
        g_origChooseCarModel = reinterpret_cast<ChooseCarModelFn>(static_cast<void*>(tramp));

        if (PatchDetourJump(targetAddr, reinterpret_cast<void*>(&Hooked_ChooseCarModel), 5)) {
            g_chooseCarModelHooked = true;
        }
    }

    void SyncLive3DBuses(float camX, float camY) {
        if (!g_isVersion11) return;
        uintptr_t poolPtr = 0;
        if (!SafeReadMemory(GTA3Engine::ADDR_VEHICLE_POOL_V11, poolPtr) || poolPtr == 0) return;

        uintptr_t objectsBase = 0;
        uintptr_t byteMapBase = 0;
        int32_t poolSize = 0;
        if (!SafeReadMemory(poolPtr + 0x0, objectsBase) || objectsBase == 0 ||
            !SafeReadMemory(poolPtr + 0x4, byteMapBase) || byteMapBase == 0 ||
            !SafeReadMemory(poolPtr + 0x8, poolSize) || poolSize <= 0 || poolSize > 256) {
            return;
        }

        void* foundBus = nullptr;
        float foundX = 0.0f, foundY = 0.0f, foundZ = 0.0f;
        float bestDistSq = BusTransitManager::BUS_3D_DESPAWN_RADIUS * BusTransitManager::BUS_3D_DESPAWN_RADIUS;

        for (int32_t i = 0; i < poolSize; ++i) {
            uint8_t flags = 0x80;
            if (!SafeReadMemory(byteMapBase + static_cast<uintptr_t>(i), flags) || (flags & 0x80) != 0) {
                continue;
            }
            uintptr_t veh = objectsBase + static_cast<uintptr_t>(i) * GTA3Engine::CVEH_STRIDE;
            int16_t modelId = -1;
            if (!SafeReadMemory(veh + GTA3Engine::CVEH_OFFSET_MODEL_INDEX, modelId)) continue;
            if (modelId != GTA3Engine::MODEL_BUS && modelId != GTA3Engine::MODEL_COACH) continue;

            float vx = 0.0f, vy = 0.0f, vz = 0.0f;
            if (!SafeReadMemory(veh + CPED_OFFSET_POS, vx) ||
                !SafeReadMemory(veh + CPED_OFFSET_POS + 4, vy) ||
                !SafeReadMemory(veh + CPED_OFFSET_POS + 8, vz)) {
                continue;
            }
            float dx = vx - camX, dy = vy - camY;
            float dSq = dx * dx + dy * dy;
            if (dSq <= bestDistSq) {
                bestDistSq = dSq;
                foundBus = reinterpret_cast<void*>(veh);
                foundX = vx; foundY = vy; foundZ = vz;
            }
        }

        auto& core = LibertyLifeCore::Instance();
        IslandID activeIsland = core.GetActiveIsland();
        auto& routes = core.GetBusTransit().GetRoutesMutable();
        for (auto& bus : routes) {
            if (bus.island != activeIsland) continue;
            if (foundBus != nullptr) {
                bus.linkedVehiclePtr = foundBus;
                bus.x = foundX;
                bus.y = foundY;
                bus.z = foundZ;
                g_need3DBusSpawn = false;
            } else {
                bus.linkedVehiclePtr = nullptr;
                float bdx = bus.x - camX, bdy = bus.y - camY;
                // Reconstitute physical 3D bus if route unit is within 95m (or request streaming)
                if (BusTransitManager::ShouldReconstituteBus3D(bdx * bdx + bdy * bdy)) {
                    if (!IsModelLoadedInStreaming(GTA3Engine::MODEL_BUS)) {
                        auto reqFn = reinterpret_cast<RequestModelFn>(GTA3Engine::ADDR_REQUEST_MODEL_V11);
                        reqFn(GTA3Engine::MODEL_BUS, 0);
                    } else {
                        g_need3DBusSpawn = true;
                    }
                }
            }
            break;
        }
    }

    void InstallVehicleGuardHook() {
        if (g_vehicleGuardHooked) return;
        ResolveGTA3VersionAddresses();
        if (g_resolvedMaxPedsAddr == 0) return;

        uintptr_t targetAddr = GTA3Engine::ADDR_POSSIBLY_REMOVE_VEH;
        BYTE pro[5] = {};
        for (int i = 0; i < 5; ++i) {
            if (!SafeReadMemory(targetAddr + i, pro[i])) return;
        }
        // Verify 5-byte prologue: 53 56 83 EC 30
        if (pro[0] != 0x53 || pro[1] != 0x56 || pro[2] != 0x83 || pro[3] != 0xEC || pro[4] != 0x30) return;

        BYTE* tramp = AllocTrampoline(24);
        if (!tramp) return;
        std::memcpy(tramp, reinterpret_cast<void*>(targetAddr), 5);
        tramp[5] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 5) - (reinterpret_cast<uintptr_t>(tramp) + 10));
        std::memcpy(&tramp[6], &jmpBackRel, 4);
        FlushInstructionCache(GetCurrentProcess(), tramp, 16);
        g_origPossiblyRemoveVeh = reinterpret_cast<PossiblyRemoveVehFn>(static_cast<void*>(tramp));

        if (PatchDetourJump(targetAddr, reinterpret_cast<void*>(&Hooked_PossiblyRemoveVehicle), 5)) {
            g_vehicleGuardHooked = true;
        }
    }

    bool TryGetNearestRoadAndSidewalkXY(float px, float py, float pz, float radius,
                                        float& roadX, float& roadY, float& swX, float& swY) {
        void* thePaths = reinterpret_cast<void*>(g_isVersion11 ? GTA3Engine::ADDR_THE_PATHS_V11 : GTA3Engine::ADDR_THE_PATHS_V10);
        auto findNode = reinterpret_cast<FindNodeClosestFn>(GTA3Engine::ADDR_FIND_NODE_CLOSEST);
        int roadIdx = findNode(thePaths, Vec3{ px, py, pz }, 0, radius, false, false);
        int swIdx   = findNode(thePaths, Vec3{ px, py, pz }, 1, radius, false, false);
        if (roadIdx < 0 || swIdx < 0 || roadIdx >= 4930 || swIdx >= 4930) {
            return false;
        }
        uintptr_t pathsBase = reinterpret_cast<uintptr_t>(thePaths);
        uintptr_t roadAddr  = pathsBase + static_cast<uintptr_t>(roadIdx) * 0x20u;
        uintptr_t swAddr    = pathsBase + static_cast<uintptr_t>(swIdx) * 0x20u;
        return SafeReadMemory(roadAddr, roadX) && SafeReadMemory(roadAddr + 4, roadY) &&
               SafeReadMemory(swAddr, swX) && SafeReadMemory(swAddr + 4, swY);
    }

    bool IsCurbSafePedType(int32_t pedType) {
        return pedType >= 4 && pedType <= 15 && pedType != 6; // Civilians (4-5) & gangs (7-15), exclude cops (6)
    }

    bool TryShouldBlockEvasiveManeuver(void* pPed, void* reason) {
        if (!pPed) return false;
        uintptr_t base = reinterpret_cast<uintptr_t>(pPed);
        uint8_t inVehicle = 1;
        int32_t pedType = -1;
        float px = 0.0f, py = 0.0f, pz = 0.0f;

        if (!SafeReadMemory(base + CPED_OFFSET_IN_VEHICLE, inVehicle) || inVehicle != 0 ||
            !SafeReadMemory(base + CPED_OFFSET_PED_TYPE, pedType) || !IsCurbSafePedType(pedType) ||
            !SafeReadMemory(base + CPED_OFFSET_POS, px) ||
            !SafeReadMemory(base + CPED_OFFSET_POS + 4, py) ||
            !SafeReadMemory(base + CPED_OFFSET_POS + 8, pz)) {
            return false;
        }
        auto& core = LibertyLifeCore::Instance();
        if (core.GetDistricts().IsPointInCrosswalkGate(px, py, pz)) {
            return false;
        }
        float roadX = 0.0f, roadY = 0.0f, swX = 0.0f, swY = 0.0f;
        if (!TryGetNearestRoadAndSidewalkXY(px, py, pz, 30.0f, roadX, roadY, swX, swY)) {
            return false;
        }
        float dxR = roadX - px, dyR = roadY - py;
        float dxS = swX - px, dyS = swY - py;
        float distRoadSq = dxR * dxR + dyR * dyR;
        float distSwSq   = dxS * dxS + dyS * dyS;
        (void)reason;

        // Unconditionally block panic-dives/sidesteps for non-crosswalk ambient peds within 20m of road center
        if (distRoadSq < 400.0f) {
            float len = std::sqrt(distSwSq);
            if (len > 0.05f) {
                SafeWriteData(base + CPED_OFFSET_MOVESPEED,     (dxS / len) * 0.04f);
                SafeWriteData(base + CPED_OFFSET_MOVESPEED + 4, (dyS / len) * 0.04f);
            }
            g_evasiveDivesBlocked++;
            return true;
        }
        return false;
    }

    void __fastcall Hooked_SetEvasiveDive(void* pPed, void* /*edx*/, void* reason, uint8_t onlyRandomJump) {
        if (TryShouldBlockEvasiveManeuver(pPed, reason)) {
            return;
        }
        if (g_origSetEvasiveDive) {
            g_origSetEvasiveDive(pPed, reason, onlyRandomJump);
        }
    }

    void __fastcall Hooked_SetEvasiveStep(void* pPed, void* /*edx*/, void* reason, uint8_t onlyRandomJump, void* pDir) {
        if (TryShouldBlockEvasiveManeuver(pPed, reason)) {
            return;
        }
        if (g_origSetEvasiveStep) {
            g_origSetEvasiveStep(pPed, reason, onlyRandomJump, pDir);
        }
    }

    void InstallSetEvasiveStepHook() {
        if (g_evasiveStepHooked || !g_isVersion11) return;
        uintptr_t targetAddr = GTA3Engine::ADDR_SET_EVASIVE_STEP_V11;
        BYTE pro[7] = {};
        for (int i = 0; i < 7; ++i) {
            if (!SafeReadMemory(targetAddr + i, pro[i])) return;
        }
        // Verify 7-byte prologue: 53 56 55 8B 74 24 10
        if (pro[0] != 0x53 || pro[1] != 0x56 || pro[2] != 0x55 || pro[3] != 0x8B || pro[4] != 0x74) return;

        BYTE* tramp = AllocTrampoline(24);
        if (!tramp) return;
        std::memcpy(tramp, reinterpret_cast<void*>(targetAddr), 7);
        tramp[7] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 7) - (reinterpret_cast<uintptr_t>(tramp) + 12));
        std::memcpy(&tramp[8], &jmpBackRel, 4);
        FlushInstructionCache(GetCurrentProcess(), tramp, 16);
        g_origSetEvasiveStep = reinterpret_cast<SetEvasiveStepFn>(static_cast<void*>(tramp));

        if (PatchDetourJump(targetAddr, reinterpret_cast<void*>(&Hooked_SetEvasiveStep), 7)) {
            g_evasiveStepHooked = true;
        }
    }

    struct CurbNodeCacheEntry {
        uintptr_t ped = 0;
        float px = 0.0f, py = 0.0f;
        float roadX = 0.0f, roadY = 0.0f, swX = 0.0f, swY = 0.0f;
        bool valid = false;
    };
    CurbNodeCacheEntry g_curbNodeCache[160] = {};

    void __fastcall Hooked_ApplyMoveSpeed(void* pPhysical, void* /*edx*/) {
        uintptr_t addr = reinterpret_cast<uintptr_t>(pPhysical);
        if (g_pedPoolObjectsBase != 0 && addr >= g_pedPoolObjectsBase && addr < g_pedPoolObjectsEnd) {
            uintptr_t offset = addr - g_pedPoolObjectsBase;
            if ((offset % CPED_STRIDE) == 0) {
                size_t slot = static_cast<size_t>(offset / CPED_STRIDE);
                uint8_t inVehicle = 1;
                int32_t pedType = -1;
                if (SafeReadMemory(addr + CPED_OFFSET_IN_VEHICLE, inVehicle) && inVehicle == 0 &&
                    SafeReadMemory(addr + CPED_OFFSET_PED_TYPE, pedType) && IsCurbSafePedType(pedType)) {
                    float px = 0.0f, py = 0.0f, pz = 0.0f;
                    float vx = 0.0f, vy = 0.0f;
                    if (SafeReadMemory(addr + CPED_OFFSET_POS, px) &&
                        SafeReadMemory(addr + CPED_OFFSET_POS + 4, py) &&
                        SafeReadMemory(addr + CPED_OFFSET_POS + 8, pz) &&
                        SafeReadMemory(addr + CPED_OFFSET_MOVESPEED, vx) &&
                        SafeReadMemory(addr + CPED_OFFSET_MOVESPEED + 4, vy) &&
                        std::isfinite(px) && std::isfinite(py) && std::isfinite(vx) && std::isfinite(vy)) {
                        float dxCam = px - g_cachedCamX, dyCam = py - g_cachedCamY;
                        float speedSq = vx * vx + vy * vy;
                        if ((dxCam * dxCam + dyCam * dyCam) <= 13225.0f && speedSq >= 0.0001f && speedSq <= 4.0f) {
                            // Weather hurry-up speed boost during rain
                            if (g_weatherWalkMult > 1.05f && speedSq < 0.09f) {
                                vx *= g_weatherWalkMult;
                                vy *= g_weatherWalkMult;
                                SafeWriteData(addr + CPED_OFFSET_MOVESPEED, vx);
                                SafeWriteData(addr + CPED_OFFSET_MOVESPEED + 4, vy);
                            }

                            const auto& districts = LibertyLifeCore::Instance().GetDistricts();
                            if (!districts.IsPointInCrosswalkGate(px, py, pz)) {
                                CurbNodeCacheEntry& entry = g_curbNodeCache[slot % 160];
                                float roadX = 0.0f, roadY = 0.0f, swX = 0.0f, swY = 0.0f;
                                bool haveNodes = false;
                                if (entry.valid && entry.ped == addr) {
                                    float mdx = px - entry.px, mdy = py - entry.py;
                                    if ((mdx * mdx + mdy * mdy) < 1.0f) {
                                        roadX = entry.roadX; roadY = entry.roadY;
                                        swX = entry.swX; swY = entry.swY;
                                        haveNodes = true;
                                    }
                                }
                                if (!haveNodes && TryGetNearestRoadAndSidewalkXY(px, py, pz, 30.0f, roadX, roadY, swX, swY)) {
                                    entry = { addr, px, py, roadX, roadY, swX, swY, true };
                                    haveNodes = true;
                                }
                                if (haveNodes) {
                                    float outVx = vx, outVy = vy;
                                    if (SpatialDistrictManager::ProjectCurbSafeVelocity(
                                            px, py, vx, vy, roadX, roadY, swX, swY, false, outVx, outVy)) {
                                        SafeWriteData(addr + CPED_OFFSET_MOVESPEED, outVx);
                                        SafeWriteData(addr + CPED_OFFSET_MOVESPEED + 4, outVy);
                                        g_curbClampsApplied++;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        if (g_origApplyMoveSpeed) {
            g_origApplyMoveSpeed(pPhysical);
        }
    }

    void InstallApplyMoveSpeedHook() {
        if (g_applyMoveSpeedHooked || !g_isVersion11) return;
        uintptr_t targetAddr = GTA3Engine::ADDR_APPLY_MOVESPEED_V11;
        BYTE pro[9] = {};
        for (int i = 0; i < 9; ++i) {
            if (!SafeReadMemory(targetAddr + i, pro[i])) return;
        }
        // Verify 9-byte prologue: D9 41 78 D8 0D 68 2D 8E 00
        if (pro[0] != 0xD9 || pro[1] != 0x41 || pro[2] != 0x78 || pro[3] != 0xD8 || pro[4] != 0x0D) return;

        BYTE* tramp = AllocTrampoline(24);
        if (!tramp) return;
        std::memcpy(tramp, reinterpret_cast<void*>(targetAddr), 9);
        tramp[9] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 9) - (reinterpret_cast<uintptr_t>(tramp) + 14));
        std::memcpy(&tramp[10], &jmpBackRel, 4);
        FlushInstructionCache(GetCurrentProcess(), tramp, 16);
        g_origApplyMoveSpeed = reinterpret_cast<ApplyMoveSpeedFn>(static_cast<void*>(tramp));

        if (PatchDetourJump(targetAddr, reinterpret_cast<void*>(&Hooked_ApplyMoveSpeed), 9)) {
            g_applyMoveSpeedHooked = true;
        }
    }

    void InstallSetEvasiveDiveHook() {
        if (g_evasiveDiveHooked) return;
        ResolveGTA3VersionAddresses();
        if (g_resolvedMaxPedsAddr == 0) return;

        uintptr_t targetAddr = g_isVersion11 ? GTA3Engine::ADDR_SET_EVASIVE_DIVE_V11 : GTA3Engine::ADDR_SET_EVASIVE_DIVE_V10;
        BYTE pro[5] = {};
        for (int i = 0; i < 5; ++i) {
            if (!SafeReadMemory(targetAddr + i, pro[i])) return;
        }
        // Verify 5-byte prologue: 53 56 55 89 CD
        if (pro[0] != 0x53 || pro[1] != 0x56 || pro[2] != 0x55 || pro[3] != 0x89 || pro[4] != 0xCD) return;

        BYTE* tramp = AllocTrampoline(24);
        if (!tramp) return;
        std::memcpy(tramp, reinterpret_cast<void*>(targetAddr), 5);
        tramp[5] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 5) - (reinterpret_cast<uintptr_t>(tramp) + 10));
        std::memcpy(&tramp[6], &jmpBackRel, 4);
        FlushInstructionCache(GetCurrentProcess(), tramp, 16);
        g_origSetEvasiveDive = reinterpret_cast<SetEvasiveDiveFn>(static_cast<void*>(tramp));

        if (PatchDetourJump(targetAddr, reinterpret_cast<void*>(&Hooked_SetEvasiveDive), 5)) {
            g_evasiveDiveHooked = true;
        }
    }

    bool FireMainThreadWhiskers(const Vec3& origin, float dirX, float dirY, float& outSteerX, float& outSteerY);

    // Fires +-30 deg LOS whiskers on up to 4 walking peds within 60m at 10 Hz (curb clamp runs in Hooked_ApplyMoveSpeed)
    void EvaluateLivePedWhiskers(float camX, float camY) {
        uintptr_t poolPtrAddr = g_isVersion11 ? GTA3Engine::ADDR_PED_POOL_V11 : GTA3Engine::ADDR_PED_POOL_V10;
        uintptr_t poolPtr = 0;
        if (!SafeReadMemory(poolPtrAddr, poolPtr) || poolPtr == 0) return;

        uintptr_t objectsBase = 0;
        uintptr_t byteMapBase = 0;
        int32_t poolSize = 0;
        if (!SafeReadMemory(poolPtr + 0x0, objectsBase) || objectsBase == 0 ||
            !SafeReadMemory(poolPtr + 0x4, byteMapBase) || byteMapBase == 0 ||
            !SafeReadMemory(poolPtr + 0x8, poolSize) || poolSize <= 0 || poolSize > 512) {
            return;
        }

        uint32_t whiskerProbesThisTick = 0;
        for (int32_t i = 0; i < poolSize && whiskerProbesThisTick < 4; ++i) {
            uint8_t flags = 0x80;
            if (!SafeReadMemory(byteMapBase + static_cast<uintptr_t>(i), flags) || (flags & 0x80) != 0) {
                continue;
            }
            uintptr_t ped = objectsBase + static_cast<uintptr_t>(i) * CPED_STRIDE;
            uint8_t inVehicle = 1;
            int32_t pedType = -1;
            if (!SafeReadMemory(ped + CPED_OFFSET_IN_VEHICLE, inVehicle) || inVehicle != 0) continue;
            if (!SafeReadMemory(ped + CPED_OFFSET_PED_TYPE, pedType) || !IsCurbSafePedType(pedType)) continue;

            float px = 0.0f, py = 0.0f, pz = 0.0f;
            if (!SafeReadMemory(ped + CPED_OFFSET_POS, px) ||
                !SafeReadMemory(ped + CPED_OFFSET_POS + 4, py) ||
                !SafeReadMemory(ped + CPED_OFFSET_POS + 8, pz)) {
                continue;
            }
            if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz) ||
                px < -3000.0f || px > 3000.0f || py < -3000.0f || py > 3000.0f ||
                pz < -50.0f || pz > 500.0f) {
                continue;
            }
            float dxCam = px - camX, dyCam = py - camY;
            if ((dxCam * dxCam + dyCam * dyCam) > 3600.0f) continue;

            float vx = 0.0f, vy = 0.0f;
            if (!SafeReadMemory(ped + CPED_OFFSET_MOVESPEED, vx) ||
                !SafeReadMemory(ped + CPED_OFFSET_MOVESPEED + 4, vy)) {
                continue;
            }
            if (!std::isfinite(vx) || !std::isfinite(vy)) continue;
            float speedSq = vx * vx + vy * vy;
            if (speedSq < 0.0001f || speedSq > 4.0f) continue;

            g_mainStage = "CURB_WHISKER";
            float spd = std::sqrt(speedSq);
            float invSpd = 1.0f / spd;
            float dirX = vx * invSpd;
            float dirY = vy * invSpd;
            float steerX = 0.0f, steerY = 0.0f;
            if (FireMainThreadWhiskers(Vec3{ px, py, pz }, dirX, dirY, steerX, steerY)) {
                // BUG-020: Never steer toward the "clear" road side when avoiding a building/lamppost!
                float roadX = 0.0f, roadY = 0.0f, swX = 0.0f, swY = 0.0f;
                bool allowSteer = true;
                if (TryGetNearestRoadAndSidewalkXY(px, py, pz, 35.0f, roadX, roadY, swX, swY)) {
                    float toRoadX = roadX - swX;
                    float toRoadY = roadY - swY;
                    if ((steerX * toRoadX + steerY * toRoadY) > (dirX * toRoadX + dirY * toRoadY)) {
                        allowSteer = false; // Reject steer that angles outward into the street
                    }
                }
                if (allowSteer) {
                    SafeWriteData(ped + CPED_OFFSET_MOVESPEED,     steerX * spd);
                    SafeWriteData(ped + CPED_OFFSET_MOVESPEED + 4, steerY * spd);
                }
            }
            whiskerProbesThisTick++;
        }
    }

    // Fires real CWorld::ProcessLineOfSight +-30 deg whisker rays and steers away from blocked side
    bool FireMainThreadWhiskers(const Vec3& origin, float dirX, float dirY, float& outSteerX, float& outSteerY) {
        outSteerX = dirX;
        outSteerY = dirY;
        if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z) ||
            !std::isfinite(dirX) || !std::isfinite(dirY)) {
            return false;
        }
        auto losFn = reinterpret_cast<ProcessLosFn>(g_isVersion11 ? GTA3Engine::ADDR_PROCESS_LOS_V11 : GTA3Engine::ADDR_PROCESS_LOS_V10);
        constexpr float RANGE = 3.0f;
        constexpr float COS30 = 0.8660254f;
        constexpr float SIN30 = 0.5f;

        Vec3 leftTarget  = { origin.x + (dirX * COS30 - dirY * SIN30) * RANGE, origin.y + (dirX * SIN30 + dirY * COS30) * RANGE, origin.z + 0.5f };
        Vec3 rightTarget = { origin.x + (dirX * COS30 + dirY * SIN30) * RANGE, origin.y + (-dirX * SIN30 + dirY * COS30) * RANGE, origin.z + 0.5f };
        Vec3 rayStart    = { origin.x, origin.y, origin.z + 0.5f };

        BYTE colBuf[128] = {};
        void* hitEnt = nullptr;
        bool leftHit  = losFn(rayStart, leftTarget,  colBuf, hitEnt, true, true, false, true, false, false, false);
        bool rightHit = losFn(rayStart, rightTarget, colBuf, hitEnt, true, true, false, true, false, false, false);
        g_realLosRaycasts += 2;

        if (leftHit != rightHit) {
            // Turn 30 deg toward the clear side
            float sinTurn = leftHit ? -SIN30 : SIN30;
            outSteerX = dirX * COS30 - dirY * sinTurn;
            outSteerY = dirX * sinTurn + dirY * COS30;
            g_realLosSteers++;
            return true;
        }
        return false;
    }

#ifndef LIBERTYLIFE_NO_TELEMETRY
    // Live 3D Ped Brain & Despawn Tracer (DevBuild only, capped at 10 MB)
    struct BrainTraceLog {
        std::ofstream file;
        size_t bytesWritten = 0;
        bool initialized = false;
        void Append(const std::string& line) {
            constexpr size_t MAX_TRACE_BYTES = 10ULL * 1024ULL * 1024ULL;
            if (bytesWritten >= MAX_TRACE_BYTES) return;
            if (!initialized) {
                initialized = true;
                char modBuf[MAX_PATH] = {};
                std::string dir;
                if (GetModuleFileNameA(nullptr, modBuf, MAX_PATH)) {
                    std::string s(modBuf);
                    size_t sl = s.find_last_of("\\/");
                    if (sl != std::string::npos) dir = s.substr(0, sl + 1);
                }
                file.open(dir + "LibertyLife_PedBrainTrace.log", std::ios::trunc);
                if (file.is_open()) {
                    const char* hdr = "=== LIBERTYLIFE 3D PED BRAIN & DESPAWN TRACE ===\n";
                    file << hdr;
                    bytesWritten += std::strlen(hdr);
                }
            }
            if (file.is_open()) {
                file << line << "\n";
                bytesWritten += line.size() + 1;
                file.flush();
            }
        }
    };
    BrainTraceLog g_brainTrace;

    void SampleLivePedBrains(float camX, float camY) {
        uintptr_t poolPtrAddr = g_isVersion11 ? GTA3Engine::ADDR_PED_POOL_V11 : GTA3Engine::ADDR_PED_POOL_V10;
        uintptr_t poolPtr = 0;
        if (!SafeReadMemory(poolPtrAddr, poolPtr) || poolPtr == 0) return;
        uintptr_t objectsBase = 0, byteMapBase = 0;
        int32_t poolSize = 0;
        if (!SafeReadMemory(poolPtr + 0x0, objectsBase) || objectsBase == 0 ||
            !SafeReadMemory(poolPtr + 0x4, byteMapBase) || byteMapBase == 0 ||
            !SafeReadMemory(poolPtr + 0x8, poolSize) || poolSize <= 0 || poolSize > 512) {
            return;
        }
        std::ostringstream oss;
        oss << "[BRAIN_TICK @" << std::fixed << std::setprecision(1) << camX << "," << camY
            << " occ=" << g_cachedOccupiedPedSlots << "]";
        int sampled = 0;
        for (int32_t i = 1; i < poolSize && sampled < 8; ++i) {
            uint8_t flags = 0x80;
            if (!SafeReadMemory(byteMapBase + static_cast<uintptr_t>(i), flags) || (flags & 0x80) != 0) continue;
            uintptr_t ped = objectsBase + static_cast<uintptr_t>(i) * CPED_STRIDE;
            uint8_t inVeh = 1, f15a = 0;
            int32_t pType = -1, pState = -1, obj = -1;
            int16_t mId = -1;
            float px = 0.0f, py = 0.0f, pz = 0.0f, vx = 0.0f, vy = 0.0f;
            if (!SafeReadMemory(ped + CPED_OFFSET_IN_VEHICLE, inVeh) || inVeh != 0) continue;
            if (!SafeReadMemory(ped + CPED_OFFSET_PED_TYPE, pType) || !IsCurbSafePedType(pType)) continue;
            SafeReadMemory(ped + CPED_OFFSET_MODEL_IDX, mId);
            SafeReadMemory(ped + CPED_OFFSET_PED_STATE, pState);
            SafeReadMemory(ped + CPED_OFFSET_OBJECTIVE, obj);
            SafeReadMemory(ped + CPED_OFFSET_FLAGS_15A, f15a);
            SafeReadMemory(ped + CPED_OFFSET_POS, px);
            SafeReadMemory(ped + CPED_OFFSET_POS + 4, py);
            SafeReadMemory(ped + CPED_OFFSET_POS + 8, pz);
            SafeReadMemory(ped + CPED_OFFSET_MOVESPEED, vx);
            SafeReadMemory(ped + CPED_OFFSET_MOVESPEED + 4, vy);
            float dist = std::sqrt((px - camX) * (px - camX) + (py - camY) * (py - camY));
            float spd  = std::sqrt(vx * vx + vy * vy);
            oss << "\n  slot=" << i << " ptr=0x" << std::hex << ped << std::dec
                << " mdl=" << mId << " type=" << pType
                << " state=" << pState << " obj=" << obj
                << " f15a=0x" << std::hex << static_cast<int>(f15a) << std::dec
                << " dist=" << dist << " pos=(" << px << "," << py << "," << pz << ")"
                << " spd=" << spd;
            ++sampled;
        }
        g_brainTrace.Append(oss.str());
    }
#endif

    uint32_t CountOccupiedPedPoolSlots();

    void RefreshPedPoolBounds() {
        uintptr_t poolPtrAddr = g_isVersion11 ? GTA3Engine::ADDR_PED_POOL_V11 : GTA3Engine::ADDR_PED_POOL_V10;
        uintptr_t poolPtr = 0;
        if (!SafeReadMemory(poolPtrAddr, poolPtr) || poolPtr == 0) return;
        uintptr_t objectsBase = 0;
        int32_t poolSize = 0;
        if (SafeReadMemory(poolPtr + 0x0, objectsBase) && objectsBase != 0 &&
            SafeReadMemory(poolPtr + 0x8, poolSize) && poolSize > 0 && poolSize <= 512) {
            g_pedPoolObjectsBase = objectsBase;
            g_pedPoolObjectsEnd  = objectsBase + static_cast<uintptr_t>(poolSize) * CPED_STRIDE;
        }
        g_cachedOccupiedPedSlots = CountOccupiedPedPoolSlots();
        float cx = 0.0f, cy = 0.0f;
        if (SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_X, cx) && SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_Y, cy) &&
            (cx != 0.0f || cy != 0.0f)) {
            g_cachedCamX = cx;
            g_cachedCamY = cy;
        }
    }

    uint32_t CountOccupiedPedPoolSlots() {
        uintptr_t poolPtrAddr = g_isVersion11 ? GTA3Engine::ADDR_PED_POOL_V11 : GTA3Engine::ADDR_PED_POOL_V10;
        uintptr_t poolPtr = 0;
        if (!SafeReadMemory(poolPtrAddr, poolPtr) || poolPtr == 0) return 999;
        uintptr_t byteMapBase = 0;
        int32_t poolSize = 0;
        if (!SafeReadMemory(poolPtr + 0x4, byteMapBase) || byteMapBase == 0 ||
            !SafeReadMemory(poolPtr + 0x8, poolSize) || poolSize <= 0 || poolSize > 512) {
            return 999;
        }
        uint32_t used = 0;
        for (int32_t i = 0; i < poolSize; ++i) {
            uint8_t flags = 0x80;
            if (SafeReadMemory(byteMapBase + static_cast<uintptr_t>(i), flags) && (flags & 0x80) == 0) {
                ++used;
            }
        }
        return used;
    }

    void* __cdecl Hooked_AddPed(int pedType, uint32_t modelIndex, const float* coors);
    void InstallRemovePedHook();
    void InstallAddPedHook();
    void InstallSetEvasiveDiveHook();
    void InstallVehicleGuardHook();

    void __cdecl Hooked_GameProcess() {
        RefreshPedPoolBounds();
#ifndef LIBERTYLIFE_NO_TELEMETRY
        CheckModelInfo1Integrity("BEFORE_ORIG_GAME_PROCESS");
#endif

        g_mainStage = "ORIG_GAME_PROCESS";
        if (g_origGameProcess) {
            g_origGameProcess();
        }
#ifndef LIBERTYLIFE_NO_TELEMETRY
        CheckModelInfo1Integrity("AFTER_ORIG_GAME_PROCESS");
#endif

        g_mainStage = "HOOK_INSTALL";
        // Install remaining gameplay detours safely on GTA III's main thread after load tick settles
        if (g_mainThreadTicks >= 2) {
            if (!g_removePedHooked) InstallRemovePedHook();
            if (!g_addPedHooked) InstallAddPedHook();
            if (!g_evasiveDiveHooked) InstallSetEvasiveDiveHook();
            if (!g_evasiveStepHooked) InstallSetEvasiveStepHook();
            if (!g_applyMoveSpeedHooked) InstallApplyMoveSpeedHook();
            if (!g_vehicleGuardHooked) InstallVehicleGuardHook();
            if (!g_chooseCarModelHooked) InstallChooseCarModelHook();
        }

        g_mainStage = "PENDING_OBJ";

        // Apply deferred on-foot objectives ONLY to peds not inside a vehicle (prevents drivers exiting cars)
        if (!g_pendingObjectives.empty()) {
            uintptr_t setObjAddr = g_isVersion11 ? GTA3Engine::ADDR_SET_OBJECTIVE_V11 : GTA3Engine::ADDR_SET_OBJECTIVE_V10;
            auto setObj = reinterpret_cast<SetObjectiveVecFn>(setObjAddr);
            for (const auto& item : g_pendingObjectives) {
                uint8_t inVehicle = 0;
                if (item.pPed != nullptr &&
                    SafeReadMemory(reinterpret_cast<uintptr_t>(item.pPed) + CPED_OFFSET_IN_VEHICLE, inVehicle) &&
                    inVehicle == 0) {
                    setObj(item.pPed, item.objective, item.dest);
                    g_addPedObjectivesSet++;
                }
            }
            g_pendingObjectives.clear();
        }
#ifndef LIBERTYLIFE_NO_TELEMETRY
        CheckModelInfo1Integrity("AFTER_PENDING_OBJ");
#endif

        // Main-thread 10 Hz simulation bridge (100 ms throttle)
        static DWORD s_lastMainTick = 0;
        DWORD now = GetTickCount();
        if ((now - s_lastMainTick) >= 100) {
            s_lastMainTick = now;
            g_mainThreadTicks++;

            // Safely probe sidewalk node & ped-heading +-30 deg LOS on main thread
            float camX = 0.0f, camY = 0.0f, camZ = 0.0f;
            if (SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_X, camX) &&
                SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_Y, camY) &&
                SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_Z, camZ) &&
                (camX != 0.0f || camY != 0.0f)) {
                void* thePaths = reinterpret_cast<void*>(g_isVersion11 ? GTA3Engine::ADDR_THE_PATHS_V11 : GTA3Engine::ADDR_THE_PATHS_V10);
                auto findNode = reinterpret_cast<FindNodeClosestFn>(GTA3Engine::ADDR_FIND_NODE_CLOSEST);
                int nodeIdx = findNode(thePaths, Vec3{ camX, camY, camZ }, 1, 50.0f, false, false);
                if (nodeIdx >= 0) {
                    g_sidewalkSnaps++;
                }
                g_mainStage = "CURB_POOL_ENTER";
                EvaluateLivePedWhiskers(camX, camY);
                SyncLive3DBuses(camX, camY);
#ifndef LIBERTYLIFE_NO_TELEMETRY
                if ((g_mainThreadTicks % 5) == 0) {
                    SampleLivePedBrains(camX, camY);
                }
                CheckModelInfo1Integrity("AFTER_WHISKERS_BUSES");
#endif

                // Materialize FootpathDB directly from GTA III's live ThePaths graph once after LoadGame settles
                if (!g_footpathDBBuilt && g_mainThreadTicks >= 3) {
                    auto& core = LibertyLifeCore::Instance();
                    uintptr_t pathsPtr = reinterpret_cast<uintptr_t>(thePaths);
                    if (core.GetFootpathDB().BuildFromMemory(pathsPtr)) {
                        g_footpathDBBuilt = true;
                        core.GetFootpathDB().PurgeLiveJaywalkLinks(pathsPtr);
                        char modBuf[MAX_PATH] = {};
                        if (GetModuleFileNameA(nullptr, modBuf, MAX_PATH)) {
                            std::string exePath(modBuf);
                            size_t sl = exePath.find_last_of("\\/");
                            std::string dir = (sl != std::string::npos) ? exePath.substr(0, sl + 1) : "";
                            core.GetFootpathDB().SaveToCSV(dir + "LibertyLife_FootpathDB.csv");
                        }
                    }
                }
#ifndef LIBERTYLIFE_NO_TELEMETRY
                CheckModelInfo1Integrity("AFTER_FOOTPATH_DB");
#endif

                // Materialize at most 1 reconstituted 2D->3D ghost ped every 500ms (prevents node-stacking & mid-air spawns)
                if (g_mainThreadTicks >= 5 && (g_mainThreadTicks % 5) == 0 && g_addPedHooked && g_cachedOccupiedPedSlots < 75) {
                    std::vector<GhostPedestrian16> batch;
                    {
                        std::lock_guard<std::mutex> slock(g_ghostSpawnMutex);
                        if (!g_pendingGhostSpawns.empty()) {
                            batch.push_back(g_pendingGhostSpawns.front());
                            g_pendingGhostSpawns.erase(g_pendingGhostSpawns.begin());
                        }
                    }
                    // Helper: check if any existing ped is within 8m of (sx, sy) so we never stack peds on heads
                    auto isSpotOccupied = [&](float tx, float ty) -> bool {
                        if (g_pedPoolObjectsBase == 0 || g_pedPoolObjectsEnd <= g_pedPoolObjectsBase) return false;
                        for (uintptr_t p = g_pedPoolObjectsBase; p < g_pedPoolObjectsEnd; p += CPED_STRIDE) {
                            float ex = 0.0f, ey = 0.0f;
                            int32_t eState = 0;
                            if (SafeReadMemory(p + CPED_OFFSET_PED_STATE, eState) && eState != 0 &&
                                SafeReadMemory(p + CPED_OFFSET_POS, ex) && SafeReadMemory(p + CPED_OFFSET_POS + 4, ey)) {
                                float edx = ex - tx, edy = ey - ty;
                                if ((edx * edx + edy * edy) < (8.0f * 8.0f)) return true;
                            }
                        }
                        return false;
                    };
                    for (const auto& gp : batch) {
                        float gx = DecompressCoord(gp.currentX);
                        float gy = DecompressCoord(gp.currentY);
                        int swNode = findNode(thePaths, Vec3{ gx, gy, camZ }, 1, 45.0f, false, false);
                        if (swNode >= 0 && swNode < 4930) {
                            uintptr_t swAddr = reinterpret_cast<uintptr_t>(thePaths) + static_cast<uintptr_t>(swNode) * 0x20u;
                            float sx = 0.0f, sy = 0.0f, sz = 0.0f;
                            if (SafeReadMemory(swAddr, sx) && SafeReadMemory(swAddr + 4, sy) && SafeReadMemory(swAddr + 8, sz)) {
                                // Never pop 2D->3D peds into thin air right in front of the player (< 45m) or stack on an existing ped
                                float sdx = sx - camX, sdy = sy - camY;
                                if ((sdx * sdx + sdy * sdy) < (45.0f * 45.0f) || std::abs(sz - camZ) > 12.0f || isSpotOccupied(sx, sy)) {
                                    continue;
                                }

                                // Snap exact sidewalk surface Z via downward ProcessLineOfSight + 1.05m ped center-of-mass offset
                                float groundZ = sz;
                                auto losFn = reinterpret_cast<ProcessLosFn>(
                                    g_isVersion11 ? GTA3Engine::ADDR_PROCESS_LOS_V11 : GTA3Engine::ADDR_PROCESS_LOS_V10);
                                BYTE colBuf[128] = {};
                                void* hitEnt = nullptr;
                                Vec3 rayTop{ sx, sy, sz + 3.0f };
                                Vec3 rayBot{ sx, sy, sz - 3.0f };
                                if (losFn(rayTop, rayBot, colBuf, hitEnt, true, false, false, true, false, false, false)) {
                                    float hitZ = sz;
                                    std::memcpy(&hitZ, colBuf + 8, sizeof(float)); // CColPoint::m_vecPoint.z (+0x08)
                                    if (std::isfinite(hitZ) && std::abs(hitZ - sz) <= 3.0f) {
                                        groundZ = hitZ;
                                    }
                                }

                                // Verified default.ide: 34=female01 (CIVFEMALE), 7=male01 (CIVMALE) (never spawn Mafia 10 as pedType 5!)
                                bool wantFemale = (gp.archetypeID == ARCHETYPE_CIVILIAN_FEMALE || gp.archetypeID == ARCHETYPE_NIGHTCLUBBER);
                                uint32_t modelId = wantFemale ? 34u : 7u;
                                int pedType = wantFemale ? 5 : 4;
                                if (!IsModelLoadedInStreaming(modelId) && wantFemale && IsModelLoadedInStreaming(7u)) {
                                    modelId = 7u;
                                    pedType = 4;
                                }
                                if (IsModelLoadedInStreaming(modelId)) {
                                    float coors[3] = { sx, sy, groundZ + 1.05f };
                                    void* pNew = Hooked_AddPed(pedType, modelId, coors);
                                    if (pNew != nullptr) {
                                        g_reconstituted3DSpawned++;
                                        // Give reconstituted ped a safe FootpathDB walk objective so it doesn't stand frozen (state=1, obj=0)
                                        auto& fpdb = LibertyLifeCore::Instance().GetFootpathDB();
                                        const FootpathNode* fn = fpdb.GetNode(swNode);
                                        if (fn) {
                                            for (const auto& edge : fn->edges) {
                                                if (edge.type == LINK_SIDEWALK) {
                                                    const FootpathNode* dst = fpdb.GetNode(edge.targetNodeId);
                                                    if (dst) {
                                                        g_pendingObjectives.push_back({ pNew, GTA3Engine::OBJECTIVE_GOTO_AREA_ON_FOOT, Vec3{ dst->x, dst->y, dst->z } });
                                                        break;
                                                    }
                                                }
                                            }
                                        }
#ifndef LIBERTYLIFE_NO_TELEMETRY
                                        std::ostringstream soss;
                                        soss << "[SPAWN_3D] ptr=0x" << std::hex << reinterpret_cast<uintptr_t>(pNew) << std::dec
                                             << " mdl=" << modelId << " type=" << pedType
                                             << " swNode=" << swNode
                                             << " pos=(" << std::fixed << std::setprecision(1) << sx << "," << sy << "," << (groundZ + 1.05f) << ")";
                                        g_brainTrace.Append(soss.str());
#endif
                                    }
                                }
                            }
                        }
                    }
                }
#ifndef LIBERTYLIFE_NO_TELEMETRY
                CheckModelInfo1Integrity("AFTER_RECONSTITUTE_3D");
#endif
                g_mainStage = "CURB_POOL_EXIT";

                // Render F9 Telemetry HUD in-game only after user presses F9 (and not while F10 Debug Menu is open)
                static bool s_prevHudVisible = TelemetryHUD::Instance().IsVisible();
                static bool s_userEnabledHud = false;
                static DWORD s_lastHudPushMs = 0;
                bool hudVisible = TelemetryHUD::Instance().IsVisible();
                if (hudVisible != s_prevHudVisible) {
                    s_userEnabledHud = hudVisible;
                    s_prevHudVisible = hudVisible;
                }
#ifndef LIBERTYLIFE_NO_TELEMETRY
                bool f10Open = DebugMenu::Instance().IsVisible();
#else
                bool f10Open = false;
#endif
                if (!f10Open && g_mainThreadTicks >= 5 && s_userEnabledHud && hudVisible && (now - s_lastHudPushMs) >= 3000) {
                    s_lastHudPushMs = now;
                    std::string hudAscii;
                    {
                        std::lock_guard<std::mutex> hlock(g_hudCacheMutex);
                        hudAscii = g_cachedHudText;
                    }
                    if (!hudAscii.empty()) {
                        // Strip ~x~ color tokens to avoid CFont 0x005019C6 token parser hangs
                        std::wstring hudWide;
                        hudWide.reserve(128);
                        for (size_t k = 0; k < hudAscii.size() && hudWide.size() < 110; ++k) {
                            char ch = hudAscii[k];
                            if (ch == '~') {
                                size_t closePos = hudAscii.find('~', k + 1);
                                if (closePos != std::string::npos && (closePos - k) <= 3) {
                                    k = closePos;
                                    continue;
                                }
                                continue;
                            }
                            if (ch == '\n') {
                                hudWide += L" | ";
                            } else {
                                hudWide.push_back(static_cast<wchar_t>(static_cast<unsigned char>(ch)));
                            }
                        }
                        if (!hudWide.empty()) {
                            auto setHelp = reinterpret_cast<SetHelpMsgFn>(
                                g_isVersion11 ? GTA3Engine::ADDR_SET_HELP_MSG_V11 : GTA3Engine::ADDR_SET_HELP_MSG_V10);
                            setHelp(const_cast<wchar_t*>(hudWide.c_str()), true, false);
                        }
                    }
                } else if (!hudVisible && s_userEnabledHud) {
                    s_userEnabledHud = false;
                    wchar_t emptyMsg[2] = L"";
                    auto setHelp = reinterpret_cast<SetHelpMsgFn>(
                        g_isVersion11 ? GTA3Engine::ADDR_SET_HELP_MSG_V11 : GTA3Engine::ADDR_SET_HELP_MSG_V10);
                    setHelp(emptyMsg, true, false);
                }

#ifndef LIBERTYLIFE_NO_TELEMETRY
                // Render in-game F10 Debug Menu via CHud::SetHelpMessage (works in exclusive fullscreen)
                static std::string s_prevDbgLine;
                static DWORD s_lastDbgPushMs = 0;
                if (g_mainThreadTicks >= 5 && DebugMenu::Instance().IsVisible()) {
                    std::string dbgLine = DebugMenu::Instance().GetInGameHudLine();
                    if (!dbgLine.empty() && (dbgLine != s_prevDbgLine || (now - s_lastDbgPushMs) >= 2500)) {
                        s_prevDbgLine = dbgLine;
                        s_lastDbgPushMs = now;
                        std::wstring dbgWide(dbgLine.begin(), dbgLine.end());
                        if (dbgWide.size() > 110) dbgWide.resize(110);
                        auto setHelp = reinterpret_cast<SetHelpMsgFn>(
                            g_isVersion11 ? GTA3Engine::ADDR_SET_HELP_MSG_V11 : GTA3Engine::ADDR_SET_HELP_MSG_V10);
                        setHelp(const_cast<wchar_t*>(dbgWide.c_str()), true, false);
                    }
                } else if (!s_prevDbgLine.empty()) {
                    s_prevDbgLine.clear();
                    wchar_t emptyMsg[2] = L"";
                    auto setHelp = reinterpret_cast<SetHelpMsgFn>(
                        g_isVersion11 ? GTA3Engine::ADDR_SET_HELP_MSG_V11 : GTA3Engine::ADDR_SET_HELP_MSG_V10);
                    setHelp(emptyMsg, true, false);
                }
#endif
            }
        }
        g_mainStage = "FRAME_DONE";
    }

    void InstallGameProcessHook() {
        if (g_gameProcessHooked) return;
        ResolveGTA3VersionAddresses();
        if (g_resolvedMaxPedsAddr == 0) return;

        uintptr_t targetAddr = g_isVersion11 ? GTA3Engine::ADDR_GAME_PROCESS_V11 : GTA3Engine::ADDR_GAME_PROCESS_V10;
        BYTE pro[5] = {};
        for (int i = 0; i < 5; ++i) {
            if (!SafeReadMemory(targetAddr + i, pro[i])) return;
        }
        // CGame::Process starts with a 5-byte relative CALL (E8 rel32) -> relocate target!
        if (pro[0] != 0xE8) return;

        int32_t origRel = 0;
        std::memcpy(&origRel, &pro[1], 4);
        uintptr_t origCallTarget = (targetAddr + 5) + origRel;

        BYTE* tramp = AllocTrampoline(24);
        if (!tramp) return;
        tramp[0] = 0xE8;
        int32_t newCallRel = static_cast<int32_t>(origCallTarget - (reinterpret_cast<uintptr_t>(tramp) + 5));
        std::memcpy(&tramp[1], &newCallRel, 4);

        tramp[5] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 5) - (reinterpret_cast<uintptr_t>(tramp) + 10));
        std::memcpy(&tramp[6], &jmpBackRel, 4);
        FlushInstructionCache(GetCurrentProcess(), tramp, 16);
        g_origGameProcess = reinterpret_cast<GameProcessFn>(static_cast<void*>(tramp));

        if (PatchDetourJump(targetAddr, reinterpret_cast<void*>(&Hooked_GameProcess), 5)) {
            g_gameProcessHooked = true;
        }
    }

    bool IsModelLoadedInStreaming(uint32_t modelId) {
        if (modelId >= 200) return false;
        uintptr_t baseArr = 0;
        if (!SafeReadMemory(GTA3Engine::ADDR_STREAMING_INFO_PTR, baseArr) || baseArr == 0) {
            return false;
        }
        uint8_t loadState = 0;
        if (!SafeReadMemory(baseArr + (modelId * 0x14u) + 0x08u, loadState)) {
            return false;
        }
        return (loadState == 1);
    }

    Vec3 ResolveScheduledDestination(IslandID island, SchedulePhase phase, uint64_t seq) {
        if (island == ISLAND_STAUNTON) {
            if (phase == PHASE_LUNCHTIME_DRIFT || phase == PHASE_DINNER_DRIFT) {
                return { 100.0f, -400.0f, 28.0f }; // Bedford Point Plaza
            }
            return { 250.0f, -1200.0f, 22.0f }; // Torrington Financial Plaza
        }
        if (island == ISLAND_SHORESIDE) {
            return { -900.0f, 100.0f, 30.0f };
        }
        // Portland flows:
        if (phase == PHASE_COMMUTE_MORNING || phase == PHASE_WORK_MORNING || phase == PHASE_WORK_AFTERNOON) {
            return (seq % 2 == 0) ? Vec3{ 1250.0f, -800.0f, 15.0f } : Vec3{ 1400.0f, -650.0f, 14.0f }; // Portland Harbor Docks
        }
        if (phase == PHASE_LUNCHTIME_DRIFT || phase == PHASE_DINNER_DRIFT) {
            return (seq % 2 == 0) ? Vec3{ 950.0f, -700.0f, 16.0f } : Vec3{ 1050.0f, -800.0f, 15.0f }; // Chinatown
        }
        if (phase == PHASE_EVENING_EGRESS) {
            return (seq % 2 == 0) ? Vec3{ 1300.0f, -450.0f, 40.0f } : Vec3{ 900.0f, -350.0f, 25.0f }; // Saint Mark's / Hepburn Heights
        }
        return { 850.0f, -600.0f, 18.0f }; // Red Light Promenade (night / weekend)
    }

    void* __cdecl Hooked_AddPed(int pedType, uint32_t modelIndex, const float* coors) {
        uint64_t seq = ++g_addPedCalls;

        // Convert 85% of GTA III on-foot AddToPopulation gangster spawns (pedType 7..15) into civilians
        // so hostile gang districts (Saint Mark's, Chinatown, etc.) stay enterable
        if (g_isVersion11 &&
            _ReturnAddress() == reinterpret_cast<void*>(GTA3Engine::ADDR_ADD_TO_POP_ADD_PED_RET_V11) &&
            pedType >= 7 && pedType <= 15 && (seq % 100) < 85) {
            bool makeFemale = (seq % 2 == 1);
            if (makeFemale && IsModelLoadedInStreaming(34u)) {
                pedType = 5;
                modelIndex = 34u;
            } else {
                pedType = 4;
                modelIndex = 7u;
            }
            g_gangsConverted++;
        }

        bool isAmbientCiv = (pedType == 4 || pedType == 5);
        SchedulePhase phase = PHASE_COMMUTE_MORNING;
        IslandID island = ISLAND_PORTLAND;

        if (isAmbientCiv && coors != nullptr) {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            if (SafeReadMemory(reinterpret_cast<uintptr_t>(coors), x) &&
                SafeReadMemory(reinterpret_cast<uintptr_t>(coors) + 4, y) &&
                SafeReadMemory(reinterpret_cast<uintptr_t>(coors) + 8, z)) {
                int32_t scheduledModel = -1;
                {
                    std::lock_guard<std::recursive_mutex> lock(g_coreMutex);
                    auto& core = LibertyLifeCore::Instance();
                    DistrictID dist = core.GetDistricts().GetDistrictID(x, y, z);
                    phase = core.GetScheduler().GetCurrentPhase();
                    island = DetectActiveIsland(x, y);

                    GhostPedestrian16 ghost{};
                    ghost.archetypeID = (pedType == 5) ? ARCHETYPE_CIVILIAN_FEMALE : ARCHETYPE_CIVILIAN_MALE;
                    scheduledModel = ArchetypeSpawner::ResolveScheduledModel(ghost, dist, phase, static_cast<uint32_t>(seq));
                }

                // Only swap model if gender matches pedType (4=male, 5=female); stream variety models gently (max 1 req/150ms)
                static DWORD s_lastModelReqMs = 0;
                bool pedIsFemale = (pedType == 5);
                bool modelIsFemale = ArchetypeSpawner::IsFemaleModel(scheduledModel);
                if (scheduledModel > 0 && modelIsFemale == pedIsFemale) {
                    if (IsModelLoadedInStreaming(static_cast<uint32_t>(scheduledModel))) {
                        modelIndex = static_cast<uint32_t>(scheduledModel);
                        g_addPedOverridden++;
                    } else if (g_isVersion11) {
                        DWORD reqNow = GetTickCount();
                        if ((reqNow - s_lastModelReqMs) >= 150) {
                            s_lastModelReqMs = reqNow;
                            auto reqFn = reinterpret_cast<RequestModelFn>(GTA3Engine::ADDR_REQUEST_MODEL_V11);
                            reqFn(scheduledModel, 0);
                        }
                    }
                }
            }
        }

        void* pSpawnedPed = g_origAddPed ? g_origAddPed(pedType, modelIndex, coors) : nullptr;

        // 35% Working Class get steered toward scheduled destination hubs (65% follow GTA III sidewalk path graph cleanly)
        if (pSpawnedPed != nullptr && isAmbientCiv && (seq % 100) < 35) {
            if (g_pendingObjectives.size() < 256) {
                Vec3 dest = ResolveScheduledDestination(island, phase, seq);
                int objType = GTA3Engine::OBJECTIVE_GOTO_AREA_ON_FOOT;
                float px = 0.0f, py = 0.0f, pz = 0.0f;
                uintptr_t pedBase = reinterpret_cast<uintptr_t>(pSpawnedPed);
                if (SafeReadMemory(pedBase + CPED_OFFSET_POS, px) &&
                    SafeReadMemory(pedBase + CPED_OFFSET_POS + 4, py) &&
                    SafeReadMemory(pedBase + CPED_OFFSET_POS + 8, pz)) {
                    bool pushObj = false;
                    if (LibertyLifeCore::Instance().GetCityEvents().IsInNightlifeClusterZone(px, py, island, phase)) {
                        objType = 1; // OBJECTIVE_WAIT_ON_FOOT: loiter/cluster outside clubs & diners
                        dest = Vec3{ px, py, pz };
                        pushObj = true;
                    } else if (!LibertyLifeCore::Instance().GetDistricts().IsPointInCrosswalkGate(px, py, pz)) {
                        // Only issue GOTO_AREA_ON_FOOT if FootpathDB verifies a safe same-sidewalk step (no straight-line fallback across roads!)
                        float stepX = 0.0f, stepY = 0.0f, stepZ = 0.0f;
                        auto& fpdb = LibertyLifeCore::Instance().GetFootpathDB();
                        if (fpdb.IsBuilt() && fpdb.ResolveSafeDestinationStep(px, py, dest.x, dest.y, stepX, stepY, stepZ)) {
                            dest = Vec3{ stepX, stepY, stepZ };
                            pushObj = true;
                        }
                    }
                    if (pushObj) {
                        g_pendingObjectives.push_back({ pSpawnedPed, objType, dest });
                    }
                }
            }
        }

        return pSpawnedPed;
    }

    void InstallAddPedHook() {
        if (g_addPedHooked) return;
        ResolveGTA3VersionAddresses();
        if (g_resolvedMaxPedsAddr == 0) return;

        uintptr_t targetAddr = g_isVersion11 ? GTA3Engine::ADDR_ADD_PED_V11 : GTA3Engine::ADDR_ADD_PED_V10;
        // Verify exact 7-byte prologue: 53 56 57 55 83 EC 58
        BYTE pro[7] = {};
        for (int i = 0; i < 7; ++i) {
            if (!SafeReadMemory(targetAddr + i, pro[i])) return;
        }
        if (pro[0] != 0x53 || pro[1] != 0x56 || pro[2] != 0x57 || pro[3] != 0x55 || pro[4] != 0x83) {
            return;
        }

        BYTE* tramp = AllocTrampoline(24);
        if (!tramp) return;
        std::memcpy(tramp, reinterpret_cast<void*>(targetAddr), 7);
        tramp[7] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 7) - (reinterpret_cast<uintptr_t>(tramp) + 12));
        std::memcpy(&tramp[8], &jmpBackRel, 4);
        FlushInstructionCache(GetCurrentProcess(), tramp, 16);
        g_origAddPed = reinterpret_cast<AddPedFn>(static_cast<void*>(tramp));

        if (PatchDetourJump(targetAddr, reinterpret_cast<void*>(&Hooked_AddPed), 7)) {
            g_addPedHooked = true;
        }
    }

    void __cdecl Hooked_RemovePed(void* pPed) {
        if (pPed) {
            // 360-degree radius persistence: block GTA III's 2001 camera-cone despawner (0x004F4426) within 115m
            if (g_isVersion11 && _ReturnAddress() == reinterpret_cast<void*>(GTA3Engine::ADDR_MANAGE_POP_REMOVE_RET_V11)) {
                uintptr_t base = reinterpret_cast<uintptr_t>(pPed);
                const bool inPoolBounds = (g_pedPoolObjectsBase != 0 && base >= g_pedPoolObjectsBase && base < g_pedPoolObjectsEnd &&
                                           ((base - g_pedPoolObjectsBase) % CPED_STRIDE) == 0);
                uint8_t flags15A = 0x80;
                uint8_t inVehicle = 1;
                int32_t pedType = -1;
                int32_t pedState = 0;
                float px = 0.0f, py = 0.0f;
                if (inPoolBounds && (g_cachedCamX != 0.0f || g_cachedCamY != 0.0f) &&
                    SafeReadMemory(base + CPED_OFFSET_FLAGS_15A, flags15A) &&
                    SafeReadMemory(base + CPED_OFFSET_IN_VEHICLE, inVehicle) && inVehicle == 0 &&
                    SafeReadMemory(base + CPED_OFFSET_PED_TYPE, pedType) && IsCurbSafePedType(pedType) &&
                    SafeReadMemory(base + CPED_OFFSET_PED_STATE, pedState) && pedState != 0x30 && pedState != 0x31 &&
                    SafeReadMemory(base + CPED_OFFSET_POS, px) && SafeReadMemory(base + CPED_OFFSET_POS + 4, py)) {
                    if (GTA3Engine::ShouldRetainPedIn360Radius(px - g_cachedCamX, py - g_cachedCamY, g_cachedOccupiedPedSlots)) {
                        if ((flags15A & 0x80) != 0) {
                            SafeWriteData(base + CPED_OFFSET_FLAGS_15A, static_cast<uint8_t>(flags15A & 0x7F)); // Cancel fade-out flag
                        }
                        g_behindCamRetained++;
                        return; // Keep alive behind camera inside 360° 115m bubble!
                    }
#ifndef LIBERTYLIFE_NO_TELEMETRY
                    static uint32_t s_despawnLogCount = 0;
                    if ((++s_despawnLogCount % 5) == 1) {
                        std::ostringstream doss;
                        doss << "[DESPAWN_RELEASE] ret=0x4F4426 ptr=0x" << std::hex << base << std::dec
                             << " dist=" << std::fixed << std::setprecision(1)
                             << std::sqrt((px - g_cachedCamX) * (px - g_cachedCamX) + (py - g_cachedCamY) * (py - g_cachedCamY))
                             << " occ=" << g_cachedOccupiedPedSlots
                             << " f15a=0x" << std::hex << static_cast<int>(flags15A) << std::dec
                             << " state=" << pedState;
                        g_brainTrace.Append(doss.str());
                    }
#endif
                }
#ifndef LIBERTYLIFE_NO_TELEMETRY
                else if (inPoolBounds && SafeReadMemory(base + CPED_OFFSET_PED_TYPE, pedType) && IsCurbSafePedType(pedType)) {
                    static uint32_t s_skipLogCount = 0;
                    if ((++s_skipLogCount % 5) == 1) {
                        SafeReadMemory(base + CPED_OFFSET_FLAGS_15A, flags15A);
                        SafeReadMemory(base + CPED_OFFSET_PED_STATE, pedState);
                        SafeReadMemory(base + CPED_OFFSET_IN_VEHICLE, inVehicle);
                        std::ostringstream doss;
                        doss << "[DESPAWN_FADE_OR_DEAD] ret=0x4F4426 ptr=0x" << std::hex << base << std::dec
                             << " inVeh=" << static_cast<int>(inVehicle)
                             << " f15a=0x" << std::hex << static_cast<int>(flags15A) << std::dec
                             << " state=" << pedState << " occ=" << g_cachedOccupiedPedSlots;
                        g_brainTrace.Append(doss.str());
                    }
                }
#endif
            }
#ifndef LIBERTYLIFE_NO_TELEMETRY
            else {
                uintptr_t base = reinterpret_cast<uintptr_t>(pPed);
                int32_t pedType = -1;
                uint8_t inVeh = 1;
                if (SafeReadMemory(base + CPED_OFFSET_PED_TYPE, pedType) && IsCurbSafePedType(pedType) &&
                    SafeReadMemory(base + CPED_OFFSET_IN_VEHICLE, inVeh) && inVeh == 0) {
                    static uint32_t s_otherLog = 0;
                    if ((++s_otherLog % 5) == 1) {
                        std::ostringstream doss;
                        doss << "[DESPAWN_OTHER_CALLER] ret=0x" << std::hex << reinterpret_cast<uintptr_t>(_ReturnAddress())
                             << " ptr=0x" << base << std::dec << " occ=" << g_cachedOccupiedPedSlots;
                        g_brainTrace.Append(doss.str());
                    }
                }
            }
#endif
            for (size_t i = 0; i < g_pendingObjectives.size();) {
                if (g_pendingObjectives[i].pPed == pPed) {
                    g_pendingObjectives[i] = g_pendingObjectives.back();
                    g_pendingObjectives.pop_back();
                } else {
                    ++i;
                }
            }
            float x = 0.0f, y = 0.0f;
            int32_t pedType = 4;
            uintptr_t base = reinterpret_cast<uintptr_t>(pPed);
            SafeReadMemory(base + CPED_OFFSET_PED_TYPE, pedType);
            if (SafeReadMemory(base + CPED_OFFSET_POS, x) && SafeReadMemory(base + CPED_OFFSET_POS + 4, y)) {
                if (x >= -2048.0f && x <= 2048.0f && y >= -2048.0f && y <= 2048.0f) {
                    std::lock_guard<std::recursive_mutex> lock(g_coreMutex);
                    auto& core = LibertyLifeCore::Instance();
                    uint8_t arch = (pedType == 5) ? ARCHETYPE_CIVILIAN_FEMALE : ARCHETYPE_CIVILIAN_MALE;
                    const auto islandNodes = core.GetDistricts().GetWaypointsForIsland(core.GetActiveIsland());
                    uint16_t targetNode = !islandNodes.empty() ? islandNodes[0].id : 101;
                    core.GetGhostPool().DespawnAndStore(
                        x, y,
                        arch,
                        static_cast<uint8_t>(core.GetScheduler().GetCurrentPhase()),
                        targetNode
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
        ResolveGTA3VersionAddresses();
        if (g_resolvedMaxPedsAddr == 0) return;

        uintptr_t targetAddr = g_isVersion11 ? GTA3Engine::ADDR_REMOVE_PED_V11 : GTA3Engine::ADDR_REMOVE_PED_V10;
        BYTE b0 = 0;
        if (!SafeReadMemory(targetAddr, b0) || (b0 != 0x56 && b0 != 0x53 && b0 != 0x55 && b0 != 0x83)) {
            return;
        }

        BYTE* tramp = AllocTrampoline(24);
        if (!tramp) return;
        std::memcpy(tramp, reinterpret_cast<void*>(targetAddr), 5);
        tramp[5] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 5) - (reinterpret_cast<uintptr_t>(tramp) + 10));
        std::memcpy(&tramp[6], &jmpBackRel, 4);
        FlushInstructionCache(GetCurrentProcess(), tramp, 16);
        g_origRemovePed = reinterpret_cast<RemovePedFn>(static_cast<void*>(tramp));

        if (PatchDetourJump(targetAddr, reinterpret_cast<void*>(&Hooked_RemovePed), 5)) {
            g_removePedHooked = true;
        }
    }

    void ApplyDynamicPopulationCap(uint32_t targetLoad, float densityMultiplier) {
        ResolveGTA3VersionAddresses();
        float scaledLoad = static_cast<float>(targetLoad) * (densityMultiplier > 0.1f ? densityMultiplier : 1.0f);
        // Reserve headroom above the 80-slot behind-camera 360-deg retention cap so forward streets never starve
        int32_t maxPeds = static_cast<int32_t>(scaledLoad + 25.5f);
        if (maxPeds < 35) maxPeds = 35;
        if (maxPeds > 125) maxPeds = 125;

        if (g_resolvedMaxPedsAddr != 0) {
            SafeWriteMemory(g_resolvedMaxPedsAddr, maxPeds);
        }
        if (g_resolvedPedDensAddr != 0) {
            float mult = scaledLoad / 20.0f;
            if (mult < 0.8f) mult = 0.8f;
            if (mult > 6.0f) mult = 6.0f;
            SafeWriteMemory(g_resolvedPedDensAddr, mult);
        }
    }

    const char* LookupDistrictName2D(float x, float y, void* ctx) {
        auto* mgr = static_cast<const SpatialDistrictManager*>(ctx);
        if (!mgr) return nullptr;
        const AABB3D* d = mgr->FindDistrictByPoint2D(x, y);
        return d ? d->name : nullptr;
    }

    std::string GetIslandDBPath(const std::string& baseDir, IslandID island) {
        switch (island) {
        case ISLAND_PORTLAND:  return baseDir + "LibertyLife_2DPedDB_Portland.bin";
        case ISLAND_STAUNTON:  return baseDir + "LibertyLife_2DPedDB_Staunton.bin";
        case ISLAND_SHORESIDE: return baseDir + "LibertyLife_2DPedDB_Shoreside.bin";
        default:               return baseDir + "LibertyLife_2DPedDB.bin";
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
    std::lock_guard<std::recursive_mutex> lock(g_coreMutex);
    if (m_initialized) return true;
    m_hModule = hModule;
    m_baseDir.clear();
    if (hModule != nullptr) {
        char modPath[MAX_PATH] = {};
        if (GetModuleFileNameA(hModule, modPath, MAX_PATH)) {
            std::string s(modPath);
            size_t pos = s.find_last_of("\\/");
            if (pos != std::string::npos) {
                m_baseDir = s.substr(0, pos + 1);
            }
        }
    }

    m_districtManager.InitializeDefaultDistricts();
    m_districtManager.InitializeStreetCorridors();
    m_districtManager.InitializeCrosswalkGates();
    m_busTransit.InitializeDefaultRoutes();
    m_cityEvents.Initialize();
#ifndef LIBERTYLIFE_NO_TELEMETRY
    DebugMenu::Instance().Start();
#endif

    size_t budgetTotal = m_config.island3DBudget + m_config.island2DBudget;
    size_t citizensToSeed = (budgetTotal > 0) ? budgetTotal : GhostPedestrianPool::ISLAND_TOTAL_BUDGET;
    if (!m_ghostPool.LoadFromDB(GetIslandDBPath(m_baseDir, m_activeIsland), m_activeIsland)) {
        m_ghostPool.InitializeDefaultCitizens(m_districtManager.GetWaypointsForIsland(m_activeIsland), citizensToSeed);
    }

    m_initialized = true;
    return true;
}

bool LibertyLifeCore::IsGameplayActive() const {
    return g_mainThreadTicks >= 5;
}

void LibertyLifeCore::Shutdown() {
    std::lock_guard<std::recursive_mutex> lock(g_coreMutex);
    if (!m_initialized) return;
    m_ghostPool.SaveToDB(GetIslandDBPath(m_baseDir, m_activeIsland), m_activeIsland);
    m_ghostPool.SaveToDB(m_baseDir + "LibertyLife_2DPedDB.bin", m_activeIsland);
    m_ghostPool.SaveToCSV(m_baseDir + "LibertyLife_2DPedDB.csv", m_activeIsland, &LookupDistrictName2D, &m_districtManager);
#ifndef LIBERTYLIFE_NO_TELEMETRY
    DebugMenu::Instance().Stop();
#endif
    m_initialized = false;
}

void LibertyLifeCore::SyncLiveGameState() {
    std::lock_guard<std::recursive_mutex> lock(g_coreMutex);
    ResolveGTA3VersionAddresses();

    // 1. Sync in-game clock & handle 23 -> 0 midnight day rollover
    uint8_t gameHour = 0;
    uint8_t gameMinute = 0;
    static uint8_t s_prevHour = 255;
    static uint32_t s_dayCounter = 0;
    if (g_resolvedHoursAddr != 0 && g_resolvedMinutesAddr != 0 &&
        SafeReadMemory(g_resolvedHoursAddr, gameHour) &&
        SafeReadMemory(g_resolvedMinutesAddr, gameMinute)) {
        if (gameHour < 24 && gameMinute < 60) {
            if (s_prevHour == 23 && gameHour == 0) {
                s_dayCounter++;
            }
            s_prevHour = gameHour;
            m_scheduler.SyncWithEngine(gameHour, gameMinute, s_dayCounter);
        }
    }

    // 2. Read live player/camera coordinates
    float camX = 0.0f, camY = 0.0f, camZ = 0.0f;
    if (SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_X, camX) &&
        SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_Y, camY) &&
        SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_Z, camZ)) {
        if (camX >= -3000.0f && camX <= 3000.0f && camY >= -3000.0f && camY <= 3000.0f) {
            const AABB3D* district = m_districtManager.FindDistrictByPoint(camX, camY, camZ);
            const StreetCorridor* street = m_districtManager.FindStreetByPoint(camX, camY, camZ);
            uint32_t targetLoad = m_districtManager.CalculateDynamicStreetLoad(
                street,
                m_scheduler.GetCurrentPhase(),
                m_scheduler.IsWeekend(),
                &m_config
            );

            static bool s_appliedOnce = false;
            const char* districtName = district ? district->name : "Unmapped Zone";
            const char* streetName = street ? street->name : "Liberty City";
            if (!s_appliedOnce || std::strcmp(streetName, m_currentStreetName) != 0 || targetLoad != m_currentTargetStreetLoad) {
                s_appliedOnce = true;
                m_currentStreetName = streetName;
                m_currentTargetStreetLoad = targetLoad;
                ApplyDynamicPopulationCap(targetLoad, m_config.pedDensityMultiplier * g_weatherDensityMult);
                if (g_resolvedMaxPedsAddr != 0) {
                    // Only bootstrap CGame::Process from background thread; remaining detours install on main thread
                    InstallGameProcessHook();
                }
            }

            IslandID detectedIsland = DetectActiveIsland(camX, camY);
            if (detectedIsland != m_activeIsland) {
                m_ghostPool.SaveToDB(GetIslandDBPath(m_baseDir, m_activeIsland), m_activeIsland);
                m_activeIsland = detectedIsland;
                if (!m_ghostPool.LoadFromDB(GetIslandDBPath(m_baseDir, m_activeIsland), m_activeIsland)) {
                    size_t budgetTotal = m_config.island3DBudget + m_config.island2DBudget;
                    size_t citizensToSeed = (budgetTotal > 0) ? budgetTotal : GhostPedestrianPool::ISLAND_TOTAL_BUDGET;
                    m_ghostPool.InitializeDefaultCitizens(m_districtManager.GetWaypointsForIsland(m_activeIsland), citizensToSeed);
                }
            }

            // 95m / 115m Hysteresis bubble maintenance + 10 Hz reconstitution -> queue up to 8 for main-thread 3D spawning
            size_t deallocatedThisTick = m_ghostPool.DeallocateBeyondHysteresis(camX, camY);
            std::vector<GhostPedestrian16> pedsToSpawn;
            size_t reconstitutedThisTick = m_ghostPool.CheckReconstitution(camX, camY, targetLoad, pedsToSpawn);
            if (!pedsToSpawn.empty()) {
                std::lock_guard<std::mutex> slock(g_ghostSpawnMutex);
                for (const auto& gp : pedsToSpawn) {
                    if (g_pendingGhostSpawns.size() >= 8) break;
                    g_pendingGhostSpawns.push_back(gp);
                }
            }
            m_ghostPool.EvaluateWhiskerRaycasts(m_districtManager.GetWaypointsForIsland(m_activeIsland));

            // Persist 2DPedDB (~12.8 KB per-island binary + human-readable CSV) every 10s in both Dev and Release builds
            static uint32_t s_dbSaveCounter = 0;
            if ((++s_dbSaveCounter % 100) == 1) {
                m_ghostPool.SaveToDB(GetIslandDBPath(m_baseDir, m_activeIsland), m_activeIsland);
                m_ghostPool.SaveToDB(m_baseDir + "LibertyLife_2DPedDB.bin", m_activeIsland);
                m_ghostPool.SaveToCSV(m_baseDir + "LibertyLife_2DPedDB.csv", m_activeIsland, &LookupDistrictName2D, &m_districtManager);
            }

            // Update lock-free HUD snapshot cache for F9 overlay
            {
                TelemetrySnapshot snap{};
                snap.dayName = m_scheduler.GetDayName();
                snap.phaseName = m_scheduler.GetPhaseName();
                snap.districtName = districtName;
                snap.streetName = m_currentStreetName;
                snap.targetLoadTier = m_currentTargetStreetLoad;
                snap.activeGhostPeds = m_ghostPool.GetActiveCount();
                snap.totalGhostBytes = m_ghostPool.TotalMemoryBytes();
                snap.uncappedActive = m_config.uncappedActive;
                // Format unconditionally for cache
                const char* loadColor = (snap.targetLoadTier >= 100) ? "~g~" :
                                        (snap.targetLoadTier >= 30)  ? "~y~" : "~w~";
                std::ostringstream hoss;
                hoss << "~b~LibertyLife ~w~| ~y~" << snap.dayName << " ~w~- " << snap.phaseName << "\n"
                     << "~w~District: ~b~" << snap.districtName << " ~w~| " << snap.streetName << "\n"
                     << "~w~Load: " << loadColor << snap.targetLoadTier << "/st ~w~| Pool: ~b~"
                     << snap.activeGhostPeds << " ~w~(" << (snap.totalGhostBytes / 1024) << "KB) | "
                     << (snap.uncappedActive ? "~r~UNCAPPED" : "~g~SAFE");
                std::lock_guard<std::mutex> hlock(g_hudCacheMutex);
                g_cachedHudText = hoss.str();
            }

#ifndef LIBERTYLIFE_NO_TELEMETRY
            // Periodic live status log (~every 2 seconds at 10 Hz)
            static uint32_t s_logCounter = 0;
            static std::string s_cachedMission = ReadLatestSavedMissionInfo();
            static bool s_debugCapReached = false;
            ++s_logCounter;
            if ((s_logCounter % 20) == 1) {
                if ((s_logCounter % 100) == 1) {
                    s_cachedMission = ReadLatestSavedMissionInfo();
                }
                const auto& rStats = m_ghostPool.GetRaycastStats();
                std::string ts = GetRealTimestampStr();

                ProcessTelemetry::Instance().RecordSample(
                    m_ghostPool.GetReconstitutedCount(),
                    m_ghostPool.GetTracked2DCount(),
                    rStats.totalFired
                );
                const auto& pSample = ProcessTelemetry::Instance().GetLatestSample();

                std::ofstream status(m_baseDir + "LibertyLife_Status.log", std::ios::trunc);
                if (status.is_open()) {
                    status << "====================================================================\n"
                           << "  LIBERTYLIFE " << LIBERTYLIFE_VERSION << " LIVE SIMULATION & GAME TELEMETRY\n"
                           << "====================================================================\n"
                           << "Timestamp        : " << ts << "\n"
                           << "ExeSession       : PID=" << ProcessTelemetry::Instance().GetPid()
                           << " | Started=" << ProcessTelemetry::Instance().GetStartTimeStr()
                           << " | Uptime=" << std::fixed << std::setprecision(1) << pSample.elapsedSeconds << "s\n"
                           << "ExeMemoryRAM     : Working=" << pSample.workingSetMB << " MB"
                           << " | Peak=" << pSample.peakWorkingMB << " MB"
                           << " | Private=" << pSample.privateBytesMB << " MB"
                           << " | Virtual=" << pSample.virtualUsedMB << " MB\n"
                           << "GameDay & Time   : " << m_scheduler.GetDayName() << " "
                           << std::setw(2) << std::setfill('0') << static_cast<int>(m_scheduler.GetHour()) << ":"
                           << std::setw(2) << std::setfill('0') << static_cast<int>(m_scheduler.GetMinute())
                           << (m_scheduler.IsWeekend() ? " [Weekend]" : " [Weekday]") << "\n"
                           << "Schedule Phase   : " << m_scheduler.GetPhaseName() << "\n"
                           << "LastSavedMission : " << s_cachedMission << "\n"
                           << "Island           : " << GetIslandName(m_activeIsland) << "\n"
                           << "District         : " << districtName << "\n"
                           << "Street           : " << m_currentStreetName << "\n"
                           << "TargetLoad       : " << m_currentTargetStreetLoad << " peds/street\n"
                           << "DensityMults     : Ind=" << std::fixed << std::setprecision(2)
                           << m_scheduler.GetIndustrialDensityMultiplier() << "x"
                           << " | Com=" << m_scheduler.GetCommercialDensityMultiplier() << "x"
                           << " | Lei=" << m_scheduler.GetLeisureDensityMultiplier() << "x"
                           << " | Res=" << m_scheduler.GetResidentialDensityMultiplier() << "x\n"
                           << "3D_Bubble        : " << m_ghostPool.GetReconstitutedCount() << " / " << m_config.island3DBudget << "\n"
                           << "2D_Tracked       : " << m_ghostPool.GetTracked2DCount() << " / " << m_config.island2DBudget << "\n"
                           << "CitizenClasses   : Working=" << m_ghostPool.GetWorkingClassCount()
                           << " (65%) | Standby=" << m_ghostPool.GetStandbyClassCount() << " (35%)\n"
                           << "WatchdogRecycled : " << m_ghostPool.GetRecycledTimeoutCount()
                           << " | HubEntries: " << m_ghostPool.GetHubDespawnCount() << "\n"
                           << "BusTransit       : " << m_busTransit.GetStatusSummary(m_activeIsland) << "\n"
                           << "CityEvents       : CommuterSurges=" << m_cityEvents.GetTotalSurgesTriggered() << "\n"
                           << "FootpathDB       : Nodes=" << m_footpathDB.GetStats().totalFootpathNodes
                           << " | Sidewalk=" << m_footpathDB.GetStats().sidewalkLinks
                           << " | LightCross=" << m_footpathDB.GetStats().lightCrossLinks
                           << " | BlockedJaywalk=" << m_footpathDB.GetStats().blockedJaywalkLinks
                           << " | PurgedLive=" << m_footpathDB.GetStats().liveJaywalkLinksPurged
                           << " | Validated=" << m_footpathDB.GetStats().pathsValidated
                           << " | Rejected=" << m_footpathDB.GetStats().pathsRejected
                           << " | Rerouted=" << m_footpathDB.GetStats().pathsRerouted << "\n"
                           << "Radius360        : RetainedBehindCam=" << g_behindCamRetained
                           << " | ModelInfo1=0x" << std::hex << g_baselineModelInfo1 << std::dec
                           << " (Corrupt=" << (g_modelInfo1CorruptLogged ? "YES" : "NO") << ")\n"
                           << "CamPos           : (" << camX << ", " << camY << ", " << camZ << ")\n"
                           << "Hooks            : AddPed=" << (g_addPedHooked ? "HOOKED" : "PENDING")
                           << " (Calls=" << g_addPedCalls << ", Overridden=" << g_addPedOverridden
                           << ", GangsToCiv=" << g_gangsConverted
                           << ", Objectives=" << g_addPedObjectivesSet << ")"
                           << " | RemovePed=" << (g_removePedHooked ? "HOOKED" : "PENDING")
                           << " | GameProcess=" << (g_gameProcessHooked ? "HOOKED" : "PENDING")
                           << " (MainTicks=" << g_mainThreadTicks
                           << ", Stage=" << g_mainStage
                           << ", RealLOS=" << g_realLosRaycasts
                           << ", Steers=" << g_realLosSteers
                           << ", Spawned3D=" << g_reconstituted3DSpawned
                           << ", SidewalkSnaps=" << g_sidewalkSnaps << ")"
                           << " | EvasiveDive/Step=" << (g_evasiveDiveHooked ? "HOOKED" : "PENDING")
                           << "/" << (g_evasiveStepHooked ? "HOOKED" : "PENDING")
                           << " | ApplyMoveSpeed=" << (g_applyMoveSpeedHooked ? "HOOKED" : "PENDING")
                           << " (DivesBlocked=" << g_evasiveDivesBlocked
                           << ", CurbClamps=" << g_curbClampsApplied << ")"
                           << " | VehicleGuard=" << (g_vehicleGuardHooked ? "HOOKED" : "PENDING")
                           << " (Protected=" << g_vehiclesProtected << ")"
                           << " | MaxPedsAddr=0x" << std::hex << g_resolvedMaxPedsAddr
                           << " | PedDensAddr=0x" << std::hex << g_resolvedPedDensAddr << std::dec << "\n"
                           << "WhiskerRaycasts  : TotalFired=" << rStats.totalFired
                           << " | LeftClr=" << rStats.leftWhiskerClear
                           << " | RightClr=" << rStats.rightWhiskerClear
                           << " | Yield=" << rStats.bothBlockedYield
                           << " | RemovePedCap=" << rStats.removePedCaptured << "\n";
                }
            }

            // Full 10 Hz mega debug log up to 1 GB (1,073,741,824 bytes)
            if (m_config.verboseDebugLog && !s_debugCapReached) {
                constexpr uint64_t ONE_GB_BYTES = 1073741824ULL;
                static std::string s_dbgPath = m_baseDir + "LibertyLife_Debug.log";
                static std::ofstream s_dbg(s_dbgPath, std::ios::app);
                static uint64_t s_writtenBytes = []() -> uint64_t {
                    std::error_code ec;
                    auto sz = std::filesystem::file_size(s_dbgPath, ec);
                    return ec ? 0ULL : static_cast<uint64_t>(sz);
                }();

                if (s_writtenBytes >= ONE_GB_BYTES) {
                    if (s_dbg.is_open()) {
                        s_dbg << "\n[LIBERTYLIFE_DEBUG_CAP_REACHED] 1 GB threshold crossed (" << s_writtenBytes << " bytes). Stopping debug append.\n";
                        s_dbg.flush();
                        s_dbg.close();
                    }
                    s_debugCapReached = true;
                } else if (s_dbg.is_open()) {
                    const auto& rStats = m_ghostPool.GetRaycastStats();
                    const auto& pSample = ProcessTelemetry::Instance().GetLatestSample();
                    std::ostringstream chunk;
                    chunk << "\n================================================================================\n"
                          << "[TICK #" << s_logCounter << "] " << GetRealTimestampStr()
                          << " | GameTime: " << m_scheduler.GetDayName() << " "
                          << std::setw(2) << std::setfill('0') << static_cast<int>(m_scheduler.GetHour()) << ":"
                          << std::setw(2) << std::setfill('0') << static_cast<int>(m_scheduler.GetMinute())
                          << " | Phase: " << m_scheduler.GetPhaseName() << "\n"
                          << "ExeProcess: PID=" << ProcessTelemetry::Instance().GetPid()
                          << " | Uptime=" << std::fixed << std::setprecision(1) << pSample.elapsedSeconds << "s"
                          << " | RAM=" << pSample.workingSetMB << "MB (Peak=" << pSample.peakWorkingMB
                          << "MB, Priv=" << pSample.privateBytesMB << "MB, Virt=" << pSample.virtualUsedMB << "MB)\n"
                          << "Location: Island=" << GetIslandName(m_activeIsland)
                          << " | District=" << districtName
                          << " | Street=" << m_currentStreetName
                          << " | TargetLoad=" << m_currentTargetStreetLoad
                          << " | CamPos=(" << std::fixed << std::setprecision(2) << camX << ", " << camY << ", " << camZ << ")\n"
                          << "Bubble: 3D=" << m_ghostPool.GetReconstitutedCount() << "/" << m_config.island3DBudget
                          << " (+" << reconstitutedThisTick << " in / -" << deallocatedThisTick << " out)"
                          << " | 2D=" << m_ghostPool.GetTracked2DCount() << "/" << m_config.island2DBudget << "\n"
                          << "Raycasts (+-30 deg Whiskers): TotalFired=" << rStats.totalFired
                          << " | LastTick=" << rStats.firedLastTick
                          << " | LeftClear=" << rStats.leftWhiskerClear
                          << " | RightClear=" << rStats.rightWhiskerClear
                          << " | BothBlockedYield=" << rStats.bothBlockedYield << "\n"
                          << "Hooks & Watchdog: RemovePedCaptured=" << rStats.removePedCaptured
                          << " | GameProcess=" << (g_gameProcessHooked ? "HOOKED" : "PENDING")
                          << " (MainTicks=" << g_mainThreadTicks
                          << ", RealLOS=" << g_realLosRaycasts
                          << ", SidewalkSnaps=" << g_sidewalkSnaps << ")"
                          << " | EvasiveDive=" << (g_evasiveDiveHooked ? "HOOKED" : "PENDING")
                          << " (DivesBlocked=" << g_evasiveDivesBlocked
                          << ", CurbClamps=" << g_curbClampsApplied << ")"
                          << " | VehicleGuard=" << (g_vehicleGuardHooked ? "HOOKED" : "PENDING")
                          << " (Protected=" << g_vehiclesProtected << ")"
                          << " | WatchdogRecycled=" << m_ghostPool.GetRecycledTimeoutCount()
                          << " | HubEntries=" << m_ghostPool.GetHubDespawnCount() << "\n"
                          << "[FOOTPATH STRETCH BREAKDOWN]\n";

                    auto stretches = m_ghostPool.GetStretchBreakdown(m_districtManager.GetWaypointsForIsland(m_activeIsland));
                    for (const auto& st : stretches) {
                        chunk << "  Stretch -> Node " << std::setw(3) << st.targetNodeID
                              << " (D#" << static_cast<int>(st.districtId) << " @" << std::setprecision(1) << st.nodeX << "," << st.nodeY << ")"
                              << " | Total=" << st.totalPeds << " (3D=" << st.count3D << ", 2D=" << st.count2D << ")"
                              << " | W=" << st.workingCount << "/S=" << st.standbyCount
                              << " | z=" << st.avgTimeoutSec << "s\n";
                    }

                    chunk << "[FULL PED POOL TRACE (" << m_ghostPool.GetActiveCount() << " active)]\n";
                    for (size_t i = 0; i < m_ghostPool.GetActiveCount(); ++i) {
                        const GhostPedestrian16* p = m_ghostPool.GetPed(i);
                        if (!p || !(p->transitFlags & TRANSIT_ACTIVE)) continue;
                        chunk << "  Ped#" << i
                              << " [" << ((p->transitFlags & TRANSIT_WORKING_CLASS) ? "WORK" : "STBY")
                              << "|" << ((p->transitFlags & TRANSIT_RECONSTITUTED) ? "3D" : "2D") << "]"
                              << " pos=(" << std::setprecision(1) << DecompressCoord(p->currentX) << "," << DecompressCoord(p->currentY) << ")"
                              << " -> Node " << p->targetNodeID
                              << " arch=" << static_cast<int>(p->archetypeID)
                              << " dep=" << p->departureTime << "s z=" << p->stretchTimeoutSec << "s\n";
                    }

                    auto events = m_ghostPool.DrainDebugEvents();
                    if (!events.empty()) {
                        chunk << "[EVENTS (" << events.size() << ")]\n";
                        for (const auto& ev : events) {
                            chunk << "  " << ev << "\n";
                        }
                    }

                    std::string outStr = chunk.str();
                    s_dbg.write(outStr.data(), static_cast<std::streamsize>(outStr.size()));
                    s_writtenBytes += outStr.size();
                    if ((s_logCounter % 10) == 0) {
                        s_dbg.flush();
                    }
                }
            }
#endif
        }
    }
}

void LibertyLifeCore::OnEngineTick(float deltaSeconds) {
    std::lock_guard<std::recursive_mutex> lock(g_coreMutex);
    if (!m_initialized) return;

    TelemetryHUD::Instance().PollToggleKey();
#ifndef LIBERTYLIFE_NO_TELEMETRY
    DebugMenu::Instance().PollToggleKey();

    static WeatherType s_debugWeather = WeatherType::SUNNY;
    switch (DebugMenu::Instance().PopPendingCommand()) {
        case DebugCommand::TIME_08_RUSH:
            if (g_resolvedHoursAddr) SafeWriteData<uint8_t>(g_resolvedHoursAddr, 8);
            if (g_resolvedMinutesAddr) SafeWriteData<uint8_t>(g_resolvedMinutesAddr, 0);
            break;
        case DebugCommand::TIME_12_LUNCH:
            if (g_resolvedHoursAddr) SafeWriteData<uint8_t>(g_resolvedHoursAddr, 12);
            if (g_resolvedMinutesAddr) SafeWriteData<uint8_t>(g_resolvedMinutesAddr, 30);
            break;
        case DebugCommand::TIME_18_EGRESS:
            if (g_resolvedHoursAddr) SafeWriteData<uint8_t>(g_resolvedHoursAddr, 18);
            if (g_resolvedMinutesAddr) SafeWriteData<uint8_t>(g_resolvedMinutesAddr, 0);
            break;
        case DebugCommand::TIME_22_NIGHT:
            if (g_resolvedHoursAddr) SafeWriteData<uint8_t>(g_resolvedHoursAddr, 22);
            if (g_resolvedMinutesAddr) SafeWriteData<uint8_t>(g_resolvedMinutesAddr, 0);
            break;
        case DebugCommand::TIME_PLUS_1H:
            if (g_resolvedHoursAddr) {
                uint8_t curH = 0;
                if (SafeReadMemory(g_resolvedHoursAddr, curH)) {
                    SafeWriteData<uint8_t>(g_resolvedHoursAddr, static_cast<uint8_t>((curH + 1) % 24));
                }
            }
            break;
        case DebugCommand::WEATHER_SUNNY:
            s_debugWeather = WeatherType::SUNNY;
            g_weatherDensityMult = CityEventsManager::GetWeatherDensityMultiplier(s_debugWeather, 0.0f);
            g_weatherWalkMult    = CityEventsManager::GetWeatherWalkSpeedMultiplier(s_debugWeather, 0.0f);
            ApplyDynamicPopulationCap(m_currentTargetStreetLoad, m_config.pedDensityMultiplier * g_weatherDensityMult);
            break;
        case DebugCommand::WEATHER_CLOUDY:
            s_debugWeather = WeatherType::CLOUDY;
            g_weatherDensityMult = CityEventsManager::GetWeatherDensityMultiplier(s_debugWeather, 0.0f);
            g_weatherWalkMult    = CityEventsManager::GetWeatherWalkSpeedMultiplier(s_debugWeather, 0.0f);
            ApplyDynamicPopulationCap(m_currentTargetStreetLoad, m_config.pedDensityMultiplier * g_weatherDensityMult);
            break;
        case DebugCommand::WEATHER_RAINY:
            s_debugWeather = WeatherType::RAINY;
            g_weatherDensityMult = CityEventsManager::GetWeatherDensityMultiplier(s_debugWeather, 0.8f);
            g_weatherWalkMult    = CityEventsManager::GetWeatherWalkSpeedMultiplier(s_debugWeather, 0.8f);
            ApplyDynamicPopulationCap(m_currentTargetStreetLoad, m_config.pedDensityMultiplier * g_weatherDensityMult);
            break;
        case DebugCommand::WEATHER_FOGGY:
            s_debugWeather = WeatherType::FOGGY;
            g_weatherDensityMult = CityEventsManager::GetWeatherDensityMultiplier(s_debugWeather, 0.0f);
            g_weatherWalkMult    = CityEventsManager::GetWeatherWalkSpeedMultiplier(s_debugWeather, 0.0f);
            ApplyDynamicPopulationCap(m_currentTargetStreetLoad, m_config.pedDensityMultiplier * g_weatherDensityMult);
            break;
        case DebugCommand::TRIGGER_LOTTERY:
            ExecuteLotteryTick();
            break;
        case DebugCommand::TRIGGER_SURGE: {
            float sx = 0.0f, sy = 0.0f;
            if (SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_X, sx) && SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_Y, sy)) {
                for (int i = 0; i < 5; ++i) {
                    m_ghostPool.DespawnAndStore(sx + (i - 2) * 2.0f, sy + 4.0f, ARCHETYPE_CORPORATE_SUIT,
                                                static_cast<uint8_t>(m_scheduler.GetCurrentPhase()), 1);
                }
            }
            break;
        }
        case DebugCommand::SPAWN_3D_BUS:
            g_need3DBusSpawn = true;
            g_lastBusInjectMs = 0;
            break;
        case DebugCommand::TOGGLE_F9_HUD:
            TelemetryHUD::Instance().SetVisible(!TelemetryHUD::Instance().IsVisible());
            break;
        default: break;
    }
    if (DebugMenu::Instance().IsVisible()) {
        std::ostringstream dbgOss;
        dbgOss << GetIslandName(m_activeIsland) << " | " << m_currentStreetName
               << " | " << static_cast<int>(m_scheduler.GetHour()) << ":"
               << std::setw(2) << std::setfill('0') << static_cast<int>(m_scheduler.GetMinute())
               << " | WeatherMult=" << std::fixed << std::setprecision(2)
               << CityEventsManager::GetWeatherDensityMultiplier(s_debugWeather, 0.0f) << "x\n"
               << "3D=" << m_ghostPool.GetReconstitutedCount() << " | 2D=" << m_ghostPool.GetTracked2DCount()
               << " | CurbClamps=" << g_curbClampsApplied << " | Bus=" << m_busTransit.GetActive3DBusCount(m_activeIsland);
        DebugMenu::Instance().SetStatusText(dbgOss.str());
    }
#endif
    SyncLiveGameState();

    // Pause scheduler & lottery progression when CGame::Process is paused (menus / minimized)
    static uint64_t s_lastSeenMainTicks = 0;
    static DWORD s_lastTickChangeMs = GetTickCount();
    DWORD nowMs = GetTickCount();
    if (g_mainThreadTicks != s_lastSeenMainTicks) {
        s_lastSeenMainTicks = g_mainThreadTicks;
        s_lastTickChangeMs = nowMs;
    }
    bool gameIsPaused = g_gameProcessHooked && ((nowMs - s_lastTickChangeMs) > 300);

    if (!gameIsPaused) {
        m_scheduler.Update(deltaSeconds);
        m_ghostPool.UpdateVirtualTransit(
            deltaSeconds,
            m_scheduler.GetTotalInGameMinutes(),
            m_districtManager.GetWaypointsForIsland(m_activeIsland)
        );
        m_busTransit.Update(
            deltaSeconds,
            m_activeIsland,
            m_ghostPool,
            m_scheduler.GetTotalInGameMinutes() * 60.0f
        );
        float camX = 0.0f, camY = 0.0f;
        if (SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_X, camX) &&
            SafeReadMemory(GTA3Engine::ADDR_CAMERA_POS_Y, camY) &&
            (camX != 0.0f || camY != 0.0f)) {
            m_cityEvents.EvaluateCommuterSurge(
                camX, camY, m_activeIsland, m_scheduler.GetCurrentPhase(),
                m_scheduler.GetTotalInGameMinutes() * 60.0f, m_ghostPool);
        }
        if (m_scheduler.CheckLotteryTrigger(m_config.cPedTurnLNPCLott)) {
            ExecuteLotteryTick();
        }
    }
}

void LibertyLifeCore::ExecuteLotteryTick() {
    std::lock_guard<std::recursive_mutex> lock(g_coreMutex);
    SchedulePhase currentPhase = m_scheduler.GetCurrentPhase();
    const auto waypoints = m_districtManager.GetWaypointsForIsland(m_activeIsland);
    if (waypoints.empty()) return;

    uint32_t nowSec = static_cast<uint32_t>(m_ghostPool.GetSimClockSeconds());
    size_t count = m_ghostPool.GetActiveCount();
    for (size_t i = 0; i < count; ++i) {
        GhostPedestrian16* ped = m_ghostPool.GetPed(i);
        if (!ped) continue;

        ped->schedulePhase = currentPhase;

        if (ped->transitFlags & TRANSIT_SHIFT_COMPLETE) {
            size_t nextNodeIdx = (ped->targetNodeID + 3) % waypoints.size();
            const auto& nextNode = waypoints[nextNodeIdx];
            ped->targetNodeID = nextNode.id;
            ped->departureTime = nowSec;
            float dx = nextNode.x - DecompressCoord(ped->currentX);
            float dy = nextNode.y - DecompressCoord(ped->currentY);
            ped->stretchTimeoutSec = GhostPedestrianPool::CalculateStretchTimeoutSeconds(std::sqrt(dx * dx + dy * dy));
            ped->transitFlags &= ~TRANSIT_SHIFT_COMPLETE;
            ped->transitFlags |= TRANSIT_WALKING;
        }
    }
}
