#include <windows.h>
#include <string>
#include <thread>
#include <atomic>
#include "../include/LibertyLife.h"
#include "../include/OverDrive_Clamping.h"
#include "../include/OverDrive_Backup.h"
#include "../include/OverDrive_VEH.h"
#include "../include/OverDrive_Waiver.h"
#include "../include/ProcessTelemetry.h"
#include "../include/Config.h"

static std::atomic<bool> g_running{ false };
static std::thread g_workerThread;

// Inspects the current host executable's PE header to check if IMAGE_FILE_LARGE_ADDRESS_AWARE is set
static bool CheckHostLAA() {
    HMODULE hExe = GetModuleHandleW(NULL);
    if (!hExe) return false;

    auto pDos = reinterpret_cast<PIMAGE_DOS_HEADER>(hExe);
    if (pDos->e_magic != IMAGE_DOS_SIGNATURE) return false;

    auto pNt = reinterpret_cast<PIMAGE_NT_HEADERS32>(reinterpret_cast<BYTE*>(hExe) + pDos->e_lfanew);
    if (pNt->Signature != IMAGE_NT_SIGNATURE) return false;

    return (pNt->FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
}

static void GameLoopThread() {
    constexpr DWORD TICK_INTERVAL_MS = 100; // 10 Hz bubble & 2D transit simulation tick
    DWORD lastTick = GetTickCount();

    while (g_running) {
        DWORD now = GetTickCount();
        float deltaSeconds = static_cast<float>(now - lastTick) / 1000.0f;
        if (deltaSeconds > 0.5f) deltaSeconds = 0.5f; // Clamped delta
        lastTick = now;

        LibertyLifeCore::Instance().OnEngineTick(deltaSeconds);
        Sleep(TICK_INTERVAL_MS);
    }
}

static void OnPluginAttach(HMODULE hModule) {
    // 1. Install Vectored Exception Handler immediately as supervisory shield
    OverDriveVEH::InstallHandler();

    // 2. Locate configuration file
    std::wstring iniPath = ConfigManager::GetDefaultConfigPath();
    LibertyLifeConfig config;
    ConfigManager::LoadConfig(iniPath, config);

    // 3. OverDrive Fail-Safe Clamping Engine: Floor Enforcement
    // If cPedTurnLNPCLott < 100,000 ms, trips interrupt, rewrites disk, and renders modal
    OverDriveClamping::EnforceSafetyFloor(iniPath, config);

    // 4. Pre-Execution Backup Gatekeeper & Phase 3 Machine-Salted Waiver Check
    if (config.uncappedActive || !config.overDriveSafeMode) {
        std::wstring backupDir(config.backupDirectory.begin(), config.backupDirectory.end());
        if (!OverDriveBackup::VerifyBackupIntegrity(backupDir, L".")) {
            OverDriveBackup::ShowBackupRequiredModal();
            return;
        }
        if (config.uncappedActive && !OverDriveWaiver::ValidateSessionKey(config.sessionKey)) {
            config.uncappedActive = false; // Downgrade to Safe Clamped Mode if waiver key is invalid
        }
    }

    // 5. Configure OverDrive Telemetry state
    OverDriveTelemetry telemetry;
    telemetry.safetyState = config.uncappedActive ? "WAIVER_SIGNED_UNCAPPED_ACTIVE" : "SAFE_CLAMPED_ACTIVE";
    telemetry.registeredSalt = config.sessionKey.empty() ? "NONE_STANDARD" : config.sessionKey;
    telemetry.activeBackup = config.uncappedActive ? "VERIFIED" : "SAFE_MODE_BYPASS";
    telemetry.laaEnabled = CheckHostLAA();
    telemetry.heapTotalMB = telemetry.laaEnabled ? 4096 : 2048;

    MEMORYSTATUSEX memStatus{ sizeof(MEMORYSTATUSEX) };
    if (GlobalMemoryStatusEx(&memStatus)) {
        size_t usedBytes = memStatus.ullTotalVirtual - memStatus.ullAvailVirtual;
        telemetry.heapAllocatedMB = usedBytes / (1024 * 1024);
    }
    OverDriveVEH::SetTelemetry(telemetry);

    // 6. Initialize LibertyLife Core Simulation Loops & Process Telemetry
#ifndef LIBERTYLIFE_NO_TELEMETRY
    ProcessTelemetry::Instance().OnSessionStart(telemetry.laaEnabled);
#endif
    LibertyLifeCore::Instance().SetConfig(config);
    LibertyLifeCore::Instance().Initialize(hModule);

    // 7. Launch background simulation thread
    g_running = true;
    g_workerThread = std::thread(GameLoopThread);
}

static void OnPluginDetach() {
    g_running = false;
    if (g_workerThread.joinable()) {
        g_workerThread.join();
    }
    LibertyLifeCore::Instance().Shutdown();
#ifndef LIBERTYLIFE_NO_TELEMETRY
    ProcessTelemetry::Instance().OnSessionEnd();
#endif
    OverDriveVEH::UninstallHandler();
}

BOOL WINAPI DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    switch (ul_reason_for_call) {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hModule);
        OnPluginAttach(hModule);
        break;
    case DLL_PROCESS_DETACH:
        OnPluginDetach();
        break;
    }
    return TRUE;
}
