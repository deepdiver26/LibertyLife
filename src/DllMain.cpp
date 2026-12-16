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
static HMODULE g_hModule = nullptr;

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

static std::string GetModuleBaseDirA(HMODULE hMod) {
    char buf[MAX_PATH] = {};
    if (GetModuleFileNameA(hMod, buf, MAX_PATH)) {
        std::string s(buf);
        size_t pos = s.find_last_of("\\/");
        if (pos != std::string::npos) {
            return s.substr(0, pos + 1);
        }
    }
    return "";
}

static void GameLoopThread() {
    // Wait briefly so game initialization finishes off the OS loader lock
    Sleep(150);

    std::string baseDir = GetModuleBaseDirA(g_hModule);
    if (!baseDir.empty()) {
        OverDriveVEH::SetLogPath(baseDir + "OverDrive.log");
    }

    // 1. Install Vectored Exception Handler off loader lock
    OverDriveVEH::InstallHandler();

    // 2. Locate configuration file
    std::wstring iniPath = ConfigManager::GetDefaultConfigPath();
    LibertyLifeConfig config;
    ConfigManager::LoadConfig(iniPath, config);

    // 3. Validate waiver & backup BEFORE clamping so authorized EXTREME mode is preserved
    bool waiverAuthorized = false;
    if (config.uncappedActive || !config.overDriveSafeMode) {
        std::wstring backupDir(config.backupDirectory.begin(), config.backupDirectory.end());
        if (!OverDriveBackup::VerifyBackupIntegrity(backupDir, L".")) {
            OverDriveBackup::ShowBackupRequiredModal();
            return;
        }
        if (config.uncappedActive && OverDriveWaiver::ValidateSessionKey(config.sessionKey)) {
            waiverAuthorized = true;
        } else {
            config.uncappedActive = false; // Invalid waiver -> clamp back to safe mode
        }
    }

    // 4. OverDrive Fail-Safe Clamping Engine (skipped only when waiver & backup are both valid)
    if (!waiverAuthorized) {
        OverDriveClamping::EnforceSafetyFloor(iniPath, config);
    }

    // 5. Configure OverDrive Telemetry state
    OverDriveTelemetry telemetry;
    telemetry.safetyState = waiverAuthorized ? "WAIVER_SIGNED_UNCAPPED_ACTIVE" : "SAFE_CLAMPED_ACTIVE";
    telemetry.registeredSalt = config.sessionKey.empty() ? "NONE_STANDARD" : config.sessionKey;
    telemetry.activeBackup = waiverAuthorized ? "VERIFIED" : "SAFE_MODE_BYPASS";
    telemetry.laaEnabled = CheckHostLAA();
    telemetry.heapTotalMB = telemetry.laaEnabled ? 4096 : 2048;

    MEMORYSTATUSEX memStatus{ sizeof(MEMORYSTATUSEX) };
    if (GlobalMemoryStatusEx(&memStatus)) {
        size_t usedBytes = memStatus.ullTotalVirtual - memStatus.ullAvailVirtual;
        telemetry.heapAllocatedMB = usedBytes / (1024 * 1024);
    }
    OverDriveVEH::SetTelemetry(telemetry);

    // 6. Initialize LibertyLife Core Simulation & Process Telemetry
#ifndef LIBERTYLIFE_NO_TELEMETRY
    if (!baseDir.empty()) {
        ProcessTelemetry::Instance().SetBaseDirectory(baseDir);
    }
    ProcessTelemetry::Instance().SetMax3DBudget(config.island3DBudget);
    ProcessTelemetry::Instance().OnSessionStart(telemetry.laaEnabled);
#endif
    LibertyLifeCore::Instance().SetConfig(config);
    LibertyLifeCore::Instance().Initialize(g_hModule);

    constexpr DWORD TICK_INTERVAL_MS = 100; // 10 Hz bubble & 2D transit simulation tick
    DWORD lastTick = GetTickCount();
    uint32_t hangCheckCounter = 0;

    while (g_running) {
        DWORD now = GetTickCount();
        float deltaSeconds = static_cast<float>(now - lastTick) / 1000.0f;
        if (deltaSeconds > 0.5f) deltaSeconds = 0.5f; // Clamped delta
        lastTick = now;

        LibertyLifeCore::Instance().OnEngineTick(deltaSeconds);
        if ((++hangCheckCounter % 10) == 0) {
            OverDriveVEH::PollHangWatchdog(config.hangTimeoutMs, LibertyLifeCore::Instance().IsGameplayActive());
        }
        Sleep(TICK_INTERVAL_MS);
    }
}

static void OnPluginAttach(HMODULE hModule) {
    // Keep DllMain minimal (no MessageBox, no join, no synchronous init under OS loader lock)
    g_hModule = hModule;
    g_running = true;
    HANDLE hThread = CreateThread(
        nullptr, 0,
        [](LPVOID) -> DWORD {
            GameLoopThread();
            return 0;
        },
        nullptr, 0, nullptr);
    if (hThread) {
        CloseHandle(hThread);
    }
}

static void OnPluginDetach(bool processTerminating) {
    g_running = false;
    if (!processTerminating && g_workerThread.joinable()) {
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
        OnPluginDetach(lpReserved != nullptr);
        break;
    }
    return TRUE;
}
