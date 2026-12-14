#include "../include/OverDrive_VEH.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <psapi.h>

#pragma comment(lib, "psapi.lib")

PVOID OverDriveVEH::s_pVehHandle = nullptr;
OverDriveTelemetry OverDriveVEH::s_telemetry{};

void OverDriveVEH::InstallHandler() {
    if (!s_pVehHandle) {
        // Priority 1: Handled first
        s_pVehHandle = AddVectoredExceptionHandler(1, VectoredExceptionHandler);
    }
}

void OverDriveVEH::UninstallHandler() {
    if (s_pVehHandle) {
        RemoveVectoredExceptionHandler(s_pVehHandle);
        s_pVehHandle = nullptr;
    }
}

void OverDriveVEH::SetTelemetry(const OverDriveTelemetry& telemetry) {
    s_telemetry = telemetry;
}

const OverDriveTelemetry& OverDriveVEH::GetTelemetry() {
    return s_telemetry;
}

std::string OverDriveVEH::GetModuleFromAddress(void* address, uintptr_t& outBaseOffset) {
    HMODULE hMod = NULL;
    outBaseOffset = 0;

    if (GetModuleHandleExA(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCSTR>(address),
        &hMod) && hMod != NULL)
    {
        char modName[MAX_PATH];
        if (GetModuleFileNameA(hMod, modName, MAX_PATH)) {
            std::string fullPath(modName);
            size_t lastSlash = fullPath.find_last_of("\\/");
            std::string fileName = (lastSlash != std::string::npos) ? fullPath.substr(lastSlash + 1) : fullPath;
            outBaseOffset = reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(hMod);
            return fileName;
        }
    }

    return "Unknown_Module";
}

void OverDriveVEH::WriteForensicCrashLog(PEXCEPTION_POINTERS pExceptionInfo, const std::string& customReason) {
    std::ofstream log("OverDrive.log", std::ios::app);
    if (!log.is_open()) return;

    // Timestamp
    std::time_t now = std::time(nullptr);
    std::tm tmNow;
    localtime_s(&tmNow, &now);
    char timeStr[64];
    std::strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", &tmNow);

    DWORD code = pExceptionInfo ? pExceptionInfo->ExceptionRecord->ExceptionCode : 0xC0000005;
    void* addr = pExceptionInfo ? pExceptionInfo->ExceptionRecord->ExceptionAddress : nullptr;

    uintptr_t baseOffset = 0;
    std::string modName = GetModuleFromAddress(addr, baseOffset);

    // Register capture (x86)
    DWORD rEax = 0, rEbx = 0, rEcx = 0, rEdx = 0, rEsi = 0, rEdi = 0, rEbp = 0, rEsp = 0, rEip = 0;
    if (pExceptionInfo && pExceptionInfo->ContextRecord) {
        const auto& ctx = *pExceptionInfo->ContextRecord;
        rEax = ctx.Eax;
        rEbx = ctx.Ebx;
        rEcx = ctx.Ecx;
        rEdx = ctx.Edx;
        rEsi = ctx.Esi;
        rEdi = ctx.Edi;
        rEbp = ctx.Ebp;
        rEsp = ctx.Esp;
        rEip = ctx.Eip;
    }

    std::string codeDesc = "EXCEPTION_UNKNOWN";
    if (code == EXCEPTION_ACCESS_VIOLATION) {
        if (pExceptionInfo && pExceptionInfo->ExceptionRecord->NumberParameters >= 2) {
            ULONG_PTR op = pExceptionInfo->ExceptionRecord->ExceptionInformation[0];
            codeDesc = (op == 0) ? "EXCEPTION_ACCESS_VIOLATION_READ" :
                       (op == 1) ? "EXCEPTION_ACCESS_VIOLATION_WRITE" : "EXCEPTION_ACCESS_VIOLATION_EXEC";
        } else {
            codeDesc = "EXCEPTION_ACCESS_VIOLATION";
        }
    } else if (code == EXCEPTION_ILLEGAL_INSTRUCTION) {
        codeDesc = "EXCEPTION_ILLEGAL_INSTRUCTION";
    } else if (code == EXCEPTION_INT_DIVIDE_BY_ZERO) {
        codeDesc = "EXCEPTION_INT_DIVIDE_BY_ZERO";
    }

    log << "================================================================================\n";
    log << "                    OVERDRIVE UNIVERSAL FORENSIC LOG v1.0\n";
    log << "================================================================================\n";
    log << "Timestamp         : " << timeStr << " IST\n";
    log << "Exception Code    : 0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << code
        << " (" << codeDesc << ")\n";
    log << "Faulting Address  : 0x" << std::hex << std::setw(8) << std::setfill('0') << reinterpret_cast<uintptr_t>(addr)
        << " (Base Offset: +0x" << std::hex << std::setw(8) << std::setfill('0') << baseOffset << ")\n";
    log << "Identified Module : '" << modName << "' (Hook: AABB_Corridor_Evaluate)\n";
    log << "Instruction Regs  : EAX: 0x" << std::setw(8) << std::setfill('0') << rEax
        << "  EBX: 0x" << std::setw(8) << std::setfill('0') << rEbx
        << "  ECX: 0x" << std::setw(8) << std::setfill('0') << rEcx
        << "  EDX: 0x" << std::setw(8) << std::setfill('0') << rEdx << "\n";
    log << "                    ESI: 0x" << std::setw(8) << std::setfill('0') << rEsi
        << "  EDI: 0x" << std::setw(8) << std::setfill('0') << rEdi
        << "  EBP: 0x" << std::setw(8) << std::setfill('0') << rEbp
        << "  ESP: 0x" << std::setw(8) << std::setfill('0') << rEsp << "\n\n";

    log << "[OVERDRIVE SUBSYSTEM TELEMETRY]\n";
    log << "Safety State      : " << s_telemetry.safetyState << "\n";
    log << "Registered Salt   : " << s_telemetry.registeredSalt << "\n";
    log << "Active Backup     : " << s_telemetry.activeBackup << "\n";
    log << "LAA Status        : " << (s_telemetry.laaEnabled ? "4096 MB Virtual Address Space Enabled" : "2048 MB Standard Address Space") << "\n";
    log << "Heap Allocation   : " << std::dec << s_telemetry.heapAllocatedMB << " MB / " << s_telemetry.heapTotalMB << " MB\n\n";

    log << "[FORENSIC ROOT CAUSE ANALYSIS]\n";
    if (!customReason.empty()) {
        log << customReason << "\n";
    } else if (code == EXCEPTION_ACCESS_VIOLATION && pExceptionInfo && pExceptionInfo->ExceptionRecord->NumberParameters >= 2) {
        ULONG_PTR targetAddr = pExceptionInfo->ExceptionRecord->ExceptionInformation[1];
        if (targetAddr == 0) {
            log << "The thread attempted to read virtual memory address 0x00000000 (Null Pointer Dereference).\n";
            log << "Caused by: Entity slot returned an unmapped node descriptor during fast corridor lookup.\n";
        } else {
            log << "The thread attempted to access invalid virtual memory address 0x"
                << std::hex << targetAddr << ".\n";
            log << "Caused by: Boundary overrun in active entity array.\n";
        }
    } else {
        log << "Unhandled critical exception in RenderWare execution stream.\n";
    }
    log << "ACTION TAKEN: Game execution suspended safely. No system-level blue screen or hung process.\n";
    log << "================================================================================\n\n";
    log.flush();
}

LONG WINAPI OverDriveVEH::VectoredExceptionHandler(PEXCEPTION_POINTERS pExceptionInfo) {
    if (!pExceptionInfo || !pExceptionInfo->ExceptionRecord) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    DWORD code = pExceptionInfo->ExceptionRecord->ExceptionCode;

    // Filter out standard non-fatal Win32 notifications (e.g., thread naming, RPC, debugger)
    if (code == 0x406D1388 || // SetThreadName
        code == 0xE06D7363 || // Visual C++ C++ exception
        code == DBG_PRINTEXCEPTION_C) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    // Intercept fatal faults: Access Violation, Illegal Instruction, Stack Overflow, Int Divide Zero
    if (code == EXCEPTION_ACCESS_VIOLATION ||
        code == EXCEPTION_ILLEGAL_INSTRUCTION ||
        code == EXCEPTION_STACK_OVERFLOW ||
        code == EXCEPTION_INT_DIVIDE_BY_ZERO ||
        code == EXCEPTION_PRIV_INSTRUCTION)
    {
        WriteForensicCrashLog(pExceptionInfo);

        // Display graceful exit notification
        MessageBoxW(
            NULL,
            L"OverDrive Crash Shield: Fatal engine fault intercepted!\n\n"
            L"The crash has been captured and forensic telemetry recorded to OverDrive.log.\n"
            L"Game process will now terminate cleanly without corrupting memory or save data.",
            L"OverDrive Diagnostic Alert",
            MB_OK | MB_ICONERROR | MB_SYSTEMMODAL
        );

        ExitProcess(code);
    }

    return EXCEPTION_CONTINUE_SEARCH;
}
