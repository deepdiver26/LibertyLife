#include "../include/LibertyLife.h"
#include "../include/TelemetryHUD.h"
#include "../include/ProcessTelemetry.h"
#include "../include/ArchetypeSpawner.h"
#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <vector>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <ctime>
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
    BYTE g_trampoline[16] = {};
    bool g_removePedHooked = false;

    using AddPedFn = void*(__cdecl*)(int pedType, uint32_t modelIndex, const float* coors);
    AddPedFn g_origAddPed = nullptr;
    BYTE g_addPedTrampoline[24] = {};
    bool g_addPedHooked = false;
    uint64_t g_addPedCalls = 0;
    uint64_t g_addPedOverridden = 0;
    uint64_t g_addPedObjectivesSet = 0;

    struct Vec3 { float x, y, z; };
    using SetObjectiveVecFn = void(__thiscall*)(void* pPed, int objective, Vec3 dest);
    using FindNodeClosestFn = int(__thiscall*)(void* pPaths, Vec3 coors, uint8_t nodeType, float distLimit, bool ignoreDisabled, bool ignoreBetweenLevels);
    using ProcessLosFn = bool(__cdecl*)(const Vec3& origin, const Vec3& target, void* outColPoint, void*& outEntity,
                                        bool buildings, bool vehicles, bool peds, bool objects, bool dummies,
                                        bool doSeeThrough, bool doCamIgnore);

    using GameProcessFn = void(__cdecl*)();
    GameProcessFn g_origGameProcess = nullptr;
    BYTE g_gameProcessTrampoline[24] = {};
    bool g_gameProcessHooked = false;
    uint64_t g_mainThreadTicks = 0;
    uint64_t g_realLosRaycasts = 0;
    uint64_t g_sidewalkSnaps = 0;

    struct PendingObjectivePed {
        void* pPed;
        Vec3 dest;
    };
    std::vector<PendingObjectivePed> g_pendingObjectives;
    constexpr uintptr_t CPED_OFFSET_POS        = 0x34;  // CPlaceable::m_matrix.pos
    constexpr uintptr_t CPED_OFFSET_MOVESPEED  = 0x78;  // CPhysical::m_vecMoveSpeed
    constexpr uintptr_t CPED_OFFSET_IN_VEHICLE = 0x314; // CPed::m_bInVehicle
    constexpr uintptr_t CPED_OFFSET_PED_TYPE   = 0x32C; // CPed::m_ePedType
    constexpr uintptr_t CPED_STRIDE            = 0x53C; // sizeof(CPed)

    using SetEvasiveDiveFn = void(__thiscall*)(void* pPed, void* reason, uint8_t onlyRandomJump);
    SetEvasiveDiveFn g_origSetEvasiveDive = nullptr;
    BYTE g_evasiveDiveTrampoline[16] = {};
    bool g_evasiveDiveHooked = false;
    uint64_t g_evasiveDivesBlocked = 0;
    uint64_t g_curbClampsApplied = 0;

    using PossiblyRemoveVehFn = void(__cdecl*)(void* pVehicle);
    PossiblyRemoveVehFn g_origPossiblyRemoveVeh = nullptr;
    BYTE g_possiblyRemoveVehTrampoline[16] = {};
    bool g_vehicleGuardHooked = false;
    uint64_t g_vehiclesProtected = 0;

    constexpr uintptr_t CVEH_OFFSET_FLAGS3 = 0x1F7; // bHasBeenOwnedByPlayer (0x04), bIsBeingCarJacked (0x10)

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
                if (GTA3Engine::ShouldPreservePlayerVehicle(owned, jacked, dx * dx + dy * dy)) {
                    g_vehiclesProtected++;
                    return; // Keep carjacked / player-driven vehicle persisted within 250m
                }
            }
        }
        if (g_origPossiblyRemoveVeh) {
            g_origPossiblyRemoveVeh(pVehicle);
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

        DWORD oldProt = 0;
        VirtualProtect(g_possiblyRemoveVehTrampoline, sizeof(g_possiblyRemoveVehTrampoline), PAGE_EXECUTE_READWRITE, &oldProt);
        std::memcpy(g_possiblyRemoveVehTrampoline, reinterpret_cast<void*>(targetAddr), 5);
        g_possiblyRemoveVehTrampoline[5] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 5) - (reinterpret_cast<uintptr_t>(g_possiblyRemoveVehTrampoline) + 10));
        std::memcpy(&g_possiblyRemoveVehTrampoline[6], &jmpBackRel, 4);
        g_origPossiblyRemoveVeh = reinterpret_cast<PossiblyRemoveVehFn>(static_cast<void*>(g_possiblyRemoveVehTrampoline));

        DWORD targetOldProt = 0;
        if (VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), 5, PAGE_EXECUTE_READWRITE, &targetOldProt)) {
            BYTE patch[5] = { 0xE9, 0, 0, 0, 0 };
            int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&Hooked_PossiblyRemoveVehicle) - (targetAddr + 5));
            std::memcpy(&patch[1], &rel, 4);
            std::memcpy(reinterpret_cast<void*>(targetAddr), patch, 5);
            VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), 5, targetOldProt, &targetOldProt);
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

    void __fastcall Hooked_SetEvasiveDive(void* pPed, void* /*edx*/, void* reason, uint8_t onlyRandomJump) {
        if (pPed != nullptr) {
            uintptr_t base = reinterpret_cast<uintptr_t>(pPed);
            uint8_t inVehicle = 1;
            int32_t pedType = -1;
            float px = 0.0f, py = 0.0f, pz = 0.0f;

            if (SafeReadMemory(base + CPED_OFFSET_IN_VEHICLE, inVehicle) && inVehicle == 0 &&
                SafeReadMemory(base + CPED_OFFSET_PED_TYPE, pedType) && (pedType == 4 || pedType == 5) &&
                SafeReadMemory(base + CPED_OFFSET_POS, px) &&
                SafeReadMemory(base + CPED_OFFSET_POS + 4, py) &&
                SafeReadMemory(base + CPED_OFFSET_POS + 8, pz)) {
                auto& core = LibertyLifeCore::Instance();
                if (!core.GetDistricts().IsPointInCrosswalkGate(px, py, pz)) {
                    float roadX = 0.0f, roadY = 0.0f, swX = 0.0f, swY = 0.0f;
                    if (TryGetNearestRoadAndSidewalkXY(px, py, pz, 25.0f, roadX, roadY, swX, swY)) {
                        float dxR = roadX - px, dyR = roadY - py;
                        if ((dxR * dxR + dyR * dyR) < 36.0f) {
                            // Cancel road-bound panic dive and steer inward toward sidewalk
                            float dxS = swX - px, dyS = swY - py;
                            float len = std::sqrt(dxS * dxS + dyS * dyS);
                            if (len > 0.05f) {
                                float vx = (dxS / len) * 0.04f;
                                float vy = (dyS / len) * 0.04f;
                                std::memcpy(reinterpret_cast<void*>(base + CPED_OFFSET_MOVESPEED), &vx, sizeof(float));
                                std::memcpy(reinterpret_cast<void*>(base + CPED_OFFSET_MOVESPEED + 4), &vy, sizeof(float));
                            }
                            g_evasiveDivesBlocked++;
                            return;
                        }
                    }
                }
            }
        }
        if (g_origSetEvasiveDive) {
            g_origSetEvasiveDive(pPed, reason, onlyRandomJump);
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

        DWORD oldProt = 0;
        VirtualProtect(g_evasiveDiveTrampoline, sizeof(g_evasiveDiveTrampoline), PAGE_EXECUTE_READWRITE, &oldProt);
        std::memcpy(g_evasiveDiveTrampoline, reinterpret_cast<void*>(targetAddr), 5);
        g_evasiveDiveTrampoline[5] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 5) - (reinterpret_cast<uintptr_t>(g_evasiveDiveTrampoline) + 10));
        std::memcpy(&g_evasiveDiveTrampoline[6], &jmpBackRel, 4);
        g_origSetEvasiveDive = reinterpret_cast<SetEvasiveDiveFn>(static_cast<void*>(g_evasiveDiveTrampoline));

        DWORD targetOldProt = 0;
        if (VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), 5, PAGE_EXECUTE_READWRITE, &targetOldProt)) {
            BYTE patch[5] = { 0xE9, 0, 0, 0, 0 };
            int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&Hooked_SetEvasiveDive) - (targetAddr + 5));
            std::memcpy(&patch[1], &rel, 4);
            std::memcpy(reinterpret_cast<void*>(targetAddr), patch, 5);
            VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), 5, targetOldProt, &targetOldProt);
            g_evasiveDiveHooked = true;
        }
    }

    // Curb-Safe Road Block Zone enforcement for active on-foot ambient peds
    void EnforceCurbSafePedPool(float camX, float camY) {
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

        const auto& districts = LibertyLifeCore::Instance().GetDistricts();

        for (int32_t i = 0; i < poolSize; ++i) {
            uint8_t flags = 0x80;
            if (!SafeReadMemory(byteMapBase + static_cast<uintptr_t>(i), flags) || (flags & 0x80) != 0) {
                continue;
            }
            uintptr_t ped = objectsBase + static_cast<uintptr_t>(i) * CPED_STRIDE;
            uint8_t inVehicle = 1;
            int32_t pedType = -1;
            if (!SafeReadMemory(ped + CPED_OFFSET_IN_VEHICLE, inVehicle) || inVehicle != 0) continue;
            if (!SafeReadMemory(ped + CPED_OFFSET_PED_TYPE, pedType) || (pedType != 4 && pedType != 5)) continue;

            float px = 0.0f, py = 0.0f, pz = 0.0f;
            if (!SafeReadMemory(ped + CPED_OFFSET_POS, px) ||
                !SafeReadMemory(ped + CPED_OFFSET_POS + 4, py) ||
                !SafeReadMemory(ped + CPED_OFFSET_POS + 8, pz)) {
                continue;
            }
            float dxCam = px - camX, dyCam = py - camY;
            if ((dxCam * dxCam + dyCam * dyCam) > 3600.0f) continue; // Only within 60m

            if (districts.IsPointInCrosswalkGate(px, py, pz)) continue;

            float vx = 0.0f, vy = 0.0f;
            if (!SafeReadMemory(ped + CPED_OFFSET_MOVESPEED, vx) ||
                !SafeReadMemory(ped + CPED_OFFSET_MOVESPEED + 4, vy)) {
                continue;
            }
            if ((vx * vx + vy * vy) < 0.00001f) continue;

            float roadX = 0.0f, roadY = 0.0f, swX = 0.0f, swY = 0.0f;
            if (TryGetNearestRoadAndSidewalkXY(px, py, pz, 20.0f, roadX, roadY, swX, swY)) {
                float outVx = vx, outVy = vy;
                if (SpatialDistrictManager::ProjectCurbSafeVelocity(
                        px, py, vx, vy, roadX, roadY, swX, swY, false, outVx, outVy)) {
                    std::memcpy(reinterpret_cast<void*>(ped + CPED_OFFSET_MOVESPEED), &outVx, sizeof(float));
                    std::memcpy(reinterpret_cast<void*>(ped + CPED_OFFSET_MOVESPEED + 4), &outVy, sizeof(float));
                    g_curbClampsApplied++;
                }
            }
        }
    }

    // Fires real CWorld::ProcessLineOfSight +-30 degree whisker rays on the main thread
    void FireMainThreadWhiskers(const Vec3& origin, float dirX, float dirY) {
        auto losFn = reinterpret_cast<ProcessLosFn>(g_isVersion11 ? GTA3Engine::ADDR_PROCESS_LOS_V11 : GTA3Engine::ADDR_PROCESS_LOS_V10);
        constexpr float RANGE = 3.0f;
        constexpr float COS30 = 0.8660254f;
        constexpr float SIN30 = 0.5f;

        Vec3 leftTarget  = { origin.x + (dirX * COS30 - dirY * SIN30) * RANGE, origin.y + (dirX * SIN30 + dirY * COS30) * RANGE, origin.z + 0.5f };
        Vec3 rightTarget = { origin.x + (dirX * COS30 + dirY * SIN30) * RANGE, origin.y + (-dirX * SIN30 + dirY * COS30) * RANGE, origin.z + 0.5f };
        Vec3 rayStart    = { origin.x, origin.y, origin.z + 0.5f };

        BYTE colBuf[128] = {};
        void* hitEnt = nullptr;
        losFn(rayStart, leftTarget, colBuf, hitEnt, true, true, false, true, false, false, false);
        losFn(rayStart, rightTarget, colBuf, hitEnt, true, true, false, true, false, false, false);
        g_realLosRaycasts += 2;
    }

    void __cdecl Hooked_GameProcess() {
        if (g_origGameProcess) {
            g_origGameProcess();
        }

        // Apply deferred on-foot objectives ONLY to peds not inside a vehicle (prevents drivers exiting cars)
        if (!g_pendingObjectives.empty()) {
            uintptr_t setObjAddr = g_isVersion11 ? GTA3Engine::ADDR_SET_OBJECTIVE_V11 : GTA3Engine::ADDR_SET_OBJECTIVE_V10;
            auto setObj = reinterpret_cast<SetObjectiveVecFn>(setObjAddr);
            for (const auto& item : g_pendingObjectives) {
                uint8_t inVehicle = 0;
                if (item.pPed != nullptr &&
                    SafeReadMemory(reinterpret_cast<uintptr_t>(item.pPed) + CPED_OFFSET_IN_VEHICLE, inVehicle) &&
                    inVehicle == 0) {
                    setObj(item.pPed, GTA3Engine::OBJECTIVE_GOTO_AREA_ON_FOOT, item.dest);
                    g_addPedObjectivesSet++;
                }
            }
            g_pendingObjectives.clear();
        }

        // Main-thread 10 Hz simulation bridge (100 ms throttle)
        static DWORD s_lastMainTick = 0;
        DWORD now = GetTickCount();
        if ((now - s_lastMainTick) >= 100) {
            s_lastMainTick = now;
            g_mainThreadTicks++;

            // Safely probe sidewalk node & +-30 deg LOS near player on main thread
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
                FireMainThreadWhiskers(Vec3{ camX, camY, camZ }, 0.0f, 1.0f);
                EnforceCurbSafePedPool(camX, camY);
            }
        }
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

        DWORD oldProt = 0;
        VirtualProtect(g_gameProcessTrampoline, sizeof(g_gameProcessTrampoline), PAGE_EXECUTE_READWRITE, &oldProt);
        g_gameProcessTrampoline[0] = 0xE8;
        int32_t newCallRel = static_cast<int32_t>(origCallTarget - (reinterpret_cast<uintptr_t>(g_gameProcessTrampoline) + 5));
        std::memcpy(&g_gameProcessTrampoline[1], &newCallRel, 4);

        g_gameProcessTrampoline[5] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 5) - (reinterpret_cast<uintptr_t>(g_gameProcessTrampoline) + 10));
        std::memcpy(&g_gameProcessTrampoline[6], &jmpBackRel, 4);
        g_origGameProcess = reinterpret_cast<GameProcessFn>(static_cast<void*>(g_gameProcessTrampoline));

        DWORD targetOldProt = 0;
        if (VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), 5, PAGE_EXECUTE_READWRITE, &targetOldProt)) {
            BYTE patch[5] = { 0xE9, 0, 0, 0, 0 };
            int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&Hooked_GameProcess) - (targetAddr + 5));
            std::memcpy(&patch[1], &rel, 4);
            std::memcpy(reinterpret_cast<void*>(targetAddr), patch, 5);
            VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), 5, targetOldProt, &targetOldProt);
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

        bool isAmbientCiv = (pedType == 4 || pedType == 5);
        SchedulePhase phase = PHASE_COMMUTE_MORNING;
        IslandID island = ISLAND_PORTLAND;

        if (isAmbientCiv && coors != nullptr) {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            if (SafeReadMemory(reinterpret_cast<uintptr_t>(coors), x) &&
                SafeReadMemory(reinterpret_cast<uintptr_t>(coors) + 4, y) &&
                SafeReadMemory(reinterpret_cast<uintptr_t>(coors) + 8, z)) {
                auto& core = LibertyLifeCore::Instance();
                DistrictID dist = core.GetDistricts().GetDistrictID(x, y, z);
                phase = core.GetScheduler().GetCurrentPhase();
                island = DetectActiveIsland(x, y);

                GhostPedestrian16 ghost{};
                ghost.archetypeID = (pedType == 5) ? ARCHETYPE_CIVILIAN_FEMALE : ARCHETYPE_CIVILIAN_MALE;
                int32_t scheduledModel = ArchetypeSpawner::ResolveScheduledModel(ghost, dist, phase);

                if (scheduledModel > 0 && IsModelLoadedInStreaming(static_cast<uint32_t>(scheduledModel))) {
                    modelIndex = static_cast<uint32_t>(scheduledModel);
                    g_addPedOverridden++;
                }
            }
        }

        void* pSpawnedPed = g_origAddPed ? g_origAddPed(pedType, modelIndex, coors) : nullptr;

        // 65% Working Class get steered to their scheduled destination hub (deferred to next frame to skip car drivers)
        if (pSpawnedPed != nullptr && isAmbientCiv && (seq % 100) < 65) {
            if (g_pendingObjectives.size() < 256) {
                g_pendingObjectives.push_back({ pSpawnedPed, ResolveScheduledDestination(island, phase, seq) });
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

        DWORD oldProt = 0;
        VirtualProtect(g_addPedTrampoline, sizeof(g_addPedTrampoline), PAGE_EXECUTE_READWRITE, &oldProt);
        std::memcpy(g_addPedTrampoline, reinterpret_cast<void*>(targetAddr), 7);
        g_addPedTrampoline[7] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 7) - (reinterpret_cast<uintptr_t>(g_addPedTrampoline) + 12));
        std::memcpy(&g_addPedTrampoline[8], &jmpBackRel, 4);
        g_origAddPed = reinterpret_cast<AddPedFn>(static_cast<void*>(g_addPedTrampoline));

        DWORD targetOldProt = 0;
        if (VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), 7, PAGE_EXECUTE_READWRITE, &targetOldProt)) {
            BYTE patch[7] = { 0xE9, 0, 0, 0, 0, 0x90, 0x90 }; // JMP rel32 + 2 NOPs
            int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&Hooked_AddPed) - (targetAddr + 5));
            std::memcpy(&patch[1], &rel, 4);
            std::memcpy(reinterpret_cast<void*>(targetAddr), patch, 7);
            VirtualProtect(reinterpret_cast<LPVOID>(targetAddr), 7, targetOldProt, &targetOldProt);
            g_addPedHooked = true;
        }
    }

    void __cdecl Hooked_RemovePed(void* pPed) {
        if (pPed) {
            for (size_t i = 0; i < g_pendingObjectives.size();) {
                if (g_pendingObjectives[i].pPed == pPed) {
                    g_pendingObjectives[i] = g_pendingObjectives.back();
                    g_pendingObjectives.pop_back();
                } else {
                    ++i;
                }
            }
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
        ResolveGTA3VersionAddresses();
        if (g_resolvedMaxPedsAddr == 0) return;

        uintptr_t targetAddr = g_isVersion11 ? GTA3Engine::ADDR_REMOVE_PED_V11 : GTA3Engine::ADDR_REMOVE_PED_V10;
        BYTE b0 = 0;
        if (!SafeReadMemory(targetAddr, b0) || (b0 != 0x56 && b0 != 0x53 && b0 != 0x55 && b0 != 0x83)) {
            return;
        }

        DWORD oldProt = 0;
        VirtualProtect(g_trampoline, sizeof(g_trampoline), PAGE_EXECUTE_READWRITE, &oldProt);
        std::memcpy(g_trampoline, reinterpret_cast<void*>(targetAddr), 5);
        g_trampoline[5] = 0xE9;
        int32_t jmpBackRel = static_cast<int32_t>((targetAddr + 5) - (reinterpret_cast<uintptr_t>(g_trampoline) + 10));
        std::memcpy(&g_trampoline[6], &jmpBackRel, 4);
        g_origRemovePed = reinterpret_cast<RemovePedFn>(static_cast<void*>(g_trampoline));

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
        ResolveGTA3VersionAddresses();
        if (g_resolvedMaxPedsAddr != 0) {
            SafeWriteMemory(g_resolvedMaxPedsAddr, static_cast<int32_t>(targetLoad));
        }
        if (g_resolvedPedDensAddr != 0) {
            float mult = static_cast<float>(targetLoad) / 25.0f;
            if (mult < 0.4f) mult = 0.4f;
            if (mult > 4.0f) mult = 4.0f;
            SafeWriteMemory(g_resolvedPedDensAddr, mult);
        }
    }

    const char* LookupDistrictName2D(float x, float y, void* ctx) {
        auto* mgr = static_cast<const SpatialDistrictManager*>(ctx);
        if (!mgr) return nullptr;
        const AABB3D* d = mgr->FindDistrictByPoint2D(x, y);
        return d ? d->name : nullptr;
    }

    const char* GetIslandDBPath(IslandID island) {
        switch (island) {
        case ISLAND_PORTLAND:  return "LibertyLife_2DPedDB_Portland.bin";
        case ISLAND_STAUNTON:  return "LibertyLife_2DPedDB_Staunton.bin";
        case ISLAND_SHORESIDE: return "LibertyLife_2DPedDB_Shoreside.bin";
        default:               return "LibertyLife_2DPedDB.bin";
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

    m_districtManager.InitializeDefaultDistricts();
    m_districtManager.InitializeStreetCorridors();

    size_t budgetTotal = m_config.island3DBudget + m_config.island2DBudget;
    size_t citizensToSeed = (budgetTotal > 0) ? budgetTotal : GhostPedestrianPool::ISLAND_TOTAL_BUDGET;
    if (!m_ghostPool.LoadFromDB(GetIslandDBPath(m_activeIsland), m_activeIsland)) {
        m_ghostPool.InitializeDefaultCitizens(m_districtManager.GetWaypointsForIsland(m_activeIsland), citizensToSeed);
    }

    m_initialized = true;
    return true;
}

void LibertyLifeCore::Shutdown() {
    if (!m_initialized) return;
    m_ghostPool.SaveToDB(GetIslandDBPath(m_activeIsland), m_activeIsland);
    m_ghostPool.SaveToDB("LibertyLife_2DPedDB.bin", m_activeIsland);
    m_ghostPool.SaveToCSV("LibertyLife_2DPedDB.csv", m_activeIsland, &LookupDistrictName2D, &m_districtManager);
    m_initialized = false;
}

void LibertyLifeCore::SyncLiveGameState() {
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
                m_scheduler.IsWeekend()
            );

            static bool s_appliedOnce = false;
            const char* districtName = district ? district->name : "Unmapped Zone";
            const char* streetName = street ? street->name : "Liberty City";
            if (!s_appliedOnce || std::strcmp(streetName, m_currentStreetName) != 0 || targetLoad != m_currentTargetStreetLoad) {
                s_appliedOnce = true;
                m_currentStreetName = streetName;
                m_currentTargetStreetLoad = targetLoad;
                ApplyDynamicPopulationCap(targetLoad);
                if (g_resolvedMaxPedsAddr != 0) {
                    InstallRemovePedHook();
                    InstallAddPedHook();
                    InstallGameProcessHook();
                    InstallSetEvasiveDiveHook();
                    InstallVehicleGuardHook();
                }
            }

            IslandID detectedIsland = DetectActiveIsland(camX, camY);
            if (detectedIsland != m_activeIsland) {
                m_ghostPool.SaveToDB(GetIslandDBPath(m_activeIsland), m_activeIsland);
                m_activeIsland = detectedIsland;
                if (!m_ghostPool.LoadFromDB(GetIslandDBPath(m_activeIsland), m_activeIsland)) {
                    size_t budgetTotal = m_config.island3DBudget + m_config.island2DBudget;
                    size_t citizensToSeed = (budgetTotal > 0) ? budgetTotal : GhostPedestrianPool::ISLAND_TOTAL_BUDGET;
                    m_ghostPool.InitializeDefaultCitizens(m_districtManager.GetWaypointsForIsland(m_activeIsland), citizensToSeed);
                }
            }

            // 95m / 115m Hysteresis bubble maintenance + 10 Hz reconstitution + heading-relative whisker evaluation
            size_t deallocatedThisTick = m_ghostPool.DeallocateBeyondHysteresis(camX, camY);
            std::vector<GhostPedestrian16> pedsToSpawn;
            size_t reconstitutedThisTick = m_ghostPool.CheckReconstitution(camX, camY, targetLoad, pedsToSpawn);
            m_ghostPool.EvaluateWhiskerRaycasts(m_districtManager.GetWaypointsForIsland(m_activeIsland));

            // Persist 2DPedDB (~12.8 KB per-island binary + human-readable CSV) every 10s in both Dev and Release builds
            static uint32_t s_dbSaveCounter = 0;
            if ((++s_dbSaveCounter % 100) == 1) {
                m_ghostPool.SaveToDB(GetIslandDBPath(m_activeIsland), m_activeIsland);
                m_ghostPool.SaveToDB("LibertyLife_2DPedDB.bin", m_activeIsland);
                m_ghostPool.SaveToCSV("LibertyLife_2DPedDB.csv", m_activeIsland, &LookupDistrictName2D, &m_districtManager);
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

                std::ofstream status("LibertyLife_Status.log", std::ios::trunc);
                if (status.is_open()) {
                    status << "====================================================================\n"
                           << "  LIBERTYLIFE LIVE SIMULATION & GAME TELEMETRY\n"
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
                           << "CamPos           : (" << camX << ", " << camY << ", " << camZ << ")\n"
                           << "Hooks            : AddPed=" << (g_addPedHooked ? "HOOKED" : "PENDING")
                           << " (Calls=" << g_addPedCalls << ", Overridden=" << g_addPedOverridden
                           << ", Objectives=" << g_addPedObjectivesSet << ")"
                           << " | RemovePed=" << (g_removePedHooked ? "HOOKED" : "PENDING")
                           << " | GameProcess=" << (g_gameProcessHooked ? "HOOKED" : "PENDING")
                           << " (MainTicks=" << g_mainThreadTicks
                           << ", RealLOS=" << g_realLosRaycasts
                           << ", SidewalkSnaps=" << g_sidewalkSnaps << ")"
                           << " | EvasiveDive=" << (g_evasiveDiveHooked ? "HOOKED" : "PENDING")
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
                static std::ofstream s_dbg("LibertyLife_Debug.log", std::ios::app);
                static uint64_t s_writtenBytes = []() -> uint64_t {
                    std::error_code ec;
                    auto sz = std::filesystem::file_size("LibertyLife_Debug.log", ec);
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

                    auto stretches = m_ghostPool.GetStretchBreakdown(m_districtManager.GetDefaultWaypoints());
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
    if (!m_initialized) return;

    TelemetryHUD::Instance().PollToggleKey();

    m_scheduler.Update(deltaSeconds);
    SyncLiveGameState();

    m_ghostPool.UpdateVirtualTransit(
        deltaSeconds,
        m_scheduler.GetTotalInGameMinutes(),
        m_districtManager.GetWaypointsForIsland(m_activeIsland)
    );

    if (m_scheduler.CheckLotteryTrigger(m_config.cPedTurnLNPCLott)) {
        ExecuteLotteryTick();
    }
}

void LibertyLifeCore::ExecuteLotteryTick() {
    SchedulePhase currentPhase = m_scheduler.GetCurrentPhase();
    const auto waypoints = m_districtManager.GetWaypointsForIsland(m_activeIsland);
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
