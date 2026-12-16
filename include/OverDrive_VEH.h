#pragma once

#include <windows.h>
#include <string>

struct OverDriveTelemetry {
    std::string safetyState = "SAFE_CLAMPED_ACTIVE";
    std::string registeredSalt = "NONE_STANDARD";
    std::string activeBackup = "UNVERIFIED";
    bool laaEnabled = false;
    size_t heapAllocatedMB = 0;
    size_t heapTotalMB = 2048;
};

class OverDriveVEH {
public:
    static void InstallHandler();
    static void UninstallHandler();

    static void SetTelemetry(const OverDriveTelemetry& telemetry);
    static const OverDriveTelemetry& GetTelemetry();
    static void SetLogPath(const std::string& logPath);

    // The actual VEH callback
    static LONG WINAPI VectoredExceptionHandler(PEXCEPTION_POINTERS pExceptionInfo);

    // RAII guard so SEH __try/__except probes bypass VEH crash termination
    struct ScopedMemoryProbe {
        ScopedMemoryProbe();
        ~ScopedMemoryProbe();
    };
    static bool IsMemoryProbeActive();

    // Manual test trigger to verify log formatting
    static void WriteForensicCrashLog(PEXCEPTION_POINTERS pExceptionInfo, const std::string& customReason = "");

    static std::string GetModuleFromAddress(void* address, uintptr_t& outBaseOffset);

    // Hang / Freeze Watchdog: detects unresponsive game window and terminates cleanly after hangTimeoutMs
    static bool ShouldTriggerHangWatchdog(ULONGLONG unresponsiveMs, uint32_t hangTimeoutMs);
    static void PollHangWatchdog(uint32_t hangTimeoutMs, bool gameplayActive = true);

private:
    static PVOID s_pVehHandle;
    static OverDriveTelemetry s_telemetry;
};
